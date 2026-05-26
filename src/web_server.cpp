#include "web_server.h"
#include "state_machine.h"
#include "power_manager.h"
#include "mesh_manager.h"
#include "config.h"

#include <WiFi.h>
#include <WebServer.h>

namespace web {

static WebServer server(HTTP_PORT);
static bool      s_ap_active = false;
static bool      s_server_started = false;

// ── HTML dashboard ──────────────────────────────────────────────────────────
// La pagina e' un guscio statico che fa polling JSON ogni secondo. Tutta la
// logica visiva e' lato client per evitare reload completi.
static const char* PAGE = R"HTML(
<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>TableCall</title>
<style>
  :root { color-scheme: dark; }
  body { font-family: -apple-system, system-ui, sans-serif; background:#1a1a2e; color:#eee;
         margin:0; padding:16px; min-height:100vh; box-sizing:border-box; }
  h1 { color:#e94560; margin:0 0 6px; font-size:1.4em; text-align:center; }
  .sub { text-align:center; color:#8aa; font-size:0.85em; margin-bottom:14px; }
  .grid { display:grid; grid-template-columns:repeat(auto-fit, minmax(260px, 1fr));
          gap:12px; max-width:980px; margin:0 auto; }
  .card { background:#16213e; padding:12px; border-radius:12px; }
  .card.offline { opacity:0.4; }
  .head { display:flex; justify-content:space-between; align-items:center; margin-bottom:8px; }
  .num { font-size:1.25em; font-weight:bold; }
  .dot { width:10px; height:10px; border-radius:50%; display:inline-block; }
  .dot.on { background:#1f9d55; }
  .dot.off { background:#666; }
  .me { color:#e94560; font-size:0.75em; margin-left:6px; }
  .info { color:#8aa; font-size:0.85em; margin-bottom:8px; min-height:2.4em; }
  .btns { display:grid; grid-template-columns:1fr 1fr; gap:5px; }
  .btn { padding:9px 4px; border-radius:7px; text-align:center; color:#fff;
         font-size:0.82em; text-decoration:none; cursor:pointer; border:none;
         user-select:none; -webkit-tap-highlight-color:transparent; }
  .btn.s0  { background:#c9a227; }
  .btn.s0p { background:#7b3fa1; }
  .btn.s1  { background:#1f9d55; }
  .btn.s2  { background:#4a5050; }
  .btn.s3  { background:#2f6fed; }
  .btn.s4  { background:#c0392b; }
  .btn.s5  { background:#16a3a3; }
  .btn.s6  { background:#a07020; }
  .btn.off { background:#444; grid-column:1/-1; }
  .btn.active { outline:2px solid #fff; outline-offset:-2px; }
</style>
</head>
<body>
  <h1>TableCall</h1>
  <p class="sub" id="sub">…</p>
  <div class="grid" id="grid"></div>

  <script>
const STATE_NAMES = [
  "Libero",
  "Chiamata servizio",
  "Cliente sceglie menu",
  "Chiamata per ordinare",
  "Chiamata generica",
  "Da riordinare",
  "In servizio"
];

function btn(t, s, label, prenotato) {
  const active = (t.state===s && (s!==0 || (prenotato?1:0)===(t.prenotato?1:0))) ? ' active' : '';
  const cls = (s===0 && prenotato) ? 's0p' : 's'+s;
  return '<a class="btn '+cls+active+'" href="#" '
       + 'onclick="cmd('+t.table_number+','+s+','+(prenotato?1:0)+');return false;">'
       + label+'</a>';
}

function card(t) {
  let info = STATE_NAMES[t.state] || '?';
  if (t.state===0 && t.prenotato) info = 'Prenotato';
  if (t.state===1 || t.state===3 || t.state===4) info += ' &middot; pos '+t.queue_position;
  return '<div class="card '+(t.online?'':'offline')+'">'
    + '<div class="head"><span class="num">Tavolo '+t.table_number
    + (t.is_self?'<span class="me">★ master</span>':'')+'</span>'
    + '<span class="dot '+(t.online?'on':'off')+'"></span></div>'
    + '<div class="info">'+info+'</div>'
    + '<div class="btns">'
    +   btn(t, 0, 'Libero', false)
    +   btn(t, 0, 'Prenotato', true)
    +   btn(t, 1, '1 - Chiama serv.', false)
    +   btn(t, 2, '2 - Sceglie menu', false)
    +   btn(t, 3, '3 - Chiama ord.', false)
    +   btn(t, 6, '6 - In servizio', false)
    +   btn(t, 4, '4 - Chiama gen.', false)
    +   btn(t, 5, '5 - Da riordinare', false)
    +   '<a class="btn off" href="#" onclick="sleepCmd('+t.table_number+');return false;">Spegni</a>'
    + '</div></div>';
}

async function refresh() {
  try {
    const r = await fetch('/api/tables', {cache:'no-store'});
    if (!r.ok) throw new Error(r.status);
    const data = await r.json();
    document.getElementById('sub').textContent =
      data.tables.length + ' tavoli &middot; master ' + data.master_mac;
    document.getElementById('sub').innerHTML =
      data.tables.length + ' tavoli &middot; master ' + data.master_mac;
    document.getElementById('grid').innerHTML = data.tables.map(card).join('');
  } catch (e) {
    document.getElementById('sub').textContent = 'errore: ' + e.message;
  }
}

async function cmd(table, state, prenotato) {
  await fetch('/api/command?table='+table+'&state='+state+'&prenotato='+prenotato, {cache:'no-store'});
  refresh();
}

async function sleepCmd(table) {
  if (!confirm('Spegnere il tavolo '+table+'?')) return;
  await fetch('/api/sleep?table='+table, {cache:'no-store'});
  refresh();
}

refresh();
setInterval(refresh, 1000);
  </script>
</body>
</html>
)HTML";

// ── JSON helpers ────────────────────────────────────────────────────────────

static String tablesJson() {
  TableSnapshot snaps[MAX_PEERS + 1];
  int n = mesh::getAllTablesSnapshot(snaps, MAX_PEERS + 1);

  char macBuf[24];
  mesh::masterMacString(macBuf, sizeof(macBuf));

  String out;
  out.reserve(64 + n * 96);
  out += "{\"master_mac\":\"";
  out += macBuf;
  out += "\",\"tables\":[";
  for (int i = 0; i < n; i++) {
    if (i) out += ',';
    out += "{\"table_number\":";  out += snaps[i].table_number;
    out += ",\"state\":";          out += snaps[i].state;
    out += ",\"prenotato\":";      out += (snaps[i].prenotato ? "true" : "false");
    out += ",\"queue_position\":"; out += snaps[i].queue_position;
    out += ",\"online\":";         out += (snaps[i].online ? "true" : "false");
    out += ",\"is_self\":";        out += (snaps[i].is_self ? "true" : "false");
    out += '}';
  }
  out += "]}";
  return out;
}

// ── Handler HTTP ────────────────────────────────────────────────────────────

static void handleRoot() {
  server.send(200, "text/html; charset=utf-8", PAGE);
}

static void handleApiTables() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", tablesJson());
}

static void handleApiCommand() {
  if (!server.hasArg("table") || !server.hasArg("state")) {
    server.send(400, "text/plain", "missing params");
    return;
  }
  int table     = server.arg("table").toInt();
  int newState  = server.arg("state").toInt();
  int prenotato = server.hasArg("prenotato") ? server.arg("prenotato").toInt() : 0;

  if (table < 1 || table > 6 || newState < 0 || newState > 6) {
    server.send(400, "text/plain", "out of range");
    return;
  }

  bool ok = mesh::sendSetStateCommand((uint8_t)table, (uint8_t)newState, (uint8_t)prenotato);
  server.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "send failed");
}

static void handleApiSleep() {
  if (!server.hasArg("table")) {
    server.send(400, "text/plain", "missing table");
    return;
  }
  int table = server.arg("table").toInt();
  if (table < 1 || table > 6) {
    server.send(400, "text/plain", "out of range");
    return;
  }
  bool ok = mesh::sendSleepCommand((uint8_t)table);
  server.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "send failed");
}

// ── Init / lifecycle ────────────────────────────────────────────────────────

void begin() {
  server.on("/",             handleRoot);
  server.on("/api/tables",   handleApiTables);
  server.on("/api/command",  handleApiCommand);
  server.on("/api/sleep",    handleApiSleep);

#if DEBUG
  Serial.println("[web] routes registered, server waits for master role to start");
#endif
}

void handle() {
  if (s_server_started) {
    server.handleClient();
  }
}

void setMasterAP(bool active) {
  if (active == s_ap_active) return;

  if (active) {
    WiFi.softAP(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
    if (!s_server_started) {
      server.begin();
      s_server_started = true;
    }
    s_ap_active = true;
#if DEBUG
    Serial.printf("[web] AP UP: %s @ %s ch=%d\n",
                  WIFI_SSID, WiFi.softAPIP().toString().c_str(), WIFI_CHANNEL);
#endif
  } else {
    if (s_server_started) {
      server.close();
      s_server_started = false;
    }
    WiFi.softAPdisconnect(false);
    s_ap_active = false;
#if DEBUG
    Serial.println("[web] AP DOWN (no longer master)");
#endif
  }
}

void pause() {
#if DEBUG
  Serial.println("[web] pause (WiFi off)");
#endif
  if (s_server_started) {
    server.close();
    s_server_started = false;
  }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  s_ap_active = false;
}

void resume() {
#if DEBUG
  Serial.println("[web] resume (WiFi on)");
#endif
  WiFi.mode(WIFI_AP_STA);
  s_ap_active = false;
  s_server_started = false;
}

} // namespace web
