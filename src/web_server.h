#pragma once

namespace web {
  void begin();
  void handle();  // chiamare dal loop

  // Coppia per il ciclo di light sleep:
  //   pause()  -> spegne WiFi/AP prima di dormire
  //   resume() -> rialza AP + server al risveglio
  void pause();
  void resume();
}
