#pragma once

#include <Arduino.h>

// Snapshot dello stato di un tavolo per la dashboard aggregata.
struct TableSnapshot {
  uint8_t table_number;
  uint8_t state;            // TableState 0-5
  bool    prenotato;
  uint8_t queue_position;   // 1-N (significato solo per stati 1/3/4)
  bool    online;           // heartbeat fresco entro PEER_TIMEOUT_MS
  bool    is_self;          // true se questo snapshot e' la lampada locale
};

namespace mesh {

  void begin();
  void update();
  void pause();
  void resume();

  bool    isMaster();
  uint8_t myTableNumber();
  uint8_t peerCount();
  bool    masterMacString(char* buf, size_t bufLen);

  // Riempie out[] con lo stato di tutti i tavoli noti (self + peer ricevuti).
  // Ritorna il numero di entry scritte. Ordinato per table_number crescente.
  int     getAllTablesSnapshot(TableSnapshot* out, int maxCount);

  // Manda un comando al tavolo target.
  //   targetTable = numero del tavolo (1-6)
  //   newState    = stato di destinazione (0-5)
  //   prenotato   = flag prenotato (rilevante solo per newState=0)
  // Se target == lampada locale, applica direttamente senza passare da ESP-NOW.
  bool    sendSetStateCommand(uint8_t targetTable, uint8_t newState, uint8_t prenotato);

  // Manda al tavolo target il comando di spegnersi (entra in standby).
  bool    sendSleepCommand(uint8_t targetTable);
}
