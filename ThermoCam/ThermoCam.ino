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
  delay(50);
  Serial.println("\n[ThermoCam] Start");

  settings::load();
  board::begin();  // hält die Versorgung (Akku) und schaltet den Lautsprecher stumm

  lcd.init();
  // Startschrift in der eingestellten Ausrichtung, danach wieder 0 (die Oberfläche dreht
  // nur ihren Canvas, siehe ui.cpp)
  const Orient o = settings::get().orient;
  lcd.setRotation(o == Orient::QuerLinks ? 1 : o == Orient::QuerRechts ? 3 : 0);
  lcd.fillScreen(TFT_BLACK);
  lcd.setFont(&lgfx::fonts::efontJA_16);
  lcd.setTextColor(TFT_WHITE);
  lcd.setTextDatum(lgfx::textdatum_t::middle_center);
  lcd.drawString("ThermoCam", lcd.width() / 2, lcd.height() / 2);
  lcd.setRotation(0);
  board::setBacklight(settings::get().lcdLevel);

  const bool camOk = cam::begin(settings::get().fastCam);
  sound::begin();  // Auslöseton (I2S), Verstärker bleibt bis zum Ton stumm
  printer::begin();
  web::begin();
  ui::begin(camOk);
  storage::begin();  // SD-Karte im Hintergrund einbinden
  Serial.printf("[ThermoCam] Kamera %s, PSRAM %u KB\n", camOk ? "ok" : "FEHLER",
                (unsigned)(ESP.getPsramSize() / 1024));
}

void loop() { ui::loop(); }
