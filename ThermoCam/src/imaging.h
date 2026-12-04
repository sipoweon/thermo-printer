// Bildverarbeitung für den 1-Bit-Thermodruck. Plattformunabhängig.
//
// Graustufen-Konvention: 0 = schwarz, 255 = weiß (Papier).
// 1-Bit-Ausgabe:         1 = schwarzer Punkt, 0 = Papier.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace img {

// Gespeichert in den Einstellungen: Reihenfolge nur mit Migration ändern (settings.cpp)
enum class Dither : uint8_t {
  Atkinson = 0,  // 6/8 des Fehlers an 6 Nachbarn: kontrastreich, Lichter reißen aus
  Stucki,        // voller Fehler an 12 Nachbarn: ruhigste Verläufe
  BlueNoise,     // Schwellenmatrix ohne Muster (Void-and-Cluster)
  Halftone,      // runde Punkte wie im Zeitungsdruck (45°)
  Bayer,         // Kreuzraster
  Threshold,     // reines Schwarzweiß
  COUNT
};
const char* ditherName(Dither d);

struct Rect {
  int x, y, w, h;
};

struct ToneParams {
  int8_t brightness = 0;  // -5..+5
  int8_t exposure = 0;    // Belichtungskorrektur in Blenden (-3..+3)
  int8_t contrast = 0;    // -5..+5
  uint8_t gamma10 = 12;   // Gamma * 10 (>10 hellt Mitteltöne auf, gleicht Punktzuwachs aus)
  bool autoLevel = true;  // Histogramm strecken (lo/hi)
  int8_t density = 0;     // Druckdichte in Software, -2..+2 (Dichte 1..5): Mitteltöne heller/dunkler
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

// Robuste Schwarz-/Weißpunkte aus einem fertigen Histogramm (n = Anzahl Pixel)
void levelsFromHist(const uint32_t hist[256], size_t n, uint8_t& lo, uint8_t& hi,
                    float clip = 0.01f);

// ---- Schnelle Sucher-Pipeline -------------------------------------------------------
// Arbeitet Zeile für Zeile: Abtasten -> Tonwert (LUT) -> Schärfen -> Rastern -> emit().
// Alles in kleinen Zeilenpuffern (scratch), das ganze Bild liegt nie zwischengespeichert vor.
// Mehrere Aufrufe mit verschiedenen Zeilenbereichen dürfen parallel laufen (je eigener
// scratch); `warmup` Zeilen vor y0 werden mitgerastert, aber nicht ausgegeben, damit an der
// Nahtstelle kein Sprung in der Fehlerverteilung entsteht.
struct PreviewParams {
  const uint8_t* fb;  // RGB565 Big-Endian
  int fw, fh;
  Rect crop;
  int dw, dh;
  bool mirror, flip;
  const uint8_t* lut;  // 256 Einträge (Tonwert)
  uint8_t sharpen;     // 0..3
  Dither dither;
};
typedef void (*RowFn)(void* ctx, int y, const uint8_t* bits);  // bits: dw Bytes 0/1
size_t previewScratchSize(int dw);
// hist (darf nullptr sein) zählt die Graustufen *vor* der LUT der Zeilen [y0, y1)
void previewRows(const PreviewParams& p, int y0, int y1, int warmup, uint8_t* scratch,
                 uint32_t* hist, RowFn emit, void* ctx);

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
