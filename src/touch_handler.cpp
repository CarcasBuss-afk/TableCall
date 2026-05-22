#include "touch_handler.h"
#include "config.h"

namespace touch {

static bool          s_wasHigh        = false;
static unsigned long s_pressStart     = 0;
static bool          s_longPressFired = false;
static unsigned long s_lastPoll       = 0;

void begin() {
  pinMode(TOUCH_PIN, INPUT);
}

TouchEvent poll() {
  unsigned long now = millis();
  // Rate-limit del polling per non rubare CPU. Il TTP223 ha tempi di reazione
  // molto più lunghi di TOUCH_POLL_MS, quindi non perdiamo eventi.
  if (now - s_lastPoll < TOUCH_POLL_MS) return TouchEvent::None;
  s_lastPoll = now;

  bool isHigh = (digitalRead(TOUCH_PIN) == HIGH);
  TouchEvent ev = TouchEvent::None;

  if (isHigh && !s_wasHigh) {
    // fronte di salita = inizio pressione
    s_pressStart     = now;
    s_longPressFired = false;
  }
  else if (isHigh && s_wasHigh) {
    // pressione in corso: appena supera la soglia 8s emetto LongPress
    // (non aspetto il rilascio, l'utente ha già fatto il gesto)
    if (!s_longPressFired && (now - s_pressStart) >= LONG_PRESS_MS) {
      ev = TouchEvent::LongPress;
      s_longPressFired = true;
    }
  }
  else if (!isHigh && s_wasHigh) {
    // fronte di discesa = rilascio
    unsigned long duration = now - s_pressStart;
    if (!s_longPressFired && duration >= TAP_MIN_MS && duration <= TAP_MAX_MS) {
      ev = TouchEvent::Tap;
    }
    // Tutto cio' che cade fra TAP_MAX_MS e LONG_PRESS_MS viene ignorato:
    // e' la "dead zone" che protegge da clienti che appoggiano la mano per sbaglio.
  }

  s_wasHigh = isHigh;
  return ev;
}

} // namespace touch
