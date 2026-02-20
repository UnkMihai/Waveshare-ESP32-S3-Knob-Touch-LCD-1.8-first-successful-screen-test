/*
 * ═══════════════════════════════════════════════════════════════
 *  Waveshare ESP32-S3-KNOB — SH8601 AMOLED + DRV2605 Haptics
 *
 *  DISPLAY:  SH8601 AMOLED 360×360 via QSPI @ 40MHz
 *  HAPTICS:  DRV2605 vibration motor driver via I2C
 *
 *  4 Haptic Effects:
 *  ① Encoder Click    — Sharp Click (effect #6) on every step
 *  ② Inertia          — Buzz (effect #49/#47) when spinning fast
 *  ③ Braking          — Long Buzz (effect #118) on sudden stop
 *  ④ Heartbeat        — Double Click (effect #10) every 4s idle
 *
 *  Pins (from official Waveshare schematic):
 *    LCD  CS=14  SCLK=13  D0=15  D1=16  D2=17  D3=18  RST=21  BL=47
 *    DRV  SDA=11  SCL=12
 *    ENCODER  A=9  B=10  SW=8
 *    POWER_EN=5
 * ═══════════════════════════════════════════════════════════════
 */

// ─── Display Driver (ESP-IDF) ─────────────────────────────────
extern "C" {
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_sh8601.h"
#include "esp_log.h"

}

// ─── Haptic Driver ────────────────────────────────────────────
#include <Adafruit_DRV2605.h>
#include <Wire.h>


Adafruit_DRV2605 drv;
bool drvOK = false;

// ─── Pin Definitions ──────────────────────────────────────────
#define LCD_CS 14
#define LCD_SCLK 13
#define LCD_D0 15
#define LCD_D1 16
#define LCD_D2 17
#define LCD_D3 18
#define LCD_RST 21
#define LCD_BL 47
#define POWER_EN 5

// DRV2605 uses its OWN I2C bus (not the touch I2C!)
#define DRV_SDA 11
#define DRV_SCL 12

#define ENC_A 9
#define ENC_B 10
#define ENC_SW 8

// ─── Display Resolution ───────────────────────────────────────
#define LCD_W 360
#define LCD_H 360
#define LCD_BPP 16

// ─── DRV2605 Effect IDs ───────────────────────────────────────
#define HAPTIC_CLICK 6        // Sharp Click 30%   — one encoder step
#define HAPTIC_INERTIA_MED 49 // Buzz 60%          — medium spin speed
#define HAPTIC_INERTIA_MAX 47 // Buzz 100%         — fast spin speed
#define HAPTIC_BRAKE 118      // Long Buzz         — stop after spinning
#define HAPTIC_HEARTBEAT 10   // Double Click 100% — idle pulse

