// ThermoCam – Sofortbildkamera aus Elecrow AI Camera Module + BLE-Thermodrucker
//
// Core 1: Kamera, Vorschau, Bedienung (Arduino-loop)
// Core 0: BLE-Druckertask (Verbindung, Rastern in Druckauflösung, Senden),
//         Web-Task (WLAN-Einstellungsseite fürs Handy, nur bei Bedarf aktiv)
#include <Arduino.h>

#include "src/board.h"
#include "src/camera.h"
#include "src/printer.h"
#include "src/settings.h"
#include "src/sound.h"
#include "src/ui.h"
#include "src/storage.h"
#include "src/web.h"

void setup() {
  Serial.begin(115200);
  // Startgrund: zweimal hintereinander POWERON heißt, der Start lief doppelt
  static const char* const kReason[] = {"?",     "POWERON", "EXT",   "SW",  "PANIC", "INT_WDT",
                                        "TASK_WDT", "WDT",   "DEEPSLEEP", "BROWNOUT", "SDIO",
                                        "USB",   "JTAG",    "EFUSE", "PWR_GLITCH", "CPU_LOCKUP"};
  const int r = (int)esp_reset_reason();
  Serial.printf("\n[ThermoCam] Start (%s) nach %lu ms\n",
                r >= 0 && r < (int)(sizeof kReason / sizeof *kReason) ? kReason[r] : "?",
                (unsigned long)millis());

  settings::load();
  board::begin();  // hält die Versorgung (Akku) und schaltet den Lautsprecher stumm

  lcd.init();
  // Startschrift in der eingestellten Ausrichtung, danach wieder 0 (die Oberfläche dreht
  // nur ihren Canvas, siehe ui.cpp)
  const Orient o = settings::get().orient;
  lcd.setRotation(o == Orient::Quer ? 1 : 0);
  lcd.fillScreen(TFT_BLACK);
  lcd.setFont(&lgfx::fonts::efontJA_16);
  lcd.setTextColor(TFT_WHITE);
  lcd.setTextDatum(lgfx::textdatum_t::middle_center);
  lcd.drawString("ThermoCam", lcd.width() / 2, lcd.height() / 2);
  lcd.setRotation(0);
  board::setBacklight(settings::get().lcdLevel);

  Serial.printf("[boot] Display an nach %lu ms\n", (unsigned long)millis());
  const bool camOk = cam::begin(settings::get().camMhz);
  Serial.printf("[boot] Kamera bereit nach %lu ms\n", (unsigned long)millis());
  sound::begin(settings::get().shutterSound);  // Auslöseton (I2S), Verstärker bleibt stumm
  printer::begin();
  web::begin();
  ui::begin(camOk);
  storage::begin();  // SD-Karte im Hintergrund einbinden
  Serial.printf("[ThermoCam] Kamera %s, PSRAM %u KB\n", camOk ? "ok" : "FEHLER",
                (unsigned)(ESP.getPsramSize() / 1024));
}

void loop() { ui::loop(); }
