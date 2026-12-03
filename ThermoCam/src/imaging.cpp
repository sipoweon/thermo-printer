#include "imaging.h"

#include "dither_tables.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace img {

const char* ditherName(Dither d) {
  switch (d) {
    case Dither::Atkinson: return "Atkinson";
    case Dither::FloydSteinberg: return "Floyd-St.";
    case Dither::Bayer: return "Bayer";
    case Dither::Threshold: return "Schwelle";
    case Dither::Stucki: return "Stucki";
    case Dither::SierraLite: return "Sierra Lite";
    case Dither::BlueNoise: return "Blue Noise";
    case Dither::Halftone: return "Halbton";
    default: return "?";
  }
}

static inline uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

// ---------------------------------------------------------------- Tonwert ----
void buildLut(const ToneParams& t, uint8_t lut[256]) {
  int lo = t.autoLevel ? t.lo : 0;
  int hi = t.autoLevel ? t.hi : 255;
  if (hi - lo < 16) hi = lo + 16;
  const float c = 1.0f + 0.12f * t.contrast;
  const float b = 0.05f * t.brightness;
  const float gexp = 10.0f / (float)(t.gamma10 ? t.gamma10 : 10);
  // Belichtung: Licht mal 2^(Blenden). Bei Gamma 2.2 der Kamera ist das im Tonwert
  // ein Faktor 2^(Blenden / 2.2) – Lichter laufen bei "+" aus, Schatten saufen bei "-" ab.
  const float ev = t.exposure ? exp2f(t.exposure / 2.2f) : 1.0f;
  for (int v = 0; v < 256; ++v) {
    float x = (float)(v - lo) / (float)(hi - lo);
    if (x < 0) x = 0;
    if (x > 1) x = 1;
    x *= ev;
    if (x > 1) x = 1;
    x = (x - 0.5f) * c + 0.5f + b;
    if (x < 0) x = 0;
    if (x > 1) x = 1;
    x = powf(x, gexp);
    lut[v] = clamp8((int)lrintf(x * 255.0f));
  }
}

void applyLut(uint8_t* g, size_t n, const uint8_t lut[256]) {
  for (size_t i = 0; i < n; ++i) g[i] = lut[g[i]];
}

void levelsFromHist(const uint32_t hist[256], size_t n, uint8_t& lo, uint8_t& hi, float clip) {
  if (!n) {
    lo = 0; hi = 255;
    return;
  }
  const uint32_t limit = (uint32_t)(clip * (float)n);
  uint32_t acc = 0;
  int l = 0, h = 255;
  for (l = 0; l < 255; ++l) {
    acc += hist[l];
    if (acc > limit) break;
  }
  acc = 0;
  for (h = 255; h > 0; --h) {
    acc += hist[h];
    if (acc > limit) break;
  }
  if (h - l < 48) {  // fast einfarbige Szene: nicht übertreiben
    const int mid = (l + h) / 2;
    l = mid - 24 < 0 ? 0 : mid - 24;
    h = l + 48 > 255 ? 255 : l + 48;
  }
  lo = (uint8_t)l;
  hi = (uint8_t)h;
}

void findLevels(const uint8_t* g, size_t n, uint8_t& lo, uint8_t& hi, float clip) {
  uint32_t hist[256] = {0};
  for (size_t i = 0; i < n; ++i) hist[g[i]]++;
  levelsFromHist(hist, n, lo, hi, clip);
}

// ------------------------------------------------------------ Abtastung ----
// Luminanz aus RGB565 (Big-Endian) als Summe zweier Tabellen: Y = LH[hi] + LL[lo]
static uint16_t g_lumHi[256], g_lumLo[256];
static bool g_lumInit = false;

static void initLum() {
  // r8 = r5*8.226, g8 = g6*4.048, b8 = b5*8.226 ; Y = 0.299R + 0.587G + 0.114B  (x256)
  for (int v = 0; v < 256; ++v) {
    const int r5 = v >> 3, gHi = v & 7;
    g_lumHi[v] = (uint16_t)lrintf(76.6f * 8.226f * r5 + 150.3f * 4.048f * (gHi << 3));
    const int gLo = v >> 5, b5 = v & 31;
    g_lumLo[v] = (uint16_t)lrintf(150.3f * 4.048f * gLo + 29.2f * 8.226f * b5);
  }
  g_lumInit = true;
}

static inline int lumAt(const uint8_t* fb, int fw, int x, int y) {
  const uint8_t* p = fb + ((size_t)y * fw + x) * 2;
  return (g_lumHi[p[0]] + g_lumLo[p[1]]) >> 8;
}

