# CLAUDE.md — TableCall Project

> This file is the authoritative context document for Claude Code.
> Read it entirely before writing any code, modifying any file, or making any architectural decision.

---

## 1. Project Overview

**TableCall** is a smart table lamp for restaurants that combines ambient RGB LED lighting with a touch-activated waiter-calling system. Multiple lamps communicate via a wireless ESP-NOW mesh network to manage a visual priority queue for customer service requests.

**Key concept:** A customer touches the lamp top → the lamp joins the call queue → its LED color indicates queue position → a waiter serves the table → the lamp returns to ambient mode.

**Project scale:** 6 production units + 1 spare. Educational/institutional context (school lab). Development environment: VS Code + PlatformIO.

---

## 2. Hardware Architecture

### 2.1 Component Stack (per unit)

| Component | Part | Role |
|-----------|------|------|
| MCU | Seeed XIAO ESP32C3 | Brain: WiFi, ESP-NOW, GPIO control |
| LEDs | WS2812B strip (60 LED/m), formed into ~85mm ring | Ambient + queue status display |
| Touch sensor | TTP223 module | Capacitive touch detection |
| Battery | LiPo 3.7V 3000mAh (with PCM protection) | Power source |
| Charger | TP4056 USB-C module (6-pin, with protection) | LiPo charging at 1A |
| Boost converter | SX1308 module | 3.7V → 5V for LEDs |
| Level shifter | Adafruit 74AHCT125 breakout (ADA1787) | 3.3V → 5V data signal for WS2812B |

### 2.2 GPIO Pin Assignment (Seeed XIAO ESP32C3)

```
GPIO2  → TTP223 output (touch input, RTC-capable → deep sleep wake-up)
GPIO4  → Battery ADC (voltage monitoring via resistor divider)
GPIO8  → WS2812B data line (via 74AHCT125 level shifter + 330-470Ω resistor)
GPIO18 → USB D- (native, do not use)
GPIO19 → USB D+ (native, do not use)
```

**Critical:** GPIO2 is an RTC-capable pin — it is the ONLY valid wake-up source from deep sleep for touch events.

### 2.3 Power Chain

```
USB-C 5V
    │
    ▼
TP4056 (charges at 1A, 4.2V cutoff)
    │
    ▼
LiPo 3.7V 3000mAh (with PCM: OVP, UVP, SCP)
    │
    ├──────────────────────────────┐
    │                              │
    ▼                              ▼
Seeed XIAO ESP32C3             SX1308 Boost (→ 5V, max 2A)
(3.3V internal regulator)          │
    │                              ├─── WS2812B VCC (5V)
    │                              └─── 74AHCT125 VCC (5V)
    │
    └─── TTP223 VCC (2–5.5V range, powered directly from LiPo or 3.3V)
```

**Why TP4056 and not XIAO's built-in charger:**
- TP4056 charges at 1A vs XIAO's ~50-100mA built-in charger
- Dedicated USB-C charging port (separate from programming port)
- Avoids parallel charging circuits on the same cell (dangerous)
- NEVER connect two charging circuits to the same LiPo cell

### 2.4 Voltage Compatibility — Critical Details

| Component | Supply Voltage | Logic Level | Status |
|-----------|---------------|-------------|--------|
| XIAO ESP32C3 | 3.3V (internal reg) | 3.3V GPIO output | Source |
| WS2812B | **5V** | VIH ≥ 3.5V (70% of VDD) | **Problem!** |
| TTP223 | 2.0–5.5V | 3.3V compatible | ✅ Direct connection OK |
| 74AHCT125 | 4.5–5.5V | Input: ≥2.0V HIGH, Output: ~5V | Level shifter |

**The problem:** ESP32C3 outputs 3.3V on GPIO8, but WS2812B needs ≥3.5V data signal. This causes intermittent failures, wrong colors, and flickering. The 74AHCT125 solves this by translating 3.3V→5V with ~7ns propagation delay (fast enough for WS2812B protocol).

**74AHCT125 wiring (one channel used):**
```
Pin 1 (1OE) → GND (always enabled)
Pin 2 (1A)  → ESP32C3 GPIO8 (3.3V signal)
Pin 3 (1Y)  → [330Ω] → WS2812B DIN
Pin 7 (GND) → common GND
Pin 14 (VCC)→ 5V from SX1308
```

### 2.5 Housing