// ─── SH8601 Init Commands (Waveshare official) ────────────────
static const sh8601_lcd_init_cmd_t lcd_init_cmds[] = {
    {0xF0, (uint8_t[]){0x28}, 1, 0},
    {0xF2, (uint8_t[]){0x28}, 1, 0},
    {0x73, (uint8_t[]){0xF0}, 1, 0},
    {0x7C, (uint8_t[]){0xD1}, 1, 0},
    {0x83, (uint8_t[]){0xE0}, 1, 0},
    {0x84, (uint8_t[]){0x61}, 1, 0},
    {0xF2, (uint8_t[]){0x82}, 1, 0},
    {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0xF0, (uint8_t[]){0x01}, 1, 0},
    {0xF1, (uint8_t[]){0x01}, 1, 0},
    {0xB0, (uint8_t[]){0x56}, 1, 0},
    {0xB1, (uint8_t[]){0x4D}, 1, 0},
    {0xB2, (uint8_t[]){0x24}, 1, 0},
    {0xB4, (uint8_t[]){0x87}, 1, 0},
    {0xB5, (uint8_t[]){0x44}, 1, 0},
    {0xB6, (uint8_t[]){0x8B}, 1, 0},
    {0xB7, (uint8_t[]){0x40}, 1, 0},
    {0xB8, (uint8_t[]){0x86}, 1, 0},
    {0xBA, (uint8_t[]){0x00}, 1, 0},
    {0xBB, (uint8_t[]){0x08}, 1, 0},
    {0xBC, (uint8_t[]){0x08}, 1, 0},
    {0xBD, (uint8_t[]){0x00}, 1, 0},
    {0xC0, (uint8_t[]){0x80}, 1, 0},
    {0xC1, (uint8_t[]){0x10}, 1, 0},
    {0xC2, (uint8_t[]){0x37}, 1, 0},
    {0xC3, (uint8_t[]){0x80}, 1, 0},
    {0xC4, (uint8_t[]){0x10}, 1, 0},
    {0xC5, (uint8_t[]){0x37}, 1, 0},
    {0xC6, (uint8_t[]){0xA9}, 1, 0},
    {0xC7, (uint8_t[]){0x41}, 1, 0},
    {0xC8, (uint8_t[]){0x01}, 1, 0},
    {0xC9, (uint8_t[]){0xA9}, 1, 0},
    {0xCA, (uint8_t[]){0x41}, 1, 0},
    {0xCB, (uint8_t[]){0x01}, 1, 0},
    {0xD0, (uint8_t[]){0x91}, 1, 0},
    {0xD1, (uint8_t[]){0x68}, 1, 0},
    {0xD2, (uint8_t[]){0x68}, 1, 0},
    {0xF5, (uint8_t[]){0x00, 0xA5}, 2, 0},
    {0xDD, (uint8_t[]){0x4F}, 1, 0},
    {0xDE, (uint8_t[]){0x4F}, 1, 0},
    {0xF1, (uint8_t[]){0x10}, 1, 0},
    {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0xF0, (uint8_t[]){0x02}, 1, 0},
    {0xE0,
     (uint8_t[]){0xF0, 0x0A, 0x10, 0x09, 0x09, 0x36, 0x35, 0x33, 0x4A, 0x29,
                 0x15, 0x15, 0x2E, 0x34},
     14, 0},
    {0xE1,
     (uint8_t[]){0xF0, 0x0A, 0x0F, 0x08, 0x08, 0x05, 0x34, 0x33, 0x4A, 0x39,
                 0x15, 0x15, 0x2D, 0x33},
     14, 0},
    {0xF0, (uint8_t[]){0x10}, 1, 0},
    {0xF3, (uint8_t[]){0x10}, 1, 0},
    {0xE0, (uint8_t[]){0x07}, 1, 0},
    {0xE1, (uint8_t[]){0x00}, 1, 0},
    {0xE2, (uint8_t[]){0x00}, 1, 0},
    {0xE3, (uint8_t[]){0x00}, 1, 0},
    {0xE4, (uint8_t[]){0xE0}, 1, 0},
    {0xE5, (uint8_t[]){0x06}, 1, 0},
    {0xE6, (uint8_t[]){0x21}, 1, 0},
    {0xE7, (uint8_t[]){0x01}, 1, 0},
    {0xE8, (uint8_t[]){0x05}, 1, 0},
    {0xE9, (uint8_t[]){0x02}, 1, 0},
    {0xEA, (uint8_t[]){0xDA}, 1, 0},
    {0xEB, (uint8_t[]){0x00}, 1, 0},
    {0xEC, (uint8_t[]){0x00}, 1, 0},
    {0xED, (uint8_t[]){0x0F}, 1, 0},
    {0xEE, (uint8_t[]){0x00}, 1, 0},
    {0xEF, (uint8_t[]){0x00}, 1, 0},
    {0xF8, (uint8_t[]){0x00}, 1, 0},
    {0xF9, (uint8_t[]){0x00}, 1, 0},
    {0xFA, (uint8_t[]){0x00}, 1, 0},
    {0xFB, (uint8_t[]){0x00}, 1, 0},
    {0xFC, (uint8_t[]){0x00}, 1, 0},
    {0xFD, (uint8_t[]){0x00}, 1, 0},
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xFF, (uint8_t[]){0x00}, 1, 0},
    {0x60, (uint8_t[]){0x40}, 1, 0},
    {0x61, (uint8_t[]){0x04}, 1, 0},
    {0x62, (uint8_t[]){0x00}, 1, 0},
    {0x63, (uint8_t[]){0x42}, 1, 0},
    {0x64, (uint8_t[]){0xD9}, 1, 0},
    {0x65, (uint8_t[]){0x00}, 1, 0},
    {0x66, (uint8_t[]){0x00}, 1, 0},
    {0x67, (uint8_t[]){0x00}, 1, 0},
    {0x68, (uint8_t[]){0x00}, 1, 0},
    {0x69, (uint8_t[]){0x00}, 1, 0},
    {0x6A, (uint8_t[]){0x00}, 1, 0},
    {0x6B, (uint8_t[]){0x00}, 1, 0},
    {0x70, (uint8_t[]){0x40}, 1, 0},
    {0x71, (uint8_t[]){0x03}, 1, 0},
    {0x72, (uint8_t[]){0x00}, 1, 0},
    {0x73, (uint8_t[]){0x42}, 1, 0},
    {0x74, (uint8_t[]){0xD8}, 1, 0},
    {0x75, (uint8_t[]){0x00}, 1, 0},
    {0x76, (uint8_t[]){0x00}, 1, 0},
    {0x77, (uint8_t[]){0x00}, 1, 0},
    {0x78, (uint8_t[]){0x00}, 1, 0},
    {0x79, (uint8_t[]){0x00}, 1, 0},
    {0x7A, (uint8_t[]){0x00}, 1, 0},
    {0x7B, (uint8_t[]){0x00}, 1, 0},
    {0x80, (uint8_t[]){0x48}, 1, 0},
    {0x81, (uint8_t[]){0x00}, 1, 0},
    {0x82, (uint8_t[]){0x06}, 1, 0},
    {0x83, (uint8_t[]){0x02}, 1, 0},
    {0x84, (uint8_t[]){0xD6}, 1, 0},
    {0x85, (uint8_t[]){0x04}, 1, 0},
    {0x86, (uint8_t[]){0x00}, 1, 0},
    {0x87, (uint8_t[]){0x00}, 1, 0},
    {0x88, (uint8_t[]){0x48}, 1, 0},
    {0x89, (uint8_t[]){0x00}, 1, 0},
    {0x8A, (uint8_t[]){0x08}, 1, 0},
    {0x8B, (uint8_t[]){0x02}, 1, 0},
    {0x8C, (uint8_t[]){0xD8}, 1, 0},
    {0x8D, (uint8_t[]){0x04}, 1, 0},
    {0x8E, (uint8_t[]){0x00}, 1, 0},
    {0x8F, (uint8_t[]){0x00}, 1, 0},
    {0x90, (uint8_t[]){0x48}, 1, 0},
    {0x91, (uint8_t[]){0x00}, 1, 0},
    {0x92, (uint8_t[]){0x0A}, 1, 0},
    {0x93, (uint8_t[]){0x02}, 1, 0},
    {0x94, (uint8_t[]){0xDA}, 1, 0},
    {0x95, (uint8_t[]){0x04}, 1, 0},
    {0x96, (uint8_t[]){0x00}, 1, 0},
    {0x97, (uint8_t[]){0x00}, 1, 0},
    {0x98, (uint8_t[]){0x48}, 1, 0},
    {0x99, (uint8_t[]){0x00}, 1, 0},
    {0x9A, (uint8_t[]){0x0C}, 1, 0},
    {0x9B, (uint8_t[]){0x02}, 1, 0},
    {0x9C, (uint8_t[]){0xDC}, 1, 0},
    {0x9D, (uint8_t[]){0x04}, 1, 0},
    {0x9E, (uint8_t[]){0x00}, 1, 0},
    {0x9F, (uint8_t[]){0x00}, 1, 0},
    {0xA0, (uint8_t[]){0x48}, 1, 0},
    {0xA1, (uint8_t[]){0x00}, 1, 0},
    {0xA2, (uint8_t[]){0x05}, 1, 0},
    {0xA3, (uint8_t[]){0x02}, 1, 0},
    {0xA4, (uint8_t[]){0xD5}, 1, 0},
    {0xA5, (uint8_t[]){0x04}, 1, 0},
    {0xA6, (uint8_t[]){0x00}, 1, 0},
    {0xA7, (uint8_t[]){0x00}, 1, 0},
    {0xA8, (uint8_t[]){0x48}, 1, 0},
    {0xA9, (uint8_t[]){0x00}, 1, 0},
    {0xAA, (uint8_t[]){0x07}, 1, 0},
    {0xAB, (uint8_t[]){0x02}, 1, 0},
    {0xAC, (uint8_t[]){0xD7}, 1, 0},
    {0xAD, (uint8_t[]){0x04}, 1, 0},
    {0xAE, (uint8_t[]){0x00}, 1, 0},
    {0xAF, (uint8_t[]){0x00}, 1, 0},
    {0xB0, (uint8_t[]){0x48}, 1, 0},
    {0xB1, (uint8_t[]){0x00}, 1, 0},
    {0xB2, (uint8_t[]){0x09}, 1, 0},
    {0xB3, (uint8_t[]){0x02}, 1, 0},
    {0xB4, (uint8_t[]){0xD9}, 1, 0},
    {0xB5, (uint8_t[]){0x04}, 1, 0},
    {0xB6, (uint8_t[]){0x00}, 1, 0},
    {0xB7, (uint8_t[]){0x00}, 1, 0},
    {0xB8, (uint8_t[]){0x48}, 1, 0},
    {0xB9, (uint8_t[]){0x00}, 1, 0},
    {0xBA, (uint8_t[]){0x0B}, 1, 0},
    {0xBB, (uint8_t[]){0x02}, 1, 0},
    {0xBC, (uint8_t[]){0xDB}, 1, 0},
    {0xBD, (uint8_t[]){0x04}, 1, 0},
    {0xBE, (uint8_t[]){0x00}, 1, 0},
    {0xBF, (uint8_t[]){0x00}, 1, 0},
    {0xC0, (uint8_t[]){0x10}, 1, 0},
    {0xC1, (uint8_t[]){0x47}, 1, 0},
    {0xC2, (uint8_t[]){0x56}, 1, 0},
    {0xC3, (uint8_t[]){0x65}, 1, 0},
    {0xC4, (uint8_t[]){0x74}, 1, 0},
    {0xC5, (uint8_t[]){0x88}, 1, 0},
    {0xC6, (uint8_t[]){0x99}, 1, 0},
    {0xC7, (uint8_t[]){0x01}, 1, 0},
    {0xC8, (uint8_t[]){0xBB}, 1, 0},
    {0xC9, (uint8_t[]){0xAA}, 1, 0},
    {0xD0, (uint8_t[]){0x10}, 1, 0},
    {0xD1, (uint8_t[]){0x47}, 1, 0},
    {0xD2, (uint8_t[]){0x56}, 1, 0},
    {0xD3, (uint8_t[]){0x65}, 1, 0},
    {0xD4, (uint8_t[]){0x74}, 1, 0},
    {0xD5, (uint8_t[]){0x88}, 1, 0},
    {0xD6, (uint8_t[]){0x99}, 1, 0},
    {0xD7, (uint8_t[]){0x01}, 1, 0},
    {0xD8, (uint8_t[]){0xBB}, 1, 0},
    {0xD9, (uint8_t[]){0xAA}, 1, 0},
    {0xF3, (uint8_t[]){0x01}, 1, 0},
    {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0x21, (uint8_t[]){0x00}, 1, 0},
    {0x11, (uint8_t[]){0x00}, 1, 120},
    {0x29, (uint8_t[]){0x00}, 1, 0},
    {0x36, (uint8_t[]){0x00}, 1, 0},
};

