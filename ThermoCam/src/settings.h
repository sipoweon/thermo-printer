// Einstellungen (im NVS-Flash gespeichert)
#pragma once

#include <stdint.h>

#include "imaging.h"

enum class Format : uint8_t { Portrait = 0, Square, Landscape, LandscapeBig, COUNT };
enum class Light : uint8_t { Off = 0, Flash, On, COUNT };
enum class ProtoChoice : uint8_t { Auto = 0, V5G, V5X, COUNT };
// Motortempo beim Drucken. Langsamer = mehr Zugkraft (dickes/Sticker-Papier)
enum class Speed : uint8_t { Fast = 0, Normal, Slow, COUNT };

struct Settings {
  uint8_t version = 4;
  Format format = Format::Portrait;
  img::Dither dither = img::Dither::Atkinson;
  int8_t brightness = 0;   // -5..5
  int8_t contrast = 1;     // -5..5
  uint8_t gamma10 = 12;    // 5..25
  uint8_t sharpen = 1;     // 0..3
  bool autoLevel = true;
  uint8_t density = 3;     // 1..5
  uint8_t feedRows = 80;   // leere Zeilen nach dem Bild (zum Abreißen)
  Speed speed = Speed::Normal;
  bool mirror = false;
  bool flip = false;
  Light light = Light::Off;
  uint8_t lcdLevel = 8;    // 1..10
  ProtoChoice protocol = ProtoChoice::Auto;
  char printerAddr[18] = "";   // gespeicherter Drucker (leer = automatisch)
  uint8_t printerAddrType = 0;
  char printerName[24] = "";
};

namespace settings {
Settings& get();
void load();
void save();          // sofort speichern
void markDirty();     // verzögert speichern (Flash schonen)
void loop();          // speichert, wenn länger nichts geändert wurde

const char* formatName(Format f);
const char* lightName(Light l);
const char* protoName(ProtoChoice p);
const char* speedName(Speed s);
uint8_t speedValue(Speed s);  // V5G-Befehl BD: Schrittzeit des Motors (größer = langsamer)

img::ProcParams procParams(const Settings& s, uint8_t lo, uint8_t hi);
}  // namespace settings
