#include "state_machine.h"
#include "led_controller.h"
#include "config.h"
#include <Adafruit_NeoPixel.h>

namespace state {

static TableState s_state         = TableState::Idle;
static bool       s_prenotato     = false;
static uint8_t    s_queuePosition = 1;  // hardcoded a 1 finche' non c'e' il mesh

// ── Helpers colore in base a posizione coda ────────────────────────────────
static uint32_t queueColor() {
  switch (s_queuePosition) {
    case 1:  return Adafruit_NeoPixel::Color(COLOR_QUEUE_1);  // verde
    case 2:  return Adafruit_NeoPixel::Color(COLOR_QUEUE_2);  // blu
    default: return Adafruit_NeoPixel::Color(COLOR_QUEUE_3);  // rosso
  }
}

// Aggiorna il pattern visivo in base allo stato corrente.
static void applyVisuals() {
  switch (s_state) {
    case TableState::Idle:
      led::setPattern(
        LedPattern::Solid,
        s_prenotato
          ? Adafruit_NeoPixel::Color(COLOR_PURPLE)
          : Adafruit_NeoPixel::Color(COLOR_WARM)
      );
      break;

    case TableState::CallService:
      led::setPattern(LedPattern::Solid, queueColor());
      break;

    case TableState::Browsing:
      led::setPattern(LedPattern::Solid, Adafruit_NeoPixel::Color(COLOR_WARM));
      break;

    case TableState::CallOrder:
      led::setPattern(LedPattern::Fade, queueColor());
      break;

    case TableState::CallGeneric:
      led::setPattern(LedPattern::Kitt, queueColor());
      break;

    case TableState::ToReset:
      led::setPattern(LedPattern::Breath, Adafruit_NeoPixel::Color(COLOR_CYAN));
      break;

    case TableState::InService:
      // Visivamente identico a stato 0/2 (luce calda fissa). Distinzione
      // interna: il prossimo tap del cliente porta a CallGeneric (4),
      // non a CallService (1) ne' CallOrder (3).
      led::setPattern(LedPattern::Solid, Adafruit_NeoPixel::Color(COLOR_WARM));
      break;
  }
}

// ── API pubblica ────────────────────────────────────────────────────────────

void begin() {
  s_state = TableState::Idle;
  s_prenotato = false;
  s_queuePosition = 1;
  applyVisuals();
}

TableState current()       { return s_state; }
bool       isPrenotato()   { return s_prenotato; }
uint8_t    queuePosition() { return s_queuePosition; }

void setState(TableState s) {
  if (s == s_state) return;
  s_state = s;
#if DEBUG
  Serial.printf("[state] -> %u\n", (unsigned)s);
#endif
  applyVisuals();
}

void setPrenotato(bool b) {
  if (b == s_prenotato) return;
  s_prenotato = b;
  if (s_state == TableState::Idle) applyVisuals();
}

void setQueuePosition(uint8_t p) {
  if (p == s_queuePosition) return;
  s_queuePosition = p;
  // Se siamo in uno stato il cui colore dipende dalla coda, riapplica
  switch (s_state) {
    case TableState::CallService:
    case TableState::CallOrder:
    case TableState::CallGeneric:
      applyVisuals();
      break;
    default: break;
  }
}

// Tap breve del cliente: significato dipende dallo stato corrente.
void onTap() {
  switch (s_state) {
    case TableState::Idle:        setState(TableState::CallService); break;  // arrivo cliente
    case TableState::Browsing:    setState(TableState::CallOrder);   break;  // pronto a ordinare
    case TableState::InService:   setState(TableState::CallGeneric); break;  // chiamata durante il pasto
    case TableState::CallService:                                    break;
    case TableState::CallOrder:                                      break;
    case TableState::CallGeneric:                                    break;
    case TableState::ToReset:                                        break;
    // Negli stati di chiamata gia' attiva il tap del cliente non fa nulla:
    // l'avanzamento e' guidato dalla web app (cameriere).
  }
}

// Long press 8s: reset universale a stato 0.
void onLongPress() {
  setState(TableState::Idle);
}

} // namespace state
