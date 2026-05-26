#include "mesh_manager.h"
#include "config.h"
#include "state_machine.h"
#include "web_server.h"
#include "power_manager.h"

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <string.h>

namespace mesh {

// ── Protocollo dei messaggi ──────────────────────────────────────────────────

enum class MsgType : uint8_t {
  Heartbeat = 1,
  QueueSync = 2,
  Command   = 3,
};

enum class CmdAction : uint8_t {
  SetState = 1,   // arg1 = nuovo stato (0-5), arg2 = prenotato (0/1, solo per stato 0)
  Sleep    = 2,   // forza il tavolo target a entrare in standby
};

// Heartbeat: broadcasted da OGNI lampada ogni HEARTBEAT_INTERVAL_MS.
struct __attribute__((packed)) HeartbeatMsg {
  MsgType  type;            // = Heartbeat (1 byte)
  uint8_t  sender_mac[6];   // MAC del mittente
  uint8_t  table_number;    // 1-6 (0 = non configurata)
  uint8_t  state;           // TableState 0-5
  uint8_t  is_master;       // 1 se il mittente si dichiara master
  uint8_t  prenotato;       // 1 se la lampada e' prenotata
  uint8_t  queue_position;  // posizione in coda nota al mittente (info)
  uint32_t timestamp_ms;
  uint8_t  reserved[8];
};
static_assert(sizeof(HeartbeatMsg) == 24, "HeartbeatMsg size unexpected");

// QueueSync: broadcastato SOLO dal master ogni HEARTBEAT_INTERVAL_MS.
// Contiene la lista ordinata dei tavoli in coda di chiamata. Ogni lampada
// legge questo messaggio, cerca il proprio TABLE_NUMBER e aggiorna la sua
// queue_position locale (1 = verde, 2 = blu, 3+ = rosso).
#define QUEUE_SYNC_MAX_ENTRIES 7
struct __attribute__((packed)) QueueSyncMsg {
  MsgType  type;            // = QueueSync
  uint8_t  sender_mac[6];
  uint8_t  count;           // numero di entry valide [0..QUEUE_SYNC_MAX_ENTRIES]
  struct {
    uint8_t table_number;
    uint8_t queue_position; // 1-based; 0 non viene mai inviato
  } entries[QUEUE_SYNC_MAX_ENTRIES];
};
static_assert(sizeof(QueueSyncMsg) == 22, "QueueSyncMsg size unexpected");

// Command: master -> tavolo target. Broadcast, ma solo il tavolo con
// target_table == TABLE_NUMBER lo applica.
struct __attribute__((packed)) CommandMsg {
  MsgType   type;            // = Command
  uint8_t   sender_mac[6];
  uint8_t   target_table;    // 1-6
  CmdAction action;
  uint8_t   arg1;            // SetState: nuovo stato 0-5
  uint8_t   arg2;            // SetState: prenotato 0/1
  uint8_t   reserved[13];
};
static_assert(sizeof(CommandMsg) == 24, "CommandMsg size unexpected");

// ── Stato del modulo ─────────────────────────────────────────────────────────

static const uint8_t BROADCAST_MAC[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

static uint8_t       s_my_mac[6]            = {0};
static bool          s_is_master            = false;
static bool          s_init_ok              = false;
static unsigned long s_boot_time            = 0;
static unsigned long s_last_heartbeat_sent  = 0;

struct Peer {
  uint8_t       mac[6];
  uint8_t       table_number;
  uint8_t       state;
  bool          is_master;
  bool          prenotato;
  uint8_t       queue_position;
  unsigned long last_seen_ms;
};
static Peer s_peers[MAX_PEERS];
static int  s_peer_count = 0;

static uint8_t s_current_master_mac[6] = {0};

// Code di chiamata mantenute SOLO dal master. UNA coda PER OGNI tipo di
// chiamata (stato 1, 3, 4), così due tavoli che chiamano per servizi
// diversi possono essere entrambi al primo posto (entrambi "verdi") nelle
// rispettive code — l'animazione (fisso/fade/KITT) distingue il tipo,
// il colore distingue la priorità all'interno del tipo.
struct CallQueue {
  TableState state_id;
  uint8_t    entries[MAX_PEERS + 1];   // table numbers in FIFO order
  uint8_t    size;
};
static CallQueue s_queues[3] = {
  { TableState::CallService, {0}, 0 },   // stato 1
  { TableState::CallOrder,   {0}, 0 },   // stato 3
  { TableState::CallGeneric, {0}, 0 },   // stato 4
};

// ── Utility ──────────────────────────────────────────────────────────────────

static int macCompare(const uint8_t* a, const uint8_t* b) {
  return memcmp(a, b, 6);
}

static bool isMacZero(const uint8_t* m) {
  for (int i = 0; i < 6; i++) if (m[i]) return false;
  return true;
}

static int findPeer(const uint8_t* mac) {
  for (int i = 0; i < s_peer_count; i++) {
    if (memcmp(s_peers[i].mac, mac, 6) == 0) return i;
  }
  return -1;
}

// Restituisce l'indice della coda associata a uno stato di chiamata,
// oppure -1 se lo stato NON e' uno di chiamata (1, 3, 4).
static int queueIdxForState(uint8_t s) {
  for (int i = 0; i < 3; i++) {
    if ((uint8_t)s_queues[i].state_id == s) return i;
  }
  return -1;
}

// ── Gestione code (solo lato master) ─────────────────────────────────────────

static int findInQueue(const CallQueue& q, uint8_t tableNum) {
  for (uint8_t i = 0; i < q.size; i++) {
    if (q.entries[i] == tableNum) return i;
  }
  return -1;
}

static void enqueueIn(CallQueue& q, uint8_t tableNum) {
  const uint8_t cap = (uint8_t)(sizeof(q.entries) / sizeof(q.entries[0]));
  if (q.size >= cap) return;
  q.entries[q.size++] = tableNum;
#if DEBUG
  Serial.printf("[mesh] queue[%u] + table %u (size=%u)\n",
                (unsigned)q.state_id, tableNum, q.size);
#endif
}

static void dequeueAtIn(CallQueue& q, int idx) {
  if (idx < 0 || idx >= q.size) return;
#if DEBUG
  Serial.printf("[mesh] queue[%u] - table %u (size=%u -> %u)\n",
                (unsigned)q.state_id, q.entries[idx], q.size, q.size - 1);
#endif
  for (int i = idx; i < q.size - 1; i++) {
    q.entries[i] = q.entries[i + 1];
  }
  q.size--;
}

// Stato corrente osservato di un tavolo (self o peer). 0xFF se sconosciuto / offline.
static uint8_t observedStateOf(uint8_t tableNum, unsigned long now) {
  if (tableNum == TABLE_NUMBER) return (uint8_t)state::current();
  for (int j = 0; j < s_peer_count; j++) {
    if (s_peers[j].table_number != tableNum) continue;
    if ((now - s_peers[j].last_seen_ms) >= PEER_TIMEOUT_MS) return 0xFF;
    return s_peers[j].state;
  }
  return 0xFF;
}

// Sincronizza le tre code con gli stati osservati. Solo lato master.
static void reconcileQueue() {
  if (!s_is_master) return;
  unsigned long now = millis();

  // 1) Per ogni coda, rimuovi tavoli che non sono piu' in QUEL specifico
  //    stato (sia che siano passati ad altro stato, sia che siano offline).
  for (int qi = 0; qi < 3; qi++) {
    CallQueue& q = s_queues[qi];
    for (int i = q.size - 1; i >= 0; i--) {
      uint8_t obs = observedStateOf(q.entries[i], now);
      if (obs != (uint8_t)q.state_id) dequeueAtIn(q, i);
    }
  }

  // 2) Aggiungi alle code i tavoli (self + peer) attualmente in stato di
  //    chiamata e non ancora presenti nella coda corrispondente.
  {
    uint8_t myState = (uint8_t)state::current();
    int qi = queueIdxForState(myState);
    if (qi >= 0 && findInQueue(s_queues[qi], TABLE_NUMBER) < 0) {
      enqueueIn(s_queues[qi], TABLE_NUMBER);
    }
  }
  for (int i = 0; i < s_peer_count; i++) {
    if ((now - s_peers[i].last_seen_ms) >= PEER_TIMEOUT_MS) continue;
    int qi = queueIdxForState(s_peers[i].state);
    if (qi < 0) continue;
    if (findInQueue(s_queues[qi], s_peers[i].table_number) >= 0) continue;
    enqueueIn(s_queues[qi], s_peers[i].table_number);
  }
}

// Trasmette le posizioni di tutte le code in un singolo messaggio.
// La position di ogni entry e' la sua posizione (1-based) all'interno della
// coda di appartenenza — la lampada destinataria userà direttamente quel
// numero per scegliere il proprio colore (1=verde, 2=blu, 3+=rosso).
static void broadcastQueueSync() {
  if (!s_is_master) return;

  QueueSyncMsg msg;
  memset(&msg, 0, sizeof(msg));
  msg.type = MsgType::QueueSync;
  memcpy(msg.sender_mac, s_my_mac, 6);

  int totalCount = 0;
  for (int qi = 0; qi < 3 && totalCount < QUEUE_SYNC_MAX_ENTRIES; qi++) {
    const CallQueue& q = s_queues[qi];
    for (uint8_t i = 0; i < q.size && totalCount < QUEUE_SYNC_MAX_ENTRIES; i++) {
      msg.entries[totalCount].table_number   = q.entries[i];
      msg.entries[totalCount].queue_position = (uint8_t)(i + 1);
      totalCount++;
    }
  }
  msg.count = (uint8_t)totalCount;

  esp_now_send(BROADCAST_MAC, (const uint8_t*)&msg, sizeof(msg));

  // Aggiorna anche la mia posizione locale (se sono in qualche coda).
  uint8_t myPos = 1;
  for (int qi = 0; qi < 3; qi++) {
    int idx = findInQueue(s_queues[qi], TABLE_NUMBER);
    if (idx >= 0) { myPos = (uint8_t)(idx + 1); break; }
  }
  state::setQueuePosition(myPos);
}

// ── Callback ESP-NOW ─────────────────────────────────────────────────────────

static void handleHeartbeat(const HeartbeatMsg& msg) {
  if (memcmp(msg.sender_mac, s_my_mac, 6) == 0) return;

  unsigned long now = millis();
  int idx = findPeer(msg.sender_mac);
  if (idx < 0) {
    if (s_peer_count >= MAX_PEERS) return;
    idx = s_peer_count++;
    memcpy(s_peers[idx].mac, msg.sender_mac, 6);
  }
  s_peers[idx].table_number   = msg.table_number;
  s_peers[idx].state          = msg.state;
  s_peers[idx].is_master      = (msg.is_master != 0);
  s_peers[idx].prenotato      = (msg.prenotato != 0);
  s_peers[idx].queue_position = msg.queue_position;
  s_peers[idx].last_seen_ms   = now;
}

static void handleQueueSync(const QueueSyncMsg& msg) {
  if (memcmp(msg.sender_mac, s_my_mac, 6) == 0) return;

  uint8_t newPos = 1;  // default = posizione 1 (verde) quando non in coda
  uint8_t n = (msg.count > QUEUE_SYNC_MAX_ENTRIES) ? QUEUE_SYNC_MAX_ENTRIES : msg.count;
  for (uint8_t i = 0; i < n; i++) {
    if (msg.entries[i].table_number == TABLE_NUMBER) {
      newPos = msg.entries[i].queue_position;
      break;
    }
  }
  state::setQueuePosition(newPos);
}

// Applica un Command ricevuto se diretto a noi. Le altre lampade lo ignorano.
static void handleCommand(const CommandMsg& msg) {
  if (memcmp(msg.sender_mac, s_my_mac, 6) == 0) return;
  if (msg.target_table != TABLE_NUMBER) return;

  switch (msg.action) {
    case CmdAction::SetState:
      if (msg.arg1 <= 6) {
        if (msg.arg1 == 0) state::setPrenotato(msg.arg2 != 0);
        state::setState((TableState)msg.arg1);
      }
      break;
    case CmdAction::Sleep:
      power::requestSleep();
      break;
  }
}

static void onDataRecv(const uint8_t* mac, const uint8_t* data, int len) {
  if (len < 1) return;
  uint8_t typeByte = data[0];

  if (typeByte == (uint8_t)MsgType::Heartbeat && len == (int)sizeof(HeartbeatMsg)) {
    HeartbeatMsg msg;
    memcpy(&msg, data, sizeof(msg));
    handleHeartbeat(msg);
  } else if (typeByte == (uint8_t)MsgType::QueueSync && len == (int)sizeof(QueueSyncMsg)) {
    QueueSyncMsg msg;
    memcpy(&msg, data, sizeof(msg));
    handleQueueSync(msg);
  } else if (typeByte == (uint8_t)MsgType::Command && len == (int)sizeof(CommandMsg)) {
    CommandMsg msg;
    memcpy(&msg, data, sizeof(msg));
    handleCommand(msg);
  }
}

// ── Heartbeat in uscita ──────────────────────────────────────────────────────

static void sendHeartbeat() {
  HeartbeatMsg msg;
  memset(&msg, 0, sizeof(msg));
  msg.type           = MsgType::Heartbeat;
  memcpy(msg.sender_mac, s_my_mac, 6);
  msg.table_number   = TABLE_NUMBER;
  msg.state          = (uint8_t)state::current();
  msg.is_master      = s_is_master ? 1 : 0;
  msg.prenotato      = state::isPrenotato() ? 1 : 0;
  msg.queue_position = state::queuePosition();
  msg.timestamp_ms   = millis();

  esp_now_send(BROADCAST_MAC, (const uint8_t*)&msg, sizeof(msg));
}

// ── Elezione master (POLICY STICKY) ──────────────────────────────────────────
static void runElection() {
  unsigned long now = millis();

  if (now - s_boot_time < MASTER_ELECTION_QUIET_MS) return;

  int activeMasterIdx = -1;
  for (int i = 0; i < s_peer_count; i++) {
    if ((now - s_peers[i].last_seen_ms) >= MASTER_TIMEOUT_MS) continue;
    if (s_peers[i].is_master) {
      activeMasterIdx = i;
      break;
    }
  }

  if (activeMasterIdx >= 0) {
    if (s_is_master) {
      if (macCompare(s_peers[activeMasterIdx].mac, s_my_mac) < 0) {
        s_is_master = false;
#if DEBUG
        Serial.println("[mesh] split-brain detected, yielding to lower MAC");
#endif
        web::setMasterAP(false);
      }
    }
    memcpy(s_current_master_mac, s_peers[activeMasterIdx].mac, 6);
    return;
  }

  if (s_is_master) {
    memcpy(s_current_master_mac, s_my_mac, 6);
    return;
  }

  const uint8_t* lowestMac = s_my_mac;
  for (int i = 0; i < s_peer_count; i++) {
    if ((now - s_peers[i].last_seen_ms) >= PEER_TIMEOUT_MS) continue;
    if (macCompare(s_peers[i].mac, lowestMac) < 0) {
      lowestMac = s_peers[i].mac;
    }
  }

  if (lowestMac == s_my_mac) {
    s_is_master = true;
    memcpy(s_current_master_mac, s_my_mac, 6);
#if DEBUG
    Serial.println("[mesh] no active master, claiming role");
#endif
    web::setMasterAP(true);
  }
}

// ── Init / Deinit ESP-NOW ────────────────────────────────────────────────────

static bool initEspNow() {
  if (esp_now_init() != ESP_OK) {
#if DEBUG
    Serial.println("[mesh] ESP-NOW init failed");
#endif
    return false;
  }
  esp_now_register_recv_cb(onDataRecv);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, BROADCAST_MAC, 6);
  peerInfo.channel = WIFI_CHANNEL;
  peerInfo.encrypt = false;
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
#if DEBUG
    Serial.println("[mesh] failed to add broadcast peer");
#endif
    return false;
  }
  return true;
}

