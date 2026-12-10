// Auslöseton über den eingebauten Lautsprecher (NS4168, I2S).
// Der Verstärker wird vom Aufrufer (UI-Task, I2C) nur während des Tons eingeschaltet:
//   board::setSpeaker(true); sound::shutter();   ...   if (!sound::busy()) board::setSpeaker(false);
#pragma once

#include <stdint.h>

namespace sound {
constexpr int kCount = 6;             // 0 = aus, 1..5 Geräusche
const char* name(int i);              // "Off", "Click", "SLR", ...
void begin(int sound);                // I2S einrichten, Ton vorberechnen, Wiedergabe-Task starten
void select(int sound);               // anderen Ton vorberechnen (nicht während er spielt)
int selected();
void shutter();                       // Auslöseton im Hintergrund abspielen (kehrt sofort zurück)
bool busy();                          // spielt noch (Verstärker anlassen)
}  // namespace sound
