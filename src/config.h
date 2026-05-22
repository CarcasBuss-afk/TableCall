#pragma once

// ============================================================================
// TableCall — configurazione globale
// Tutti i valori "magici" del firmware vivono qui.
// ============================================================================

// ── DEBUG ───────────────────────────────────────────────────────────────────
#define DEBUG 1

// ── GPIO ────────────────────────────────────────────────────────────────────
#define LED_PIN          8        // dato WS2812B (via 74AHCT125 + 330Ω)
#define TOUCH_PIN        4        // TTP223 OUT — D2 sulla serigrafia XIAO = GPIO4 (RTC-capable)
#define BAT_ADC_PIN      3        // riservato per futura lettura batteria (non usato ora)

// ── LED STRIP (Adafruit NeoPixel, RGBW) ─────────────────────────────────────
#define NUM_LEDS         16
#define LED_BRIGHTNESS   255      // master brightness (0-255)

// ── COLORI (R, G, B, W) — espansi inline in Adafruit_NeoPixel::Color() ──────
// Sintassi: Adafruit_NeoPixel::Color(COLOR_WARM) => Color(0, 0, 0, 255)
#define COLOR_WARM       0,   0,   0,   255   // luce calda (solo canale W)
#define COLOR_PURPLE     180, 0,   255, 0     // tavolo prenotato
#define COLOR_CYAN       0,   200, 255, 0     // tavolo da riordinare
#define COLOR_QUEUE_1    0,   255, 0,   0     // verde — 1° in coda
#define COLOR_QUEUE_2    0,   0,   255, 0     // blu   — 2° in coda
#define COLOR_QUEUE_3    255, 0,   0,   0     // rosso — 3°+ in coda
#define COLOR_OFF        0,   0,   0,   0

// ── TOUCH / GESTURE ─────────────────────────────────────────────────────────
#define TOUCH_POLL_MS    20       // intervallo poll
#define TAP_MIN_MS       30       // sotto questa soglia = rumore, ignora
#define TAP_MAX_MS       800      // sopra = appoggio prolungato, ignora
#define LONG_PRESS_MS    8000     // ≥ 8s = reset di emergenza a stato 0

// ── ANIMAZIONI ──────────────────────────────────────────────────────────────
#define KITT_TAIL_LENGTH 4        // numero di LED nella scia comet
#define KITT_SPEED_MS    25       // ms per "tick" K.I.T.T. (stato 4 veloce)
#define FADE_PERIOD_MS   1400     // periodo onda fade progressivo (stato 3)
#define BREATH_PERIOD_MS 3000     // periodo respiro lento (stato 5)

// ── WIFI / WEB ──────────────────────────────────────────────────────────────
#define WIFI_SSID        "TableCall"
#define WIFI_PASSWORD    "12345678"
#define WIFI_CHANNEL     1        // canale fisso condiviso da tutte le lampade
#define HTTP_PORT        80