// ── API pubblica ─────────────────────────────────────────────────────────────

void begin() {
  s_boot_time = millis();
  s_is_master = false;
  s_peer_count = 0;
  for (int qi = 0; qi < 3; qi++) s_queues[qi].size = 0;
  memset(s_current_master_mac, 0, 6);

  WiFi.mode(WIFI_AP_STA);
  WiFi.macAddress(s_my_mac);

  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);

  s_init_ok = initEspNow();

#if DEBUG
  Serial.printf(
    "[mesh] table=%d mac=%02X:%02X:%02X:%02X:%02X:%02X ch=%d init=%s\n",
    TABLE_NUMBER,
    s_my_mac[0], s_my_mac[1], s_my_mac[2],
    s_my_mac[3], s_my_mac[4], s_my_mac[5],
    WIFI_CHANNEL, s_init_ok ? "OK" : "FAIL"
  );
  if (TABLE_NUMBER == 0) {
    Serial.println("[mesh] WARNING: TABLE_NUMBER=0 — flasha con -e t1..t6");
  }
#endif
}

void update() {
  if (!s_init_ok) return;
  unsigned long now = millis();

  if (now - s_last_heartbeat_sent >= HEARTBEAT_INTERVAL_MS) {
    sendHeartbeat();
    if (s_is_master) {
      reconcileQueue();
      broadcastQueueSync();
    }
    s_last_heartbeat_sent = now;
  }

  runElection();
}

