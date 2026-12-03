#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>

namespace settings {

static Settings g_settings;
static bool g_dirty = false;
static uint32_t g_dirtyAt = 0;

Settings& get() { return g_settings; }

void load() {
  Preferences p;
  // read-write öffnen: beim allerersten Start existiert der Namensraum noch nicht
  if (!p.begin("thermocam", false)) return;
  Settings tmp;
  // Neue Felder werden hinten angehängt: ältere, kürzere Blöcke lassen sie auf Standard
  const size_t len = p.getBytesLength("s");
  if (len >= 2 && len <= sizeof(Settings)) {
    p.getBytes("s", &tmp, len);
    if (tmp.version == 5) tmp.version = 6;  // v5 -> v6: Vollbild als Standard (s. v13)
    if (tmp.version == 6) tmp.version = 7;  // v6 -> v7: sdSave (Standard aus Settings())
    // v7 -> v9: Belichtung, Ausrichtung, Auslöseton liegen hinter dem alten Block und
    // haben deshalb schon ihre Standardwerte
    if (tmp.version == 7) tmp.version = 10;  // weiter mit v10 -> v11
    if (tmp.version == 8) {  // v8 -> v9: Belichtung in ganzen Blenden, quer als Standard
      tmp.exposure = (int8_t)(tmp.exposure / 2);
      tmp.orient = Orient::Quer;
      tmp.version = 9;
    }
    if (tmp.version == 9) {  // v9 -> v10: Kameratakt wählbar
      tmp.camMhz = tmp.fastCam ? 16 : 10;
      tmp.version = 10;
    }
    if (tmp.version == 10) {  // v10 -> v11: Looks heißen ab Werk "Preset 1..3"
      static const char* const kOld[kLooks] = {"Natürlich", "Knackig", "Retro"};
      const Settings def;
      for (int i = 0; i < kLooks; ++i)
        if (!strcmp(tmp.looks[i].name, kOld[i])) memcpy(tmp.looks[i].name, def.looks[i].name, sizeof def.looks[i].name);
      tmp.version = 11;
    }
    if (tmp.version == 11) {  // v11 -> v12: Looks heißen nach ihrem Raster, neue Raster ab Werk
      const Settings def;
      for (int i = 0; i < kLooks; ++i) {
        char old[16];
        snprintf(old, sizeof old, "Preset %d", i + 1);
        if (!strcmp(tmp.looks[i].name, old)) tmp.looks[i] = def.looks[i];  // unverändert benannt
      }
      tmp.version = 12;
    }
    if (tmp.version == 12) {  // v12 -> v13: nur noch Vollbild/Quadrat/Wide, nur noch eine Querlage
      const uint8_t f = (uint8_t)tmp.format;  // alt: 0 Hoch, 1 Quadrat, 2 Quer, 3 Quer gross, 4 Vollbild
      tmp.format = f == 1 ? Format::Square : Format::Screen;
      if ((uint8_t)tmp.orient >= (uint8_t)Orient::COUNT) tmp.orient = Orient::Quer;  // Quer rechts
      tmp.version = 13;
    }
    if (tmp.version == Settings().version) g_settings = tmp;
  }
  p.end();
}

void save() {
  Preferences p;
  if (!p.begin("thermocam", false)) return;
  p.putBytes("s", &g_settings, sizeof(Settings));
  p.end();
  g_dirty = false;
}

void markDirty() {
  g_dirty = true;
  g_dirtyAt = millis();
}

void loop() {
  if (g_dirty && millis() - g_dirtyAt > 3000) save();
}

const char* formatName(Format f, Orient o) {
  // Seitenverhältnis so, wie man die Kamera hält (Breite:Höhe); Display 240x284 ~ 5:6
  const bool quer = o == Orient::Quer;
  switch (f) {
    case Format::Screen: return quer ? "Vollbild 6:5" : "Vollbild 5:6";
    case Format::Square: return "Quadrat 1:1";
    case Format::Wide: return quer ? "Wide 12:5" : "Wide 5:12";
    default: return "?";
  }
}

const char* lightName(Light l) {
  switch (l) {
    case Light::Off: return "Aus";
    case Light::Flash: return "Blitz";
    case Light::On: return "Dauer";
    default: return "?";
  }
}

const char* sdSaveName(SdSave v) {
  switch (v) {
    case SdSave::Off: return "Aus";
    case SdSave::Photo: return "Foto";
    case SdSave::Both: return "Foto+Druck";
    default: return "?";
  }
}

int camMhzIndex(uint8_t mhz) {
  for (int i = 0; i < kCamMhzCount; ++i)
    if (kCamMhz[i] == mhz) return i;
  return 1;
}

const char* orientName(Orient o) {
  switch (o) {
    case Orient::Hoch: return "Hoch";
    case Orient::Quer: return "Quer";
    default: return "?";
  }
}

String exposureText(int ev) {
  if (!ev) return "0";
  return (ev > 0 ? "+" : "-") + String(abs(ev));
}

const char* speedName(Speed s) {
  switch (s) {
    case Speed::Fast: return "Schnell";
    case Speed::Normal: return "Normal";
    case Speed::Slow: return "Langsam";
    default: return "?";
  }
}

uint8_t speedValue(Speed s) {
  switch (s) {
    case Speed::Fast: return 10;
    case Speed::Slow: return 40;
    default: return 22;
  }
}

const char* protoName(ProtoChoice p) {
  switch (p) {
    case ProtoChoice::Auto: return "Auto";
    case ProtoChoice::V5G: return "V5G";
    case ProtoChoice::V5X: return "V5X";
    default: return "?";
  }
}

void resetLook(Settings& s, int index) {
  if (index < 0 || index >= kLooks) return;
  const Settings def;
  Look& l = s.looks[index];
  char name[sizeof l.name];
  memcpy(name, l.name, sizeof name);
  const bool own = strcmp(l.name, img::ditherName(l.dither)) != 0;  // selbst benannt
  l = def.looks[index];
  if (own) memcpy(l.name, name, sizeof name);  // sonst Werksname (= Raster)
}

void setDither(Look& l, img::Dither d) {
  if (!strcmp(l.name, img::ditherName(l.dither))) snprintf(l.name, sizeof l.name, "%s", img::ditherName(d));
  l.dither = d;
}

void setLookName(Look& l, const char* name) {
  while (*name == ' ') ++name;
  // Nur vollständige UTF-8-Zeichen übernehmen, die in den Puffer passen
  size_t out = 0, i = 0;
  while ((unsigned char)name[i] >= 0x20) {
    const unsigned char c = (unsigned char)name[i];
    size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!len) break;  // ungültiges Zeichen
    for (size_t k = 1; k < len; ++k)
      if (((unsigned char)name[i + k] & 0xC0) != 0x80) len = 0;
    if (!len || out + len > sizeof(l.name) - 1) break;
    memcpy(l.name + out, name + i, len);
    out += len;
    i += len;
  }
  while (out > 0 && l.name[out - 1] == ' ') --out;
  l.name[out] = 0;
  if (!out) snprintf(l.name, sizeof l.name, "Look");
}

img::ProcParams procParams(const Settings& s, uint8_t lo, uint8_t hi) {
  const Look& l = look(s);
  img::ProcParams p;
  p.tone.brightness = l.brightness;
  p.tone.exposure = s.exposure;
  p.tone.contrast = l.contrast;
  p.tone.gamma10 = l.gamma10;
  p.tone.autoLevel = l.autoLevel;
  p.tone.lo = lo;
  p.tone.hi = hi;
  p.sharpen = l.sharpen;
  p.dither = l.dither;
  return p;
}

}  // namespace settings
