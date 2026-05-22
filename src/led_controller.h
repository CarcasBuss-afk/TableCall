#pragma once

#include <Arduino.h>

// Pattern visivi associati agli stati della lampada.
//   Solid  → colore fisso su tutti i LED (stati 0, 1, 2)
//   Fade   → onda sinusoidale di luminosità che si propaga sull'anello (stato 3)
//   Kitt   → comet rotante con scia (stato 4)
//   Breath → respiro lento globale (stato 5)
enum class LedPattern : uint8_t {
  Solid,
  Fade,
  Kitt,
  Breath
};

namespace led {
  void begin();
  void setPattern(LedPattern pattern, uint32_t color);
  void clear();
  void update();  // chiamare dal loop principale
}