// ─── Globals ──────────────────────────────────────────────────
static esp_lcd_panel_handle_t panel_handle = NULL;
static uint16_t lineBuf[LCD_W];

// ─── Encoder ──────────────────────────────────────────────────
volatile int encoderPos = 0;
int lastEncA = HIGH;
unsigned long lastEncTime = 0;
#define ENC_DEBOUNCE_MS 8

// ─── Haptic State Machine ─────────────────────────────────────
// Speed tracking window: count steps in last SPEED_WINDOW_MS
#define SPEED_WINDOW_MS 100      // measure window
#define INERTIA_THRESH_MED 6     // steps/100ms → medium inertia
#define INERTIA_THRESH_MAX 14    // steps/100ms → max inertia
#define BRAKE_IDLE_MS 130        // ms of stillness before brake fires
#define HEARTBEAT_PERIOD_MS 4000 // heartbeat every 4 seconds

struct HapticState {
  // Speed tracking
  unsigned long windowStart = 0;
  int stepsInWindow = 0;
  int lastSpeed = 0; // steps per SPEED_WINDOW_MS

  // Braking
  bool wasSpinning = false;
  bool brakeFired = false;
  unsigned long lastMoveTime = 0;

  // Heartbeat
  unsigned long lastHeartbeat = 0;
} h;