void sampleRgb565BE(const uint8_t* fb, int fw, int fh, const Rect& crop, uint8_t* dst, int dw,
                    int dh, bool mirror, bool flip) {
  if (!g_lumInit) initLum();
  // 16.16-Festkomma: Quell-Schrittweite pro Zielpixel
  const int32_t sx = (int32_t)(((int64_t)crop.w << 16) / dw);
  const int32_t sy = (int32_t)(((int64_t)crop.h << 16) / dh);
  for (int dy = 0; dy < dh; ++dy) {
    const int ty = flip ? (dh - 1 - dy) : dy;
    const int32_t fy = ((int32_t)crop.y << 16) + ty * sy;
    int y0 = (fy + sy / 4) >> 16, y1 = (fy + (sy * 3) / 4) >> 16;
    if (y0 >= fh) y0 = fh - 1;
    if (y1 >= fh) y1 = fh - 1;
    if (y0 < 0) y0 = 0;
    if (y1 < 0) y1 = 0;
    uint8_t* out = dst + (size_t)dy * dw;
    for (int dx = 0; dx < dw; ++dx) {
      const int tx = mirror ? (dw - 1 - dx) : dx;
      const int32_t fx = ((int32_t)crop.x << 16) + tx * sx;
      int x0 = (fx + sx / 4) >> 16, x1 = (fx + (sx * 3) / 4) >> 16;
      if (x0 >= fw) x0 = fw - 1;
      if (x1 >= fw) x1 = fw - 1;
      if (x0 < 0) x0 = 0;
      if (x1 < 0) x1 = 0;
      const int s = lumAt(fb, fw, x0, y0) + lumAt(fb, fw, x1, y0) + lumAt(fb, fw, x0, y1) +
                    lumAt(fb, fw, x1, y1);
      out[dx] = clamp8((s + 2) >> 2);
    }
  }
}

void rotate90cw(const uint8_t* src, int w, int h, uint8_t* dst) {
  // dst ist h breit und w hoch
  for (int y = 0; y < w; ++y)
    for (int x = 0; x < h; ++x) dst[(size_t)y * h + x] = src[(size_t)(h - 1 - x) * w + y];
}

// ------------------------------------------------------------- Schärfen ----
void sharpen(uint8_t* g, int w, int h, int amount, uint8_t* tmp) {
  static const int kK[4] = {0, 64, 128, 200};  // k * 256
  if (amount <= 0 || w < 3 || h < 3) return;
  const int k = kK[amount > 3 ? 3 : amount];
  uint8_t* prev = tmp;
  uint8_t* cur = tmp + w;
  memcpy(prev, g, w);
  memcpy(cur, g, w);
  for (int y = 0; y < h; ++y) {
    const uint8_t* next = (y + 1 < h) ? g + (size_t)(y + 1) * w : cur;
    uint8_t* out = g + (size_t)y * w;
    for (int x = 0; x < w; ++x) {
      const int c = cur[x];
      const int l = cur[x > 0 ? x - 1 : x];
      const int r = cur[x + 1 < w ? x + 1 : x];
      const int lap = 4 * c - l - r - prev[x] - next[x];
      out[x] = clamp8(c + ((k * lap) >> 8));
    }
    memcpy(prev, cur, w);
    if (y + 1 < h) memcpy(cur, g + (size_t)(y + 1) * w, w);  // noch unverändert
  }
}

// -------------------------------------------------------------- Rastern ----
static const uint8_t kBayer8[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};

