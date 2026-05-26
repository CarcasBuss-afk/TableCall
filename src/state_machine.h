#pragma once

#include <Arduino.h>

// I 7 stati del ciclo di vita del tavolo (0-6).
// Vedi memoria di progetto project-state-machine per i dettagli.
enum class TableState : uint8_t {
  Idle        = 0,  // tavolo libero o prenotato (luce calda / viola fissa)
  CallService = 1,  // cliente ha chiamato per essere servito (verde/blu/rosso fisso)
  Browsing    = 2,  // cameriere ha portato il menu, cliente decide (caldo fisso) — PRE-ordine
  CallOrder   = 3,  // cliente chiama per ordinare (verde/blu/rosso fade)
  CallGeneric = 4,  // chiamata generica in servizio (verde/blu/rosso KITT)
  ToReset     = 5,  // cliente andato, tavolo da riordinare (ciano respiro)
  InService   = 6,  // tavolo in servizio (caldo fisso) — POST-ordine, ciclo fra le chiamate generiche
};

namespace state {
  void        begin();

  TableState  current();
  void        setState(TableState s);

  bool        isPrenotato();
  void        setPrenotato(bool b);

  uint8_t     queuePosition();              // 1, 2, 3+
  void        setQueuePosition(uint8_t p);

  // Dispatched dal main loop quando il touch handler emette eventi.
  void        onTap();         // chiamata cliente
  void        onLongPress();   // reset di emergenza -> stato 0
}