void pause() {
  if (!s_init_ok) return;
  esp_now_deinit();
  s_init_ok = false;
  s_is_master = false;
  for (int qi = 0; qi < 3; qi++) s_queues[qi].size = 0;
}

void resume() {
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  s_boot_time   = millis();
  s_peer_count  = 0;
  for (int qi = 0; qi < 3; qi++) s_queues[qi].size = 0;
  s_init_ok     = initEspNow();
}

bool    isMaster()       { return s_is_master; }
uint8_t myTableNumber()  { return TABLE_NUMBER; }

uint8_t peerCount() {
  unsigned long now = millis();
  uint8_t n = 0;
  for (int i = 0; i < s_peer_count; i++) {
    if ((now - s_peers[i].last_seen_ms) < PEER_TIMEOUT_MS) n++;
  }
  return n;
}

bool masterMacString(char* buf, size_t bufLen) {
  if (!buf || bufLen < 18) return false;
  if (isMacZero(s_current_master_mac)) {
    snprintf(buf, bufLen, "—");
    return false;
  }
  snprintf(buf, bufLen, "%02X:%02X:%02X:%02X:%02X:%02X",
    s_current_master_mac[0], s_current_master_mac[1], s_current_master_mac[2],
    s_current_master_mac[3], s_current_master_mac[4], s_current_master_mac[5]);
  return true;
}