// -------------------------------------------------------- Sucher-Pipeline ----
namespace {
struct Scratch {
  int32_t* xo0;  // Byte-Offsets der beiden Abtastspalten je Zielpixel
  int32_t* xo1;
  uint8_t* rows[3];  // Tonwert-Zeilen: vorige, aktuelle, nächste
  uint8_t* sharp;    // geschärfte Zeile
  uint8_t* bits;     // gerasterte Zeile
  int16_t* err;      // 3 Fehlerzeilen à (dw + 4)
};

Scratch layout(uint8_t* m, int dw) {
  Scratch sc;
  // int32-Tabellen zuerst (Ausrichtung)
  sc.xo0 = (int32_t*)m;
  sc.xo1 = sc.xo0 + dw;
  int16_t* e = (int16_t*)(sc.xo1 + dw);
  sc.err = e;
  uint8_t* b = (uint8_t*)(e + 3 * (dw + 4));
  for (int i = 0; i < 3; ++i) sc.rows[i] = b + (size_t)i * dw;
  sc.sharp = b + (size_t)3 * dw;
  sc.bits = b + (size_t)4 * dw;
  return sc;
}

// Eine Zielzeile abtasten (2x2 wie sampleRgb565BE), optional ins Histogramm, dann LUT
void sampleRow(const PreviewParams& p, const Scratch& sc, int dy, uint8_t* out, uint32_t* hist) {
  const int32_t sy = (int32_t)(((int64_t)p.crop.h << 16) / p.dh);
  const int ty = p.flip ? (p.dh - 1 - dy) : dy;
  const int32_t fy = ((int32_t)p.crop.y << 16) + ty * sy;
  int y0 = (fy + sy / 4) >> 16, y1 = (fy + (sy * 3) / 4) >> 16;
  y0 = y0 < 0 ? 0 : (y0 >= p.fh ? p.fh - 1 : y0);
  y1 = y1 < 0 ? 0 : (y1 >= p.fh ? p.fh - 1 : y1);
  const uint8_t* r0 = p.fb + (size_t)y0 * p.fw * 2;
  const uint8_t* r1 = p.fb + (size_t)y1 * p.fw * 2;
  const uint8_t* lut = p.lut;
  for (int dx = 0; dx < p.dw; ++dx) {
    const uint8_t* a = r0 + sc.xo0[dx];
    const uint8_t* b = r0 + sc.xo1[dx];
    const uint8_t* c = r1 + sc.xo0[dx];
    const uint8_t* d = r1 + sc.xo1[dx];
    const int s = ((g_lumHi[a[0]] + g_lumLo[a[1]]) >> 8) + ((g_lumHi[b[0]] + g_lumLo[b[1]]) >> 8) +
                  ((g_lumHi[c[0]] + g_lumLo[c[1]]) >> 8) + ((g_lumHi[d[0]] + g_lumLo[d[1]]) >> 8);
    const uint8_t g = clamp8((s + 2) >> 2);
    if (hist) hist[g]++;
    out[dx] = lut[g];
  }
}

void sharpenRow(const uint8_t* prev, const uint8_t* cur, const uint8_t* next, int w, int amount,
                uint8_t* out) {
  static const int kK[4] = {0, 64, 128, 200};
  const int k = kK[amount > 3 ? 3 : amount];
  for (int x = 0; x < w; ++x) {
    const int c = cur[x];
    const int l = cur[x > 0 ? x - 1 : x];
    const int r = cur[x + 1 < w ? x + 1 : x];
    const int lap = 4 * c - l - r - prev[x] - next[x];
    out[x] = clamp8(c + ((k * lap) >> 8));
  }
}

// Eine Zeile rastern. Fehlerpuffer e[0..2] (je w + 4, Pixel x liegt bei Index x + 2) werden
// rotiert: e[0] = aktuelle Zeile, e[1] = nächste, e[2] = übernächste.
static inline void rotateErr(int16_t* e[3], int w, int rows) {
  int16_t* t = e[0];
  if (rows == 2) {
    e[0] = e[1];
    e[1] = t;
    memset(e[1], 0, sizeof(int16_t) * (w + 4));
  } else {
    e[0] = e[1];
    e[1] = e[2];
    e[2] = t;
    memset(e[2], 0, sizeof(int16_t) * (w + 4));
  }
}

void ditherRow(const uint8_t* g, int w, int y, Dither mode, int16_t* e[3], uint8_t* out) {
  switch (mode) {
    case Dither::Threshold:
      for (int x = 0; x < w; ++x) out[x] = g[x] < 128 ? 1 : 0;
      return;
    case Dither::Bayer: {
      const uint8_t* m = kBayer8[y & 7];
      for (int x = 0; x < w; ++x) out[x] = g[x] < (m[x & 7] * 4 + 2) ? 1 : 0;
      return;
    }
    case Dither::BlueNoise: {
      const uint8_t* m = kBlueNoise[y & (kBlueN - 1)];
      for (int x = 0; x < w; ++x) out[x] = g[x] < m[x & (kBlueN - 1)] ? 1 : 0;
      return;
    }
    case Dither::Halftone: {
      const uint8_t* m = kHalftone[y % kHalfN];
      for (int x = 0, c = 0; x < w; ++x, c = (c + 1 == kHalfN ? 0 : c + 1)) out[x] = g[x] < m[c] ? 1 : 0;
      return;
    }
    case Dither::FloydSteinberg: {
      int16_t* e0 = e[0];
      int16_t* e1 = e[1];
      const bool ltr = (y & 1) == 0;  // Serpentine
      for (int i = 0; i < w; ++i) {
        const int x = ltr ? i : (w - 1 - i);
        const int v = g[x] + e0[x + 2];
        const bool black = v < 128;
        out[x] = black ? 1 : 0;
        const int err = v - (black ? 0 : 255);
        const int d = ltr ? 1 : -1;
        e0[x + 2 + d] += (int16_t)((err * 7) / 16);
        e1[x + 2 - d] += (int16_t)((err * 3) / 16);
        e1[x + 2] += (int16_t)((err * 5) / 16);
        e1[x + 2 + d] += (int16_t)(err / 16);
      }
      rotateErr(e, w, 2);
      return;
    }
    case Dither::SierraLite: {  //   X 2 / 1 1 0  (/4), Serpentine
      int16_t* e0 = e[0];
      int16_t* e1 = e[1];
      const bool ltr = (y & 1) == 0;
      for (int i = 0; i < w; ++i) {
        const int x = ltr ? i : (w - 1 - i);
        const int v = g[x] + e0[x + 2];
        const bool black = v < 128;
        out[x] = black ? 1 : 0;
        const int err = v - (black ? 0 : 255);
        const int d = ltr ? 1 : -1;
        const int16_t q = (int16_t)(err / 4);
        e0[x + 2 + d] += (int16_t)(err / 2);
        e1[x + 2 - d] += q;
        e1[x + 2] += q;
      }
      rotateErr(e, w, 2);
      return;
    }
    case Dither::Stucki: {  //  X 8 4 / 2 4 8 4 2 / 1 2 4 2 1  (/42), Serpentine
      int16_t* e0 = e[0];
      int16_t* e1 = e[1];
      int16_t* e2 = e[2];
      const bool ltr = (y & 1) == 0;
      for (int i = 0; i < w; ++i) {
        const int x = ltr ? i : (w - 1 - i);
        const int v = g[x] + e0[x + 2];
        const bool black = v < 128;
        out[x] = black ? 1 : 0;
        const int err = v - (black ? 0 : 255);
        const int d = ltr ? 1 : -1;
        const int16_t e1x = (int16_t)(err / 42), e2x = (int16_t)(err * 2 / 42),
                      e4x = (int16_t)(err * 4 / 42), e8x = (int16_t)(err * 8 / 42);
        int16_t* a = e0 + x + 2;
        a[d] += e8x;
        a[2 * d] += e4x;
        int16_t* b = e1 + x + 2;
        b[-2 * d] += e2x;
        b[-d] += e4x;
        b[0] += e8x;
        b[d] += e4x;
        b[2 * d] += e2x;
        int16_t* c = e2 + x + 2;
        c[-2 * d] += e1x;
        c[-d] += e2x;
        c[0] += e4x;
        c[d] += e2x;
        c[2 * d] += e1x;
      }
      rotateErr(e, w, 3);
      return;
    }
    case Dither::Atkinson:
    default: {
      int16_t* e0 = e[0];
      int16_t* e1 = e[1];
      int16_t* e2 = e[2];
      for (int x = 0; x < w; ++x) {
        const int v = g[x] + e0[x + 2];
        const bool black = v < 128;
        out[x] = black ? 1 : 0;
        const int16_t err = (int16_t)((v - (black ? 0 : 255)) / 8);
        e0[x + 3] += err;
        e0[x + 4] += err;
        e1[x + 1] += err;
        e1[x + 2] += err;
        e1[x + 3] += err;
        e2[x + 2] += err;
      }
      rotateErr(e, w, 3);
      return;
    }
  }
}
}  // namespace

