// Kamera (GC2145) über esp32-camera
#pragma once

#include <esp_camera.h>

#include "imaging.h"
#include "settings.h"

namespace cam {

bool begin(uint8_t mhz = 10);  // Kameratakt (XCLK) in MHz
bool restart(uint8_t mhz);     // neu starten (kein Bild darf gerade gehalten werden)
// 2x-Zoom direkt am Sensor (Ausschnitt in voller Sensorauflösung). begin() setzt ihn aus den
// Einstellungen. Nur aus dem Task aufrufen, der auch die Kamera bedient.
bool setZoom(bool on);
camera_fb_t* grab();  // neuestes Bild (RGB565, Big-Endian)
void release(camera_fb_t* fb);
// Vom Treiber verworfene, unvollständige Bilder ("cam_hal: FB-SIZE") seit dem letzten Aufruf.
// Die Meldungen selbst werden nicht mehr ausgegeben: Jede Zeile hielt den Kamera-Task auf
// Core 0 einige ms am seriellen Port fest, was weitere Fehlbilder nach sich zog.
uint32_t takeBadFrames();

// Sensor-Ausschnitt für ein Druckformat
img::Rect cropFor(Format f, int fw, int fh);

// Größe des fertigen Druckbilds (Breite immer PRINT_WIDTH)
void printSize(Format f, int& w, int& h);

// Liefert das Druckbild als Graustufen (malloc in PSRAM, Aufrufer gibt frei).
uint8_t* captureGray(const camera_fb_t* fb, const Settings& s, int& w, int& h);

// Farbiger Bildausschnitt des Formats in Sensorauflösung (RGB565 Big-Endian, gespiegelt /
// gedreht wie der Druck, ohne 90°-Drehung). Für die SD-Karte. malloc in PSRAM.
uint8_t* captureColor(const camera_fb_t* fb, const Settings& s, int& w, int& h);

}  // namespace cam
