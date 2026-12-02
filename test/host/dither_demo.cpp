// Wendet die Druck-Pipeline auf ein PGM-Bild an (zum Ausprobieren am PC).
//   g++ -std=c++17 -O2 dither_demo.cpp ../../ThermoCam/src/imaging.cpp -o dither_demo
//   ./dither_demo eingabe.pgm ausgabe_prefix
// Erzeugt <prefix>_<raster>.pgm in Druckbreite (384 px).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#include "../../ThermoCam/src/imaging.h"

static bool readPgm(const char* path, std::vector<uint8_t>& px, int& w, int& h) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  int maxv;
  if (fscanf(f, "P5 %d %d %d", &w, &h, &maxv) != 3) { fclose(f); return false; }
  fgetc(f);
  px.resize((size_t)w * h);
  const bool ok = fread(px.data(), 1, px.size(), f) == px.size();
  fclose(f);
  return ok;
}

static void writePgm(const char* path, const uint8_t* px, int w, int h, bool bits) {
  FILE* f = fopen(path, "wb");
  fprintf(f, "P5 %d %d 255\n", w, h);
  for (int i = 0; i < w * h; ++i) fputc(bits ? (px[i] ? 0 : 255) : px[i], f);
  fclose(f);
}

int main(int argc, char** argv) {
  if (argc < 3) {
    fprintf(stderr, "usage: %s in.pgm out_prefix\n", argv[0]);
    return 1;
  }
  std::vector<uint8_t> src;
  int sw, sh;
  if (!readPgm(argv[1], src, sw, sh)) {
    fprintf(stderr, "kann %s nicht lesen\n", argv[1]);
    return 1;
  }
  // Graustufen -> "RGB565 BE" (für denselben Abtastpfad wie auf dem Gerät)
  std::vector<uint8_t> fb((size_t)sw * sh * 2);
  for (int i = 0; i < sw * sh; ++i) {
    const int g = src[i];
    const uint16_t c = (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
    fb[2 * i] = c >> 8;
    fb[2 * i + 1] = c & 0xFF;
  }
  const int W = 384, H = W * sh / sw;
  std::vector<uint8_t> g((size_t)W * H);
  for (int m = 0; m < (int)img::Dither::COUNT; ++m) {
    img::sampleRgb565BE(fb.data(), sw, sh, img::Rect{0, 0, sw, sh}, g.data(), W, H, false, false);
    img::ProcParams p;
    img::findLevels(g.data(), g.size(), p.tone.lo, p.tone.hi);
    p.dither = (img::Dither)m;
    p.tone.contrast = 1;
    img::process(g.data(), W, H, p);
    char out[256];
    snprintf(out, sizeof out, "%s_%d_%s.pgm", argv[2], m, img::ditherName(p.dither));
    writePgm(out, g.data(), W, H, true);
    printf("%s\n", out);
  }
  return 0;
}
