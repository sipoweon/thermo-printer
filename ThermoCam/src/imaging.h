// Bildverarbeitung für den 1-Bit-Thermodruck. Plattformunabhängig.
//
// Graustufen-Konvention: 0 = schwarz, 255 = weiß (Papier).
// 1-Bit-Ausgabe:         1 = schwarzer Punkt, 0 = Papier.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace img {

enum class Dither : uint8_t { Atkinson = 0, FloydSteinberg, Bayer, Threshold, COUNT };
const char* ditherName(Dither d);

struct Rect {
  int x, y, w, h;
};

struct ToneParams {
  int8_t brightness = 0;  // -5..+5
  int8_t contrast = 0;    // -5..+5
  uint8_t gamma10 = 12;   // Gamma * 10 (>10 hellt Mitteltöne auf, gleicht Punktzuwachs aus)
  bool autoLevel = true;  // Histogramm strecken (lo/hi)
  uint8_t lo = 0, hi = 255;
};

struct ProcParams {
  ToneParams tone;
  uint8_t sharpen = 1;  // 0..3
  Dither dither = Dither::Atkinson;
};

// Tonwertkurve als 256er-Tabelle
void buildLut(const ToneParams& t, uint8_t lut[256]);
void applyLut(uint8_t* g, size_t n, const uint8_t lut[256]);

// Robuste Schwarz-/Weißpunkte (Perzentile) für Auto-Level
void findLevels(const uint8_t* g, size_t n, uint8_t& lo, uint8_t& hi, float clip = 0.01f);

// Kamera-Bild (RGB565, Big-Endian wie vom Sensor geliefert) -> Graustufen.
// Schneidet `crop` aus, skaliert auf dw x dh (2x2-Supersampling), optional
// gespiegelt / auf dem Kopf.
void sampleRgb565BE(const uint8_t* fb, int fw, int fh, const Rect& crop, uint8_t* dst, int dw,
                    int dh, bool mirror, bool flip);

// Bild 90° im Uhrzeigersinn drehen: src w x h -> dst h x w
void rotate90cw(const uint8_t* src, int w, int h, uint8_t* dst);

// Unscharf maskieren (3x3), amount 0..3. `tmp` braucht 3*w Bytes.
void sharpen(uint8_t* g, int w, int h, int amount, uint8_t* tmp);

// Rastern. `out` darf identisch mit `g` sein. Liefert 0/1 pro Pixel.
// Gibt false zurück, wenn kein Speicher für Fehlerpuffer da war.
bool dither(uint8_t* g, int w, int h, Dither mode, uint8_t* out);

// 1-Bit-Bild (0/1 pro Pixel) als BMP-Datei (1 = schwarz, 203 dpi). malloc, Aufrufer gibt frei.
uint8_t* makeBmp1(const uint8_t* bits, int w, int h, size_t& len);

// Komplette Druck-Pipeline: Tonwert -> Schärfen -> Rastern (in-place, g wird zu 0/1)
bool process(uint8_t* g, int w, int h, const ProcParams& p);

}  // namespace img