- **Body:** Aluminum cylinder, 100mm outer diameter, ~80-100mm height, black anodized
- **Top:** Aluminum disk (anodized), acts directly as touch surface for TTP223
- **Diffuser:** 3D-printed PETG opaline cylinder — LED light diffuser AND RF window for the antenna
- **Sealing:** O-rings (silicone, 90mm and 100mm ID), IP54 target rating
- **Charging port:** IP67 USB-C rubber grommet in the base or side

**Critical RF note:** Aluminum attenuates 2.4GHz WiFi/ESP-NOW by 20–40 dB. The PETG diffuser is the only radio-transparent element. The XIAO ESP32C3 antenna (external U.FL connector) MUST be routed to sit inside or adjacent to the PETG diffuser, pointing away from aluminum walls.

### 2.6 Touch Detection

The aluminum top connects electrically to the TTP223 via a short insulated wire (5-8cm, 22-26 AWG). The anodized surface (Al₂O₃, 5-25μm insulating layer) does not block capacitive sensing — the TTP223 detects through it. Connection on the inside of the top: bare aluminum zone (masked during anodizing) + M3 screw + ring terminal.

---

## 3. Firmware Architecture

### 3.1 Platform & Toolchain

- **Framework:** Arduino (via PlatformIO)
- **Board:** `seeed_xiao_esp32c3`
- **Primary LED library:** FastLED
- **Mesh protocol:** ESP-NOW (native ESP32 SDK)

**platformio.ini:**
```ini
[env:seeed_xiao_esp32c3]
platform = espressif32
board = seeed_xiao_esp32c3
framework = arduino
monitor_speed = 115200
lib_deps =
    fastled/FastLED
```

### 3.2 State Machine

Each lamp operates as a state machine:

```
DEEP_SLEEP  ←──────────────────────────────┐
    │ (touch interrupt on GPIO2)            │
    ▼                                       │
  IDLE ─────── (tap) ────────────→ CALLING  │
  (ambient LED)                      │      │
                                     │      │
              ←────── (long press 3s or served) ──┘
                      or timeout
```

**States:**
- `DEEP_SLEEP`: MCU in deep sleep (~43μA). TTP223 keeps detecting. Wake-up via GPIO2 RTC interrupt.
- `IDLE`: Ambient LED animation running. Listening for touch. Broadcasting heartbeat on ESP-NOW.
- `CALLING`: Lamp is in the service queue. LED color indicates queue position. Waiting to be served.

**Transitions:**
- `IDLE → CALLING`: Single tap detected (confirmed by TTP223 HIGH on GPIO2)
- `CALLING → IDLE`: Long press ≥3s (waiter dismisses) OR received QUEUE_REMOVE message from master
- `IDLE → DEEP_SLEEP`: No activity for configurable timeout (default: 30 minutes)
- `DEEP_SLEEP → IDLE`: GPIO2 interrupt from TTP223

### 3.3 LED Behavior

| State | Color | Animation | Speed |
|-------|-------|-----------|-------|
| IDLE | Warm white (or custom) | K.I.T.T. scanner (circular chase) | Slow |
| CALLING pos. 1 | Red (255, 0, 0) | K.I.T.T. scanner | Fast |
| CALLING pos. 2-3 | Orange (255, 80, 0) | K.I.T.T. scanner | Medium |
| CALLING pos. 4+ | Yellow (200, 150, 0) | K.I.T.T. scanner | Slow |
| Touch confirm | White flash ×2 | Burst | Instant |
| Served/dismiss | Fade out → IDLE color | Gradual | ~1s |

**K.I.T.T. effect:** A "comet" of 3-5 LEDs travels around the ring. The head LED is at full brightness; each trailing LED fades (e.g., 100%, 60%, 30%, 10%). Direction: clockwise. The ring has ~16 LEDs at 60 LED/m density, ~85mm diameter.

**FastLED setup (in firmware):**
```cpp
#define LED_PIN     8
#define NUM_LEDS    16   // Adjust based on actual ring LED count
#define LED_TYPE    WS2812B
#define COLOR_ORDER GRB

CRGB leds[NUM_LEDS];

void setup() {
    delay(100); // Power stabilization
    FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS);
    FastLED.setBrightness(80); // Start at ~30% brightness
    FastLED.clear();
    FastLED.show();
    delay(50); // Explicit reset pulse to LEDs
}
```

