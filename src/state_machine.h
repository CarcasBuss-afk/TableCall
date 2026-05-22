#pragma once

#include <Arduino.h>

// I 6 stati del ciclo di vita del tavolo (0-5).
// Vedi memoria di progetto project-state-machine per i dettagli.
enum class TableState : uint8_t {
  Idle        = 0,  // tavolo libero o prenotato (luce calda / viola fissa)
  CallService = 1,  // cliente ha chiamato per essere servito (verde/blu/rosso fisso)
  Browsing    = 2,  // cameriere ha portato il menu, cliente decide (caldo fisso)
  CallOrder   = 3,  // cliente chiama per ordinare (verde/blu/rosso fade)
  CallGeneric = 4,  // chiamata generica in servizio (verde/blu/rosso KITT)
  ToReset     = 5   // cliente andato, tavolo da riordinare (ciano respiro)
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
