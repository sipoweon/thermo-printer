// Auslöseton über den eingebauten Lautsprecher (NS4168, I2S).
// Der Verstärker wird vom Aufrufer (UI-Task, I2C) nur während des Tons eingeschaltet:
//   board::setSpeaker(true); sound::shutter();   ...   if (!sound::busy()) board::setSpeaker(false);
#pragma once

namespace sound {
void begin();    // I2S einrichten, Ton vorberechnen, Wiedergabe-Task (Core 0) starten
void shutter();  // Auslöseton im Hintergrund abspielen (kehrt sofort zurück)
bool busy();     // spielt noch (Verstärker anlassen)
}  // namespace sound