### 3.4 Touch Handling

TTP223 outputs a digital signal. The firmware uses:
1. **Hardware interrupt** on GPIO2 (falling or rising edge depending on TTP223 mode)
2. **Deep sleep wake-up** via `esp_sleep_enable_ext0_wakeup(GPIO_NUM_2, 1)` (wake on HIGH)
3. **Software debounce** (50ms minimum between valid events)
4. **Long press detection** via timer: if GPIO2 stays HIGH for ≥3s → dismiss action

```cpp
// Deep sleep + wake on touch
void enterDeepSleep() {
    FastLED.clear();
    FastLED.show();
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_2, 1); // Wake when TTP223 goes HIGH
    esp_deep_sleep_start();
}
```

### 3.5 Battery Monitoring

GPIO4 reads battery voltage via ADC (resistor divider: 100kΩ + 100kΩ, giving Vbatt/2):

```cpp
#define BAT_PIN 4
float readBatteryVoltage() {
    int raw = analogRead(BAT_PIN);
    float voltage = (raw / 4095.0) * 3.3 * 2.0; // ×2 for divider
    return voltage;
}
```

Battery LED feedback: blink red slowly if voltage < 3.5V (low battery warning).

### 3.6 ESP-NOW Mesh

**Architecture:** Dynamic master. One lamp is elected master (arbiter). If it goes offline, a new election occurs.

**Message types:**
```cpp
typedef enum {
    MSG_HEARTBEAT = 0,      // Lamp announces presence (broadcast)
    MSG_CALL_REQUEST = 1,   // Lamp requests to join queue (→ master)
    MSG_CALL_CANCEL = 2,    // Lamp requests to leave queue (→ master)
    MSG_QUEUE_UPDATE = 3,   // Master broadcasts updated queue (→ all)
    MSG_MASTER_ELECT = 4,   // Lamp proposes itself as master (broadcast)
    MSG_MASTER_ACK = 5,     // Lamp acknowledges new master (broadcast)
} MessageType;

typedef struct {
    MessageType type;
    uint8_t sender_mac[6];
    uint32_t timestamp;
    uint8_t queue_position;  // 0 = not in queue
    uint8_t queue_length;
    uint8_t payload[8];      // Type-specific data
} TableCallMessage;
```

**Queue logic (on master):**
1. Receive `MSG_CALL_REQUEST` with timestamp
2. Add to ordered queue (FIFO)
3. Broadcast `MSG_QUEUE_UPDATE` to all lamps with their new positions
4. Each lamp updates its LED color based on its position

**Master election:**
- Triggered when no heartbeat from master for >5 seconds
- Lamp with lowest MAC address wins (deterministic tie-breaking)
- Winner broadcasts `MSG_MASTER_ELECT`, others respond `MSG_MASTER_ACK`

**ESP-NOW setup:**
```cpp
#include <esp_now.h>
#include <WiFi.h>

void initEspNow() {
    WiFi.mode(WIFI_STA);
    if (esp_now_init() != ESP_OK) {
        // Handle error
        return;
    }
    esp_now_register_send_cb(onDataSent);
    esp_now_register_recv_cb(onDataRecv);
    // Add broadcast peer
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
}
```

---

## 4. Project Structure (Recommended)

```
tablecall/
├── CLAUDE.md                    ← This file
├── platformio.ini
├── src/
│   ├── main.cpp                 ← Entry point, setup(), loop()
│   ├── config.h                 ← All #defines, pin assignments, tunables
│   ├── led_controller.h/.cpp    ← FastLED wrapper, animations, state colors
│   ├── touch_handler.h/.cpp     ← TTP223 debounce, gesture detection
│   ├── mesh_manager.h/.cpp      ← ESP-NOW init, send/receive, queue logic
│   ├── power_manager.h/.cpp     ← Deep sleep, wake-up, battery ADC
│   └── state_machine.h/.cpp     ← Top-level state machine (IDLE/CALLING/SLEEP)
├── docs/
│   ├── SPECIFICA_PROGETTO_v1_1.md
│   └── BOM_TableCall.md
└── test/
    └── test_espnow/             ← Test sketches for mesh validation
```

