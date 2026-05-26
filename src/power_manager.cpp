#include "power_manager.h"
#include "led_controller.h"
#include "state_machine.h"
#include "web_server.h"
#include "mesh_manager.h"
#include "config.h"

namespace power {

static bool s_pending = false;

void begin() {
  s_pending = false;
#if DEBUG
  Serial.println("[power] init");
#endif
}

void requestSleep() { s_pending = true; }
bool sleepPending() { return s_pending; }

// "Standby" via polling con CPU rallentata a 10 MHz.
//
// Ricetta minima conferma funzionante. Aggiunto SOLO il clock-down per
// risparmiare energia durante l'attesa. Niente INPUT_PULLDOWN (non serve
// in termini energetici ed era una delle due ottimizzazioni sospettate).
//
// Ordine fondamentale:
//   - Clock down DOPO web::pause()   (WiFi off prima di toccare il clock)
//   - Clock up   PRIMA di web::resume() (WiFi richiede clock pieno per
//     calibrarsi)
//
// Consumo stimato: ~5 mA CPU + 7 mA TTP223+boost = ~12 mA totali.
// Autonomia 3000 mAh ≈ ~9 giorni di standby.
void sleepNow() {
#if DEBUG
  Serial.println("[power] standby (poll @ 10 MHz)");
  Serial.flush();
#endif

  // Spegni LED + mesh + WiFi: la lampada appare "spenta" all'utente.
  // mesh::pause() PRIMA di web::pause() perche' deinit ESP-NOW prima di
  // togliere la radio WiFi.
  led::clear();
  delay(50);
  mesh::pause();
  web::pause();

  // Clock down SOLO ora che WiFi e' giu'.
  const uint32_t originalFreqMhz = getCpuFrequencyMhz();
  setCpuFrequencyMhz(10);

  // Aspetta rilascio del tocco attuale (se l'utente sta ancora appoggiato
  // mentre clicca /off — improbabile ma cheap insurance).
  while (digitalRead(TOUCH_PIN) == HIGH) {
    delay(50);
  }

  // Aspetta il prossimo tocco. Identico al loop del touch_handler ma senza
  // gestione di tap/long-press: qui basta vedere il fronte di salita.
  while (digitalRead(TOUCH_PIN) == LOW) {
    delay(50);
  }

  // Clock pieno PRIMA di riaccendere WiFi.
  setCpuFrequencyMhz(originalFreqMhz);

#if DEBUG
  Serial.println("[power] wake from standby");
#endif

  // Riaccendi WiFi + mesh + stato 0 (luce calda).
  // Ordine: web::resume() porta su WiFi.mode(AP_STA); mesh::resume() poi
  // ri-inizializza ESP-NOW (e re-elegge il master via heartbeat).
  web::resume();
  mesh::resume();
  state::setState(TableState::Idle);
  s_pending = false;
}

} // namespace power