// ─── Haptic helper ────────────────────────────────────────────
void hapticPlay(uint8_t effectID) {
  if (!drvOK)
    return;
  drv.setWaveform(0, effectID);
  drv.setWaveform(1, 0);
  drv.run();
}

// ─── Startup haptic greeting (1 strong click + 1 soft bump) ──
void hapticGreeting() {
  if (!drvOK)
    return;
  drv.setWaveform(0, 1); // Strong Click 100%
  drv.setWaveform(1, 0);
  drv.run();
  delay(200);
  drv.setWaveform(0, 7); // Soft Bump 100%
  drv.setWaveform(1, 0);
  drv.run();
}

// ─── RGB565 helper (byte-swapped for QSPI) ───────────────────
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  uint16_t c =
      ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
  return (c >> 8) | (c << 8);
}

// ─── Fill screen ─────────────────────────────────────────────
void fillScreen(uint16_t color) {
  for (int x = 0; x < LCD_W; x++)
    lineBuf[x] = color;
  for (int y = 0; y < LCD_H; y++)
    esp_lcd_panel_draw_bitmap(panel_handle, 0, y, LCD_W, y + 1, lineBuf);
}

// ─── Color bar pattern ────────────────────────────────────────
void drawColorBars() {
  uint16_t colors[8] = {rgb565(255, 0, 0),     rgb565(0, 255, 0),
                        rgb565(0, 0, 255),     rgb565(255, 255, 0),
                        rgb565(0, 255, 255),   rgb565(255, 0, 255),
                        rgb565(255, 255, 255), rgb565(0, 0, 0)};
  for (int x = 0; x < LCD_W; x++)
    lineBuf[x] = colors[x * 8 / LCD_W];
  for (int y = 0; y < LCD_H; y++)
    esp_lcd_panel_draw_bitmap(panel_handle, 0, y, LCD_W, y + 1, lineBuf);
}