// Ganzes Bild rastern (Druck, SD-Karte): dieselbe Zeilenfunktion wie der Sucher
bool dither(uint8_t* g, int w, int h, Dither mode, uint8_t* out) {
  int16_t* buf = (int16_t*)calloc((size_t)3 * (w + 4), sizeof(int16_t));
  if (!buf) return false;
  int16_t* e[3] = {buf, buf + (w + 4), buf + 2 * (w + 4)};
  for (int y = 0; y < h; ++y) ditherRow(g + (size_t)y * w, w, y, mode, e, out + (size_t)y * w);
  free(buf);
  return true;
}

size_t previewScratchSize(int dw) {
  return (size_t)dw * 2 * sizeof(int32_t) + (size_t)3 * (dw + 4) * sizeof(int16_t) +
         (size_t)5 * dw + 16;
}

void previewRows(const PreviewParams& p, int y0, int y1, int warmup, uint8_t* scratch,
                 uint32_t* hist, RowFn emit, void* ctx) {
  if (!g_lumInit) initLum();
  if (y0 < 0) y0 = 0;
  if (y1 > p.dh) y1 = p.dh;
  if (y0 >= y1 || p.dw <= 0) return;
  Scratch sc = layout(scratch, p.dw);
  // Spalten-Tabelle (mit Spiegelung) einmal pro Aufruf
  const int32_t sx = (int32_t)(((int64_t)p.crop.w << 16) / p.dw);
  for (int dx = 0; dx < p.dw; ++dx) {
    const int tx = p.mirror ? (p.dw - 1 - dx) : dx;
    const int32_t fx = ((int32_t)p.crop.x << 16) + tx * sx;
    int x0 = (fx + sx / 4) >> 16, x1 = (fx + (sx * 3) / 4) >> 16;
    x0 = x0 < 0 ? 0 : (x0 >= p.fw ? p.fw - 1 : x0);
    x1 = x1 < 0 ? 0 : (x1 >= p.fw ? p.fw - 1 : x1);
    sc.xo0[dx] = x0 * 2;
    sc.xo1[dx] = x1 * 2;
  }
  memset(sc.err, 0, sizeof(int16_t) * 3 * (p.dw + 4));
  int16_t* e[3] = {sc.err, sc.err + (p.dw + 4), sc.err + 2 * (p.dw + 4)};

  const int start = y0 - warmup < 0 ? 0 : y0 - warmup;
  uint8_t* prev = sc.rows[0];
  uint8_t* cur = sc.rows[1];
  uint8_t* next = sc.rows[2];
  sampleRow(p, sc, start > 0 ? start - 1 : 0, prev, nullptr);
  sampleRow(p, sc, start, cur, start >= y0 ? hist : nullptr);
  for (int y = start; y < y1; ++y) {
    if (y + 1 < p.dh) sampleRow(p, sc, y + 1, next, (y + 1 >= y0 && y + 1 < y1) ? hist : nullptr);
    else memcpy(next, cur, p.dw);
    const uint8_t* g = cur;
    if (p.sharpen) {
      sharpenRow(prev, cur, next, p.dw, p.sharpen, sc.sharp);
      g = sc.sharp;
    }
    ditherRow(g, p.dw, y, p.dither, e, sc.bits);
    if (y >= y0) emit(ctx, y, sc.bits);
    uint8_t* t = prev;
    prev = cur;
    cur = next;
    next = t;
  }
}

