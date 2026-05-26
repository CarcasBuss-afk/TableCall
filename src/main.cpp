#include <Arduino.h>

#include "config.h"
#include "led_controller.h"
#include "touch_handler.h"
#include "state_machine.h"
#include "web_server.h"
#include "power_manager.h"
#include "mesh_manager.h"

void setup() {
#if DEBUG
  Serial.begin(115200);
  delay(200);
  Serial.println("\n[TableCall] boot");
#endif

  led::begin();        // strip RGBW
  touch::begin();      // GPIO4 (D2 sulla serigrafia XIAO, RTC-capable)
  power::begin();
  state::begin();      // imposta stato 0 + pattern iniziale
  mesh::begin();       // init WiFi (AP_STA) + ESP-NOW + heartbeat
  web::begin();        // registra route HTTP (AP attivato solo se master eletto)

#if DEBUG
  Serial.println("[TableCall] ready");
#endif
}

void loop() {
  // 1) Eventi touch -> dispatch alla macchina a stati
  TouchEvent ev = touch::poll();
  switch (ev) {
    case TouchEvent::Tap:       state::onTap();       break;
    case TouchEvent::LongPress: state::onLongPress(); break;
    case TouchEvent::None: default:                   break;
  }

  // 2) Web (richieste HTTP) e mesh (heartbeat + elezione)
  web::handle();
  mesh::update();

  // 3) Rendering LED (non bloccante, usa millis())
  led::update();

  // 4) Spegnimento richiesto da /off?
  if (power::sleepPending()) {
    delay(100);          // lascia chiudere la connessione TCP
    power::sleepNow();   // non ritorna
  }

  delay(5);              // pacing del loop
}
