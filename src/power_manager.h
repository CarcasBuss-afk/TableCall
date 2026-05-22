#pragma once

#include <Arduino.h>

namespace power {
  void begin();

  // Marca che la lampada deve entrare in deep sleep al prossimo ciclo.
  // Permette di rispondere prima all'HTTP e poi spegnersi.
  void requestSleep();
  bool sleepPending();

  // Esegue lo spegnimento ORA (non ritorna).
  // Chiamare dal loop principale quando sleepPending() == true.
  void sleepNow();
}
