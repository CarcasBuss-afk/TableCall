#include "web_server.h"
#include "state_machine.h"
#include "power_manager.h"
#include "config.h"

#include <WiFi.h>
#include <WebServer.h>

namespace web {

static WebServer server(HTTP_PORT);

static const char* stateName(TableState s) {
  switch (s) {
    case TableState::Idle:        return "Libero / Prenotato";
    case TableState::CallService: return "Chiamata servizio";
    case TableState::Browsing:    return "Cliente sceglie menu";
    case TableState::CallOrder:   return "Chiamata per ordinare";
    case TableState::CallGeneric: return "Chiamata in servizio";
    case TableState::ToReset:     return "Tavolo da riordinare";
  }
  return "?";
}

static const char* PAGE = R"HTML(
<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>TableCall</title>
<style>
  :root { color-scheme: dark; }
  body { font-family: -apple-system, system-ui, sans-serif; background:#1a1a2e; color:#eee;
         margin:0; padding:20px; min-height:100vh; box-sizing:border-box; }
  h1 { color:#e94560; margin:0 0 8px; font-size:1.6em; text-align:center; }
  .status { background:#16213e; padding:14px 18px; border-radius:10px; margin:14px auto;
            max-width:520px; }
  .row { display:flex; justify-content:space-between; margin:4px 0; }
  .label { color:#8aa; }
  .grid { display:grid; grid-template-columns:1fr 1fr; gap:10px; max-width:520px; margin:0 auto; }
  .btn { display:block; padding:18px 12px; border-radius:10px; text-align:center; color:#fff;
         font-size:1.05em; text-decoration:none; border:none; cursor:pointer; }
  .s0 { background:#c9a227; }   /* libero / caldo */
  .s0p{ background:#7b3fa1; }   /* prenotato viola */
  .s1 { background:#1f9d55; }   /* chiamata servizio */
  .s2 { background:#4a5050; }   /* browsing */
  .s3 { background:#2f6fed; }   /* chiamata ordine */
  .s4 { background:#c0392b; }   /* chiamata in servizio */
  .s5 { background:#16a3a3; }   /* da riordinare */
  .off{ background:#444; grid-column:1/-1; }
  .full{ grid-column:1/-1; }
</style>
</head>
<body>
  <h1>TableCall</h1>
  <div class="status">
    <div class="row"><span class="label">Stato</span><strong>%STATE_NAME% (%STATE_NUM%)</strong></div>
    <div class="row"><span class="label">Prenotato</span><strong>%PRENOTATO%</strong></div>
    <div class="row"><span class="label">Posizione coda</span><strong>%QUEUE%</strong></div>
  </div>
  <div class="grid">
    <a class="btn s0"  href="/state?s=0&p=0">0 - Libero</a>
    <a class="btn s0p" href="/state?s=0&p=1">0 - Prenotato</a>
    <a class="btn s1"  href="/state?s=1">1 - Chiama servizio</a>
    <a class="btn s2"  href="/state?s=2">2 - Sceglie menu</a>
    <a class="btn s3"  href="/state?s=3">3 - Chiama ordine</a>
    <a class="btn s4"  href="/state?s=4">4 - Chiama generica</a>
    <a class="btn s5 full" href="/state?s=5">5 - Da riordinare</a>
    <a class="btn off" href="/off">Spegni lampada</a>
  </div>
</body>
</html>
)HTML";

static String buildPage() {
  String html = PAGE;
  TableState s = state::current();
  html.replace("%STATE_NAME%", stateName(s));
  html.replace("%STATE_NUM%",  String((int)s));
  html.replace("%PRENOTATO%",  state::isPrenotato() ? "si" : "no");
  html.replace("%QUEUE%",      String(state::queuePosition()));
  return html;
}

static void handleRoot() {
  server.send(200, "text/html; charset=utf-8", buildPage());
}

static void handleStateChange() {
  if (!server.hasArg("s")) {
    server.send(400, "text/plain", "missing s");
    return;
  }
  int s = server.arg("s").toInt();
  if (s < 0 || s > 5) {
    server.send(400, "text/plain", "s out of range");
    return;
  }
  // Il flag prenotato e' settabile solo quando si va a stato 0.
  if (s == 0 && server.hasArg("p")) {
    state::setPrenotato(server.arg("p").toInt() != 0);
  }
  state::setState((TableState)s);

  server.sendHeader("Location", "/");
  server.send(303);
}

static void handleOff() {
  // Rispondo prima, poi chiedo lo sleep al prossimo giro di loop.
  server.send(200, "text/html; charset=utf-8",
              "<p>Spegnimento in corso, premi il tocco per riaccendere.</p>");
  power::requestSleep();
}

void begin() {
  WiFi.mode(WIFI_AP_STA);
  // Per la Phase 1 ogni lampada e' considerata master, quindi l'AP e' sempre acceso.
  // In Phase 2 questa chiamata verra' fatta solo dal master eletto.
  WiFi.softAP(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);

#if DEBUG
  Serial.printf("[web] AP up: SSID=%s IP=%s ch=%d\n",
                WIFI_SSID, WiFi.softAPIP().toString().c_str(), WIFI_CHANNEL);
#endif

  server.on("/", handleRoot);
  server.on("/state", handleStateChange);
  server.on("/off", handleOff);
  server.begin();
}

void handle() {
  server.handleClient();
}

void pause() {
#if DEBUG
  Serial.println("[web] pause (WiFi off)");
#endif
  server.close();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
}

void resume() {
#if DEBUG
  Serial.println("[web] resume (WiFi on)");
#endif
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
  server.begin();
}

} // namespace web