// ─── Gradient pattern ────────────────────────────────────────
void drawGradient() {
  for (int y = 0; y < LCD_H; y++) {
    uint8_t g = (uint8_t)(y * 255 / LCD_H);
    uint16_t c = rgb565(0, g, 255 - g);
    for (int x = 0; x < LCD_W; x++)
      lineBuf[x] = c;
    esp_lcd_panel_draw_bitmap(panel_handle, 0, y, LCD_W, y + 1, lineBuf);
  }
}

// ─── Patterns ────────────────────────────────────────────────
#define NUM_PATTERNS 5
int currentPattern = 0;

void drawPattern(int p) {
  const char *names[] = {"FULL RED", "FULL GREEN", "FULL BLUE", "COLOR BARS",
                         "GRADIENT"};
  Serial.printf("-> Pattern %d: %s\n", p, names[p]);
  switch (p) {
  case 0:
    fillScreen(rgb565(255, 0, 0));
    break;
  case 1:
    fillScreen(rgb565(0, 255, 0));
    break;
  case 2:
    fillScreen(rgb565(0, 0, 255));
    break;
  case 3:
    drawColorBars();
    break;
  case 4:
    drawGradient();
    break;
  }
}

// ─── Encoder read ─────────────────────────────────────────────
void updateEncoder() {
  if (millis() - lastEncTime < ENC_DEBOUNCE_MS)
    return;
  int a = digitalRead(ENC_A);
  if (a != lastEncA) {
    lastEncA = a;
    if (a == LOW) {
      int b = digitalRead(ENC_B);
      encoderPos += (b == HIGH) ? +1 : -1;
    }
    lastEncTime = millis();
  }
}

// ─── Haptic update — called every loop ───────────────────────
void updateHaptics(int delta) {
  unsigned long now = millis();

  // ── Speed window refresh ────────────────────────────────────
  if (now - h.windowStart >= SPEED_WINDOW_MS) {
    h.lastSpeed = h.stepsInWindow;
    h.stepsInWindow = 0;
    h.windowStart = now;
  }

  if (delta != 0) {
    // Count every step taken this window
    h.stepsInWindow += abs(delta);
    h.lastMoveTime = now;
    h.brakeFired = false;

    // ── Effect ① & ② — Click or Inertia ──────────────────────
    if (h.lastSpeed >= INERTIA_THRESH_MAX) {
      hapticPlay(HAPTIC_INERTIA_MAX);
      Serial.println("[HAP] INERTIA MAX");
      h.wasSpinning = true;
    } else if (h.lastSpeed >= INERTIA_THRESH_MED) {
      hapticPlay(HAPTIC_INERTIA_MED);
      Serial.println("[HAP] INERTIA MED");
      h.wasSpinning = true;
    } else {
      hapticPlay(HAPTIC_CLICK);
      Serial.println("[HAP] click");
      // Only mark wasSpinning if we were already spinning
      // (a slow step after fast spin doesn't reset it)
    }

    // Reset heartbeat timer while using the knob
    h.lastHeartbeat = now;
  }

  // ── Effect ③ — Braking: fire once when we stop ───────────────
  if (h.wasSpinning && !h.brakeFired &&
      (now - h.lastMoveTime) >= BRAKE_IDLE_MS) {
    hapticPlay(HAPTIC_BRAKE);
    Serial.println("[HAP] BRAKE");
    h.wasSpinning = false;
    h.brakeFired = true;
    h.lastHeartbeat = now; // reset heartbeat after brake
  }

  // ── Effect ④ — Heartbeat: periodic idle pulse ─────────────
  if ((now - h.lastHeartbeat) >= HEARTBEAT_PERIOD_MS && !h.wasSpinning) {
    hapticPlay(HAPTIC_HEARTBEAT);
    Serial.println("[HAP] heartbeat");
    h.lastHeartbeat = now;
  }
}

