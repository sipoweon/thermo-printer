// Board-Grundfunktionen: Display, Touch, IO-Expander (Strom, Licht, LED)
#pragma once

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "config.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI _bus;
  lgfx::Touch_CST816S _touch;

 public:
  LGFX();
};

extern LGFX lcd;

namespace board {
bool begin();                      // I2C + AW9523, Versorgung halten
void setBacklight(uint8_t level);  // 0..10
void setLight(bool on);            // Zusatzlicht
void setRgb(uint8_t r, uint8_t g, uint8_t b);
bool shutterDown();                // AI-Taste gedrückt?
bool readTouch(int& x, int& y);    // korrigierte Display-Koordinaten
void setSpeaker(bool on);          // Lautsprecher-Verstärker (sonst stumm)
// Aus: Display, Licht und Peripherie abschalten, Tiefschlaf. AI-Taste (GPIO0) mindestens
// POWER_ON_HOLD_MS halten weckt die Kamera beim Loslassen wieder (= Neustart). Wartet, bis die Taste losgelassen ist.
void powerOff();

// Display und SD-Karte teilen sich die CS-Leitung: Zugriffe gegenseitig ausschließen
void lockDisplay();
void unlockDisplay();
}  // namespace board
