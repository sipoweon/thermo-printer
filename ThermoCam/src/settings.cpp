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
  if (p.getBytesLength("s") == sizeof(Settings)) {
    p.getBytes("s", &tmp, sizeof(Settings));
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

const char* formatName(Format f) {
  switch (f) {
    case Format::Portrait: return "Hoch 3:4";
    case Format::Square: return "Quadrat";
    case Format::Landscape: return "Quer 4:3";
    case Format::LandscapeBig: return "Quer gross";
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

img::ProcParams procParams(const Settings& s, uint8_t lo, uint8_t hi) {
  img::ProcParams p;
  p.tone.brightness = s.brightness;
  p.tone.contrast = s.contrast;
  p.tone.gamma10 = s.gamma10;
  p.tone.autoLevel = s.autoLevel;
  p.tone.lo = lo;
  p.tone.hi = hi;
  p.sharpen = s.sharpen;
  p.dither = s.dither;
  return p;
}

}  // namespace settings