### config.h (canonical definitions):
```cpp
#pragma once

// ── GPIO ──────────────────────────────────────────────
#define LED_PIN         8
#define TOUCH_PIN       2
#define BAT_ADC_PIN     4

// ── LED ───────────────────────────────────────────────
#define NUM_LEDS        16      // Adjust after measuring actual ring
#define LED_TYPE        WS2812B
#define COLOR_ORDER     GRB
#define LED_BRIGHTNESS  80      // 0-255, default ambient

// ── COLORS (GRB order for WS2812B) ───────────────────
#define COLOR_IDLE      CRGB(255, 200, 80)   // Warm white
#define COLOR_QUEUE_1   CRGB(255, 0,   0)    // Red (position 1)
#define COLOR_QUEUE_23  CRGB(255, 80,  0)    // Orange (pos 2-3)
#define COLOR_QUEUE_4P  CRGB(200, 150, 0)    // Yellow (pos 4+)
#define COLOR_CONFIRM   CRGB(255, 255, 255)  // White flash

// ── TOUCH ─────────────────────────────────────────────
#define TOUCH_DEBOUNCE_MS       50
#define LONG_PRESS_MS           3000

// ── TIMING ────────────────────────────────────────────
#define SLEEP_TIMEOUT_MS        (30UL * 60 * 1000)  // 30 min
#define HEARTBEAT_INTERVAL_MS   2000
#define MASTER_TIMEOUT_MS       5000

// ── KITT ANIMATION ────────────────────────────────────
#define KITT_TAIL_LENGTH        4
#define KITT_SPEED_IDLE_MS      60
#define KITT_SPEED_FAST_MS      20
#define KITT_SPEED_MED_MS       40

// ── BATTERY ───────────────────────────────────────────
#define BAT_LOW_VOLTAGE         3.5f
#define BAT_DIVIDER_RATIO       2.0f
```

---

## 5. Key Engineering Decisions (Do Not Revisit Without Good Reason)

| Decision | Choice | Rationale |
|----------|--------|-----------|
| MCU | Seeed XIAO ESP32C3 (not SuperMini) | SuperMini has known WiFi antenna defect; XIAO has external U.FL antenna |
| Level shifter | Adafruit 74AHCT125 breakout (ADA1787) | WS2812B needs ≥3.5V signal; 3.3V GPIO is unreliable |
| Charger | TP4056 (separate, not XIAO built-in) | 1A vs ~50mA; dedicated port; no parallel charging |
| Boost converter | SX1308 | Stable 5V from 3.0-4.2V LiPo range |
| Touch | TTP223 external module | Simpler than native ESP32C3 touch (C3 has no native touch) |
| LED ring | WS2812B strip cut to custom diameter | Cheaper and more flexible than pre-made rings; ~85mm for Ø100mm lamp |
| Mesh protocol | ESP-NOW | Low latency (<10ms), low power, native to ESP32, no router needed |
| Wake-up source | GPIO2 (RTC pin) interrupt from TTP223 | Only RTC-capable GPIO on XIAO C3 that survives deep sleep |

---

## 6. Known Constraints & Pitfalls

### RF / Antenna
- **Always** keep the XIAO U.FL antenna positioned at the PETG diffuser window
- Never route the antenna wire parallel to aluminum walls
- Test mesh range with the aluminum case fully closed before finalizing mechanical design
- Expected real-world range inside a restaurant: 10-30m (walls, interference)

### WS2812B Signal
- The 330Ω resistor between 74AHCT125 output and WS2812B DIN is mandatory (reduces ringing)
- The 470μF bulk capacitor near the first LED is mandatory (absorbs current spikes)
- Power injection at both ends of the ring (connect VCC/GND at DIN end AND DOUT end) for uniform brightness
- Use 22 AWG minimum for LED power wires

### Deep Sleep
- ESP-NOW is not active during deep sleep — this is by design
- After wake-up, reinitialize ESP-NOW before attempting any transmission
- LED strip must be cleared (all off) BEFORE entering deep sleep to avoid phantom states
- The TTP223 stays powered and detecting during deep sleep (its own 2mA draw is acceptable)

### Battery
- LiPo with PCM protection is mandatory — never use unprotected cells
- Do not connect both TP4056 and XIAO's built-in charger to the same cell simultaneously
- The SX1308 module must be configured for 5V output (check/adjust trim pot before assembly)

### Timing
- FastLED's `show()` call takes ~500μs for 16 LEDs — this blocks interrupts. Keep touch detection via interrupt (not polling) so it is not missed.
- ESP-NOW callbacks run in ISR context — keep them short; post to a queue for main loop processing.