// ── Snapshot per la dashboard ─────────────────────────────────────────────

int getAllTablesSnapshot(TableSnapshot* out, int maxCount) {
  if (!out || maxCount <= 0) return 0;
  unsigned long now = millis();
  int n = 0;

  // Self (sempre online)
  if (n < maxCount && TABLE_NUMBER != 0) {
    out[n].table_number   = TABLE_NUMBER;
    out[n].state          = (uint8_t)state::current();
    out[n].prenotato      = state::isPrenotato();
    out[n].queue_position = state::queuePosition();
    out[n].online         = true;
    out[n].is_self        = true;
    n++;
  }

  // Peers (incluso quelli offline ma ancora nella tabella)
  for (int i = 0; i < s_peer_count && n < maxCount; i++) {
    if (s_peers[i].table_number == 0) continue;  // peer non ancora configurato
    bool online = (now - s_peers[i].last_seen_ms) < PEER_TIMEOUT_MS;
    out[n].table_number   = s_peers[i].table_number;
    out[n].state          = s_peers[i].state;
    out[n].prenotato      = s_peers[i].prenotato;
    out[n].queue_position = s_peers[i].queue_position;
    out[n].online         = online;
    out[n].is_self        = false;
    n++;
  }

  // Ordina per table_number (insertion sort, n piccolo)
  for (int i = 1; i < n; i++) {
    TableSnapshot tmp = out[i];
    int j = i;
    while (j > 0 && out[j - 1].table_number > tmp.table_number) {
      out[j] = out[j - 1];
      j--;
    }
    out[j] = tmp;
  }
  return n;
}

