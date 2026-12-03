// Fotos auf der microSD-Karte speichern (im Hintergrund, Core 0).
//
//   /ThermoCam/IMG_0001.jpg        Farbfoto (Bildausschnitt des Formats, Kameraauflösung)
//   /ThermoCam/IMG_0001_druck.bmp  genau das gedruckte Schwarzweißbild (1 Bit, 203 dpi)
#pragma once

#include <stdint.h>

#include "imaging.h"

namespace storage {

enum class State : uint8_t { Unknown, NoCard, Ready, Error };

void begin();  // Task anlegen, Karte im Hintergrund einbinden
State state();
const char* stateText();  // kurz, für Menü/Handy: "12 Bilder · 3.1 GB frei"
void recheck();           // Karte (erneut) suchen, z. B. nach dem Einstecken

// false = gerade keine Karte (sucht höchstens jede Minute neu) -> Foto gar nicht erst kopieren
bool accepting();

// Übergibt ein Foto zum Speichern. rgb565 (Big-Endian) und gray gehören danach dem
// Speichermodul (beide PSRAM, gray darf nullptr sein = kein Druckbild).
// false = Warteschlange voll / keine Karte (Puffer bleiben beim Aufrufer).
// turns: Vierteldrehungen gegen den Uhrzeigersinn (Querformat), damit die Bilder am
// Rechner aufrecht stehen. Der Druck selbst bleibt, wie er ist.
bool queuePhoto(uint8_t* rgb565, int w, int h, uint8_t* gray, int gw, int gh,
                const img::ProcParams& print, uint8_t turns = 0);

// Letzte Meldung (z. B. Fehler) für einen Hinweis auf dem Display
const char* message(uint32_t& at);

}  // namespace storage