---

## 7. BOM Summary (Current — v1.3)

| Component | Qty | Unit € | Total € | Source |
|-----------|-----|--------|---------|--------|
| Seeed XIAO ESP32C3 | 7 | 4.71 | 32.97 | Farnell (code 113991054) |
| TTP223 touch module | 10 | 0.30 | 3.00 | AliExpress |
| WS2812B strip 60LED/m | 2m | 4.00 | 8.00 | AliExpress |
| LiPo 3.7V 3000mAh (PCM) | 7 | 7.00 | 49.00 | Amazon |
| TP4056 USB-C 6-pin | 10 | 0.50 | 5.00 | AliExpress |
| SX1308 boost converter | 10 | 0.50 | 5.00 | AliExpress |
| Adafruit 74AHCT125 breakout | 10 | 2.09 | 20.90 | Amazon (ADA1787) |
| Resistors 330-470Ω | 15 | 0.05 | 0.75 | Farnell |
| Cap 470μF 10V | 15 | 0.15 | 2.25 | Farnell |
| Cap 100nF ceramic | 20 | 0.07 | 1.40 | Farnell |
| JST PH 2.0 connectors | 15 | 0.15 | 2.25 | Amazon |
| Silicone wire 22AWG | 3m | 1.00 | 3.00 | Amazon |
| O-ring 90mm ID × 3mm | 15 | 0.25 | 3.75 | Hardware store |
| O-ring 100mm ID × 3mm | 15 | 0.25 | 3.75 | Hardware store |
| USB-C IP67 grommet | 8 | 0.80 | 6.40 | Amazon |
| PETG opaline filament | 1kg | 25.00 | 25.00 | Amazon |
| PLA filament | 1kg | 20.00 | 20.00 | Amazon |
| Aluminum 6061 | — | — | 50.00 | Lab stock |
| **TOTAL** | | | **~274** | |
| **Per unit (6 lamps)** | | | **~45.70** | |

Budget target: ≤€50/unit ✅

---

## 8. Development Phases

### Current Status: Pre-firmware (hardware defined, components on order)

**Phase 1 — Prototype (weeks 1-4):**
- [ ] Breadboard assembly with all components
- [ ] Basic firmware: K.I.T.T. effect working
- [ ] Touch detection via TTP223 → GPIO2
- [ ] Basic ESP-NOW communication between 2-3 lamps
- [ ] Deep sleep + wake-up cycle validated

**Phase 2 — Mechanical (weeks 5-8):**
- [ ] Full CAD of aluminum housing
- [ ] 3D-printed PETG diffuser prototype
- [ ] Aluminum top machining (lathe)
- [ ] IP54 sealing test
- [ ] RF range test with case fully closed

**Phase 3 — Complete Firmware (weeks 9-12):**
- [ ] Full mesh with dynamic master election
- [ ] Robust queue management (edge cases, reconnection)
- [ ] Power optimization (achieve ~250 day standby)
- [ ] Error handling and recovery
- [ ] Battery low indicator

**Phase 4 — Pilot Production (weeks 13-16):**
- [ ] All 6 units assembled
- [ ] Field test in restaurant environment
- [ ] Feedback and iteration

---

## 9. Future Extensions (Not in Current Scope)

- **Display variant:** Round 1.28" GC9A01 display + CST816S touch controller → requires upgrade to ESP32-S3
- **Waiter dashboard:** Web app or tablet showing live queue and statistics
- **Restaurant analytics:** Average wait times, call frequency heatmaps
- **Custom ambient color:** Per-restaurant branding color configurable via BLE

---

## 10. Working Conventions

- **Language:** Code comments and variable names in English. User-facing documentation in Italian.
- **Units:** Milliseconds for time, mA for current, V for voltage, mm for dimensions.
- **Commit granularity:** One feature/fix per commit. Test on hardware before committing.
- **Serial debug:** Use `Serial.printf()` with a `#define DEBUG 1` guard. Disable for production builds.
- **No magic numbers:** All constants in `config.h`.
- **Interrupt safety:** ESP-NOW callbacks and touch ISRs must only set flags or write to queues. All processing in `loop()`.

---

*TableCall CLAUDE.md — Last updated: January 2026 — Hardware spec v1.1 / BOM v1.3*
