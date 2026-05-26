#pragma once

namespace web {
  void begin();
  void handle();  // chiamare dal loop

  // Coppia per il ciclo di standby (poll-mode pseudo-sleep):
  //   pause()  -> spegne WiFi/AP prima di entrare in standby
  //   resume() -> riaccende WiFi + server al wake
  void pause();
  void resume();

  // Chiamata dal mesh_manager quando il ruolo master cambia:
  //   setMasterAP(true)  -> alza il SoftAP (siamo master, serviamo la dashboard)
  //   setMasterAP(false) -> abbassa il SoftAP (un altro e' master)
  void setMasterAP(bool active);
}
