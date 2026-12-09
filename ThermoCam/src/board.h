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
bool shutterDown();                // AI-Taste (oder externer Auslöser) gedrückt?
// Externer Auslöser an der UART-Buchse (RX = GPIO44) an/aus. An: RX ist kein serieller
// Eingang mehr, und "aus" ist ein leichter Schlaf, aus dem beide Tasten wecken.
void setExtShutter(bool on);
bool readTouch(int& x, int& y);    // korrigierte Display-Koordinaten
void setSpeaker(bool on);          // Lautsprecher-Verstärker (sonst stumm)
// Aus: Display, Licht und Peripherie abschalten, Tiefschlaf. AI-Taste (GPIO0) mindestens
// POWER_ON_HOLD_MS halten weckt die Kamera beim Loslassen wieder (= Neustart). Wartet, bis die Taste losgelassen ist.
// Mit externem Auslöser leichter Schlaf statt Tiefschlaf (GPIO44 kann nicht aus dem
// Tiefschlaf wecken); Funk muss dann schon aus sein.
void powerOff();

// Display und SD-Karte teilen sich die CS-Leitung: Zugriffe gegenseitig ausschließen
void lockDisplay();
void unlockDisplay();
}  // namespace board