bool process(uint8_t* g, int w, int h, const ProcParams& p) {
  uint8_t lut[256];
  buildLut(p.tone, lut);
  applyLut(g, (size_t)w * h, lut);
  if (p.sharpen) {
    uint8_t* tmp = (uint8_t*)malloc((size_t)3 * w);
    if (tmp) {
      sharpen(g, w, h, p.sharpen, tmp);
      free(tmp);
    }
  }
  return dither(g, w, h, p.dither, g);
}

static void put16(uint8_t* p, uint16_t v) {
  p[0] = v & 0xFF;
  p[1] = v >> 8;
}
static void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = (v >> (8 * i)) & 0xFF;
}

uint8_t* makeBmp1(const uint8_t* bits, int w, int h, size_t& len) {
  const size_t stride = ((size_t)(w + 31) / 32) * 4;
  const size_t dataOff = 14 + 40 + 8;
  len = dataOff + stride * h;
  uint8_t* b = (uint8_t*)calloc(len, 1);  // landet auf dem ESP32 bei der Größe im PSRAM
  if (!b) return nullptr;
  b[0] = 'B';
  b[1] = 'M';
  put32(b + 2, (uint32_t)len);
  put32(b + 10, (uint32_t)dataOff);
  put32(b + 14, 40);
  put32(b + 18, (uint32_t)w);
  put32(b + 22, (uint32_t)h);  // positiv = Zeilen von unten nach oben
  put16(b + 26, 1);
  put16(b + 28, 1);
  put32(b + 34, (uint32_t)(stride * h));
  put32(b + 38, 7992);  // 203 dpi in Pixel pro Meter
  put32(b + 42, 7992);
  put32(b + 46, 2);
  put32(b + 50, 2);
  static const uint8_t kPal[8] = {0xFF, 0xFF, 0xFF, 0, 0, 0, 0, 0};  // 0 = weiß, 1 = schwarz
  memcpy(b + 54, kPal, sizeof kPal);
  for (int y = 0; y < h; ++y) {
    uint8_t* row = b + dataOff + (size_t)(h - 1 - y) * stride;
    const uint8_t* src = bits + (size_t)y * w;
    for (int x = 0; x < w; ++x)
      if (src[x]) row[x >> 3] |= (uint8_t)(0x80 >> (x & 7));
  }
  return b;
}

}  // namespace img
