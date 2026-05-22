#pragma once

#include <Arduino.h>

// Eventi generati dal touch handler.
//   None      → nessun gesto rilevato in questa poll
//   Tap       → tocco breve (rilascio entro TAP_MAX_MS) — chiamata cliente
//   LongPress → ≥ LONG_PRESS_MS — reset d'emergenza
enum class TouchEvent : uint8_t {
  None,
  Tap,
  LongPress
};

namespace touch {
  void begin();
  TouchEvent poll();
}
