#include "led_controller.h"
#include "config.h"
#include <Adafruit_NeoPixel.h>
#include <math.h>

namespace led {

static Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRBW + NEO_KHZ800);

static LedPattern  s_pattern = LedPattern::Solid;
static uint32_t    s_color   = 0;
static unsigned long s_patternStart = 0;

// Decompone un valore impacchettato di Adafruit_NeoPixel in canali separati.
static void unpack(uint32_t c, uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &w) {
  w = (c >> 24) & 0xFF;
  r = (c >> 16) & 0xFF;
  g = (c >> 8)  & 0xFF;
  b =  c        & 0xFF;
}

// Scala ogni canale di "colore" per un fattore 0..1 e ritorna il colore impacchettato.
static uint32_t scaleColor(uint32_t color, float factor) {
  if (factor < 0) factor = 0;
  if (factor > 1) factor = 1;
  uint8_t r, g, b, w;
  unpack(color, r, g, b, w);
  return Adafruit_NeoPixel::Color(
    (uint8_t)(r * factor),
    (uint8_t)(g * factor),
    (uint8_t)(b * factor),
    (uint8_t)(w * factor)
  );
}

void begin() {
  strip.begin();
  strip.setBrightness(LED_BRIGHTNESS);
  strip.clear();
  strip.show();
  delay(50); // reset latch WS2812B
}

void setPattern(LedPattern pattern, uint32_t color) {
  s_pattern = pattern;
  s_color   = color;
  s_patternStart = millis();
}

void clear() {
  strip.clear();
  strip.show();
}

// ── Renderer per ogni pattern ───────────────────────────────────────────────

static void renderSolid() {
  for (int i = 0; i < NUM_LEDS; i++) {
    strip.setPixelColor(i, s_color);
  }
}

static void renderFade() {
  // Onda sinusoidale che viaggia attorno all'anello: ogni LED ha una fase
  // proporzionale alla sua posizione, così il "blob luminoso" si diffonde
  // progressivamente invece di pulsare tutto insieme.
  unsigned long t = millis() - s_patternStart;
  float globalPhase = (float)t / FADE_PERIOD_MS * 2.0f * PI;

  for (int i = 0; i < NUM_LEDS; i++) {
    float ledPhase = (float)i / NUM_LEDS * 2.0f * PI;
    float v = (sinf(globalPhase + ledPhase) + 1.0f) * 0.5f;   // 0..1
    // ammorbidisco con curva quadratica per un look più "respirante"
    v = v * v;
    strip.setPixelColor(i, scaleColor(s_color, v));
  }
}

static void renderKitt() {
  // Comet rotante: la testa si muove sull'anello, la scia sfuma.
  unsigned long t = millis() - s_patternStart;
  float headPos = (float)t / KITT_SPEED_MS;
  headPos = fmodf(headPos, (float)NUM_LEDS);

  for (int i = 0; i < NUM_LEDS; i++) {
    // distanza minima sull'anello (è circolare)
    float distance = headPos - i;
    if (distance < 0) distance += NUM_LEDS;
    if (distance > NUM_LEDS / 2.0f) distance = NUM_LEDS - distance;

    if (distance < KITT_TAIL_LENGTH) {
      float v = 1.0f - (distance / KITT_TAIL_LENGTH);
      v = v * v; // curva quadratica per scia più contrastata
      strip.setPixelColor(i, scaleColor(s_color, v));
    } else {
      strip.setPixelColor(i, 0);
    }
  }
}

static void renderBreath() {
  // Respiro globale: tutti i LED pulsano insieme, mai completamente spenti.
  unsigned long t = millis() - s_patternStart;
  float phase = (float)t / BREATH_PERIOD_MS * 2.0f * PI;
  float v = (sinf(phase) + 1.0f) * 0.5f;   // 0..1
  v = 0.25f + 0.75f * v;                   // mappa a 0.25..1.0 (no full off)

  uint32_t scaled = scaleColor(s_color, v);
  for (int i = 0; i < NUM_LEDS; i++) {
    strip.setPixelColor(i, scaled);
  }
}

void update() {
  switch (s_pattern) {
    case LedPattern::Solid:  renderSolid();  break;
    case LedPattern::Fade:   renderFade();   break;
    case LedPattern::Kitt:   renderKitt();   break;
    case LedPattern::Breath: renderBreath(); break;
  }
  strip.show();
}

} // namespace led