// ── Invio comandi ─────────────────────────────────────────────────────────

bool sendSetStateCommand(uint8_t targetTable, uint8_t newState, uint8_t prenotato) {
  if (newState > 6) return false;

  // Se il target sono io, applico direttamente (no round trip).
  if (targetTable == TABLE_NUMBER) {
    if (newState == 0) state::setPrenotato(prenotato != 0);
    state::setState((TableState)newState);
    return true;
  }

  if (!s_init_ok) return false;
  CommandMsg msg;
  memset(&msg, 0, sizeof(msg));
  msg.type         = MsgType::Command;
  memcpy(msg.sender_mac, s_my_mac, 6);
  msg.target_table = targetTable;
  msg.action       = CmdAction::SetState;
  msg.arg1         = newState;
  msg.arg2         = prenotato;
  return esp_now_send(BROADCAST_MAC, (const uint8_t*)&msg, sizeof(msg)) == ESP_OK;
}

bool sendSleepCommand(uint8_t targetTable) {
  if (targetTable == TABLE_NUMBER) {
    power::requestSleep();
    return true;
  }
  if (!s_init_ok) return false;
  CommandMsg msg;
  memset(&msg, 0, sizeof(msg));
  msg.type         = MsgType::Command;
  memcpy(msg.sender_mac, s_my_mac, 6);
  msg.target_table = targetTable;
  msg.action       = CmdAction::Sleep;
  return esp_now_send(BROADCAST_MAC, (const uint8_t*)&msg, sizeof(msg)) == ESP_OK;
}

} // namespace mesh