// ─── setup() ──────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== SH8601 AMOLED + DRV2605 Haptics ===");

  // 1. Power
  pinMode(POWER_EN, OUTPUT);
  digitalWrite(POWER_EN, HIGH);
  delay(200);

  // 2. Backlight OFF during init
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, LOW);

  // 3. Encoder
  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  lastEncA = digitalRead(ENC_A);

  // 4. DRV2605 Haptic Driver — its own I2C bus (SDA=11, SCL=12)
  Wire.begin(DRV_SDA, DRV_SCL);
  if (drv.begin()) {
    drv.selectLibrary(1);
    drv.setMode(DRV2605_MODE_INTTRIG);
    drvOK = true;
    Serial.println("DRV2605 OK");
  } else {
    Serial.println("DRV2605 NOT FOUND — haptics disabled");
  }

  // 5. SPI bus (QSPI 4-wire)
  const spi_bus_config_t buscfg = {
      .data0_io_num = LCD_D0,
      .data1_io_num = LCD_D1,
      .sclk_io_num = LCD_SCLK,
      .data2_io_num = LCD_D2,
      .data3_io_num = LCD_D3,
      .max_transfer_sz = LCD_W * LCD_H * LCD_BPP / 8,
  };
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));

  // 6. Panel IO
  esp_lcd_panel_io_handle_t io_handle = NULL;
  const esp_lcd_panel_io_spi_config_t io_config = {
      .cs_gpio_num = LCD_CS,
      .dc_gpio_num = -1,
      .spi_mode = 0,
      .pclk_hz = 40 * 1000 * 1000,
      .trans_queue_depth = 10,
      .on_color_trans_done = NULL,
      .user_ctx = NULL,
      .lcd_cmd_bits = 32,
      .lcd_param_bits = 8,
      .flags = {.quad_mode = true},
  };
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST,
                                           &io_config, &io_handle));

  // 7. Panel / vendor config
  sh8601_vendor_config_t vendor_config = {
      .init_cmds = lcd_init_cmds,
      .init_cmds_size = sizeof(lcd_init_cmds) / sizeof(lcd_init_cmds[0]),
      .flags = {.use_qspi_interface = 1},
  };
  const esp_lcd_panel_dev_config_t panel_config = {
      .reset_gpio_num = LCD_RST,
      .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
      .bits_per_pixel = LCD_BPP,
      .vendor_config = &vendor_config,
  };
  ESP_ERROR_CHECK(
      esp_lcd_new_panel_sh8601(io_handle, &panel_config, &panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
  Serial.println("Display OK");

  // 8. First frame + backlight
  drawPattern(currentPattern);
  delay(50);
  digitalWrite(LCD_BL, HIGH);

  // 9. Startup haptic greeting
  hapticGreeting();

  // 10. Init heartbeat timer
  h.windowStart = millis();
  h.lastHeartbeat = millis();

  Serial.println("Ready! Turn encoder | Serial: 0-4 = pattern");
}

// ─── loop() ───────────────────────────────────────────────────
void loop() {
  static int lastPos = 0;
  updateEncoder();

  int delta = encoderPos - lastPos;
  if (delta != 0) {
    currentPattern =
        ((currentPattern + delta) % NUM_PATTERNS + NUM_PATTERNS) % NUM_PATTERNS;
    lastPos = encoderPos;
    drawPattern(currentPattern);
  }

  // Haptics — always called (handles all 4 effects)
  updateHaptics(delta);

  // Serial manual pattern select
  if (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '4') {
      currentPattern = c - '0';
      drawPattern(currentPattern);
      hapticPlay(HAPTIC_CLICK);
    }
  }
}
