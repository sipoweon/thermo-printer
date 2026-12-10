// PC-Tests für Protokoll und Bildverarbeitung (ohne ESP32).
//   ./test/host/run.sh
//
// Referenzwerte:
//  - Pakete aus rbaron/catprinter (cmds.py), dort als feste Bytefolgen hinterlegt
//  - V5X-Signatur mit Pythons hmac/hashlib nach dem in TiMini-Print
//    dokumentierten Verfahren berechnet
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "../../ThermoCam/src/imaging.h"
#include "../../ThermoCam/src/protocol.h"

static int g_fail = 0, g_ok = 0;

static std::string hex(const uint8_t* d, size_t n) {
  static const char* H = "0123456789ABCDEF";
  std::string s;
  for (size_t i = 0; i < n; ++i) {
    s += H[d[i] >> 4];
    s += H[d[i] & 15];
  }
  return s;
}
static std::string hex(const tp::Bytes& b) { return hex(b.data(), b.size()); }

static void expectEq(const char* name, const std::string& got, const std::string& want) {
  if (got == want) {
    ++g_ok;
  } else {
    ++g_fail;
    printf("FAIL %s\n  got  %s\n  want %s\n", name, got.c_str(), want.c_str());
  }
}
static void expectTrue(const char* name, bool v) {
  if (v) ++g_ok;
  else {
    ++g_fail;
    printf("FAIL %s\n", name);
  }
}

using tp::Family;

int main() {
  // ---------------------------------------------------- Pakete (catprinter) --
  {
    const uint8_t lat[] = {0xAA, 0x55, 0x17, 0x38, 0x44, 0x5F, 0x5F, 0x5F, 0x44, 0x38, 0x2C};
    expectEq("lattice start", hex(tp::makePacket(Family::V5G, 0xA6, lat, sizeof lat)),
             "5178A6000B00AA551738445F5F5F44382CA1FF");
    const uint8_t late[] = {0xAA, 0x55, 0x17, 0, 0, 0, 0, 0, 0, 0, 0x17};
    expectEq("lattice end", hex(tp::makePacket(Family::V5G, 0xA6, late, sizeof late)),
             "5178A6000B00AA55170000000000000017" "11FF");
    const uint8_t q = 0x32;
    expectEq("quality 200dpi", hex(tp::makePacket(Family::V5G, 0xA4, &q, 1)),
             "5178A40001003" "29EFF");
    const uint8_t paper[] = {0x30, 0x00};
    expectEq("set paper", hex(tp::makePacket(Family::V5G, 0xA1, paper, 2)), "5178A10002003000F9FF");
    const uint8_t one = 1;
    expectEq("print text mode", hex(tp::makePacket(Family::V5G, 0xBE, &one, 1)),
             "5178BE0001000107FF");
    const uint8_t zero = 0;
    expectEq("dev state", hex(tp::makePacket(Family::V5G, 0xA3, &zero, 1)), "5178A30001000000FF");
    expectEq("connect query const", hex(tp::v5g::kConnectQuery, 9), "5178A30001000000FF");
    // V5X-Konstanten aus TiMini-Print müssen zur eigenen CRC passen
    const uint8_t p10 = 0x10;
    expectEq("pause marker crc", hex(tp::makePacket(Family::V5G, 0xAE, &p10, 1)).substr(14, 2), "70");
    expectEq("v5x connect init", hex(tp::makePacket(Family::V5X, 0xB1, &zero, 1)),
             hex(tp::v5x::kConnectInit, 9));
    // CRC-Referenzwerte mit dem Python-Paket "crc8" berechnet
    expectEq("v5x density lvl3", hex(tp::v5x::densityPacket(3)), "2221A20001005D94FF");
    const uint8_t en[] = {0x10, 0x27};
    expectEq("energy 10000", hex(tp::makePacket(Family::V5G, 0xAF, en, 2)), "5178AF0002001027A2FF");
    expectEq("v5x start", hex(tp::v5x::startPacket(0x0123, 48)), "2221A9000400" "2301" "30" "00" "0000");
  }

  // ------------------------------------------------------------- Parser ----
  {
    const uint8_t a[] = {0x51, 0x78, 0xA3, 0x00, 0x01, 0x00, 0x08, 0x00, 0xFF};
    tp::Frame f;
    expectTrue("parse len", tp::parseFrame(a, sizeof a, f) == sizeof a);
    expectTrue("parse fields", f.fam == Family::V5G && f.cmd == 0xA3 && f.len == 1 && f.payload[0] == 8);
    const uint8_t s[] = {0x22, 0x21, 0xA9, 0x00, 0x00, 0x00};
    expectTrue("parse short", tp::parseFrame(s, sizeof s, f) == 6 && f.cmd == 0xA9 && f.len == 0);
    const uint8_t two[] = {0x00, 0x22, 0x21, 0xA1, 0x00, 0x02, 0x00, 0x01, 0x02, 0xAA, 0xFF,
                           0x51, 0x78, 0xAE, 0x01, 0x01, 0x00, 0x10, 0x70, 0xFF};
    size_t used = tp::parseFrame(two, sizeof two, f);
    expectTrue("parse first of two", used == 11 && f.cmd == 0xA1 && f.len == 2);
    used += tp::parseFrame(two + used, sizeof two - used, f);
    expectTrue("parse second of two", used == sizeof two && f.cmd == 0xAE);
    const uint8_t pause[] = {0x51, 0x78, 0xAE, 0x01, 0x01, 0x00, 0x10, 0x70, 0xFF};
    const uint8_t resume[] = {0x22, 0x21, 0xAE, 0x00, 0x01, 0x00, 0x10, 0x00};
    const uint8_t aa[] = {0xAA, 0x01};
    expectTrue("flow pause", tp::flowControl(pause, sizeof pause) == 1);
    expectTrue("flow resume v5x", tp::flowControl(resume, sizeof resume) == -1);
    expectTrue("flow AA01", tp::flowControl(aa, 2) == 1);
    expectTrue("flow none", tp::flowControl(a, sizeof a) == 0);
  }

  // ------------------------------------------------------------- Raster ----
  {
    uint8_t row[16] = {1, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0};
    uint8_t out[2];
    tp::packRowLsbFirst(row, 16, out);
    expectEq("pack lsb", hex(out, 2), "8102");

    // V5G-Job: Kopf + Zeilen + Fuß
    static uint8_t pix[384 * 2];
    memset(pix, 0, sizeof pix);
    pix[0] = 1;
    tp::Raster r{384, 2, pix};
    tp::v5g::JobParams jp;
    tp::Bytes job = tp::v5g::buildJob(r, jp);
    const std::string h = hex(job);
    expectTrue("v5g job starts with dev state", h.rfind("5178A30001000000FF5178A4000100", 0) == 0);
    expectTrue("v5g job contains lattice start", h.find("5178A6000B00AA551738445F5F5F44382CA1FF") != std::string::npos);
    expectTrue("v5g job contains energy 10000", h.find("5178AF0002001027") != std::string::npos);
    expectTrue("v5g job contains first row", h.find("5178A2003000" "01" "0000") != std::string::npos);
    expectTrue("v5g job ends with dev state x2",
               h.size() > 36 && h.substr(h.size() - 36) == "5178A30001000000FF5178A30001000000FF");
    // 2 Zeilen à (6 + 48 + 2) Byte
    size_t rows = 0;
    for (size_t i = 0; i + 1 < job.size(); ++i)
      if (job[i] == 0x51 && job[i + 1] == 0x78 && job[i + 2] == 0xA2 && job[i + 4] == 0x30) ++rows;
    expectTrue("v5g job row count", rows == 2);
    // "tiny"-Folge wie TiMini-Print: A4 zuerst, kein A6-Lattice, einmal A3 am Ende, Textmodus
    tp::v5g::JobParams tj;
    tj.plain = true;
    tj.textMode = true;
    tj.blackening = 5;
    tj.energy = 20000;
    const std::string th = hex(tp::v5g::buildJob(r, tj));
    expectTrue("tiny job starts with blackening 5", th.rfind("5178A4000100" "35", 0) == 0);
    expectTrue("tiny job has no lattice", th.find("5178A600") == std::string::npos);
    expectTrue("tiny job energy 20000", th.find("5178AF000200204E") != std::string::npos);
    expectTrue("tiny job text mode", th.find("5178BE000100" "01") != std::string::npos);
    expectTrue("tiny job ends with single dev state",
               th.substr(th.size() - 18) == "5178A30001000000FF" &&
                   th.substr(th.size() - 36, 18) != "5178A30001000000FF");

    tp::Bytes ras = tp::v5x::packRaster(r);
    expectTrue("v5x raster size", ras.size() == 96 && ras[0] == 0x01);
  }

  // ------------------------------------------------------ SHA-256 / HMAC ----
  {
    uint8_t d[32];
    tp::sha256((const uint8_t*)"abc", 3, d);
    expectEq("sha256 abc", hex(d, 32),
             "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD");
    tp::hmacSha256((const uint8_t*)"key", 3,
                   (const uint8_t*)"The quick brown fox jumps over the lazy dog", 43, d);
    expectEq("hmac", hex(d, 32), "F7BC83F430538424B13298E6AA6FB143EF4D59A14946175997479DBC2D1A3CD8");

    uint8_t ch1[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    expectEq("v5x sign 1", hex(tp::v5x::signResponse(ch1, 1733150412345ULL)),
             "2221B3002200D22DEAA0E409AC4790673A60C8810EA52845D67BA8346075938B499A6E8F1714084100FF");
    uint8_t ch2[10] = {0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x11, 0x22, 0x33, 0x44, 0xFF};
    expectEq("v5x sign 2", hex(tp::v5x::signResponse(ch2, 987654321ULL)),
             "2221B3002200F115D80A629956CF477CC0D2B5FDC632DA405DF0FDADB9A5A402FC592DF32B43774700FF");
  }

  // ----------------------------------------------------- Bildverarbeitung ----
  {
    // Graukeil 50% -> ca. 50% schwarze Punkte bei allen Rasterverfahren
    const int W = 128, H = 64;
    static uint8_t g[W * H];
    for (int m = 0; m < (int)img::Dither::COUNT; ++m) {
      memset(g, 128, sizeof g);
      img::dither(g, W, H, (img::Dither)m, g);
      int black = 0;
      for (int i = 0; i < W * H; ++i) black += g[i];
      const float cov = (float)black / (W * H);
      char name[64];
      snprintf(name, sizeof name, "dither %s 50%% (%.2f)", img::ditherName((img::Dither)m), cov);
      if ((img::Dither)m == img::Dither::Threshold) expectTrue(name, black == 0);  // 128 -> weiß
      else expectTrue(name, fabsf(cov - 0.5f) < 0.06f);
    }
    // Alle Verfahren: Weiß bleibt weiß, Schwarz bleibt schwarz, heller = weniger Schwarz
    for (int m = 0; m < (int)img::Dither::COUNT; ++m) {
      const char* dn = img::ditherName((img::Dither)m);
      char name[64];
      memset(g, 255, sizeof g);
      img::dither(g, W, H, (img::Dither)m, g);
      int b = 0;
      for (int i = 0; i < W * H; ++i) b += g[i];
      snprintf(name, sizeof name, "%s: weiß bleibt weiß", dn);
      expectTrue(name, b == 0);
      memset(g, 0, sizeof g);
      img::dither(g, W, H, (img::Dither)m, g);
      b = 0;
      for (int i = 0; i < W * H; ++i) b += g[i];
      snprintf(name, sizeof name, "%s: schwarz bleibt schwarz", dn);
      expectTrue(name, b == W * H);
      if ((img::Dither)m == img::Dither::Threshold) continue;
      int prev = W * H + 1;
      bool mono = true;
      for (int v = 16; v < 256; v += 32) {
        memset(g, v, sizeof g);
        img::dither(g, W, H, (img::Dither)m, g);
        int c = 0;
        for (int i = 0; i < W * H; ++i) c += g[i];
        const float want = 1.0f - v / 255.0f, got = (float)c / (W * H);
        // Atkinson verteilt absichtlich nur 6/8 des Fehlers (kräftiger, Lichter/Tiefen kippen)
        const float tol = (img::Dither)m == img::Dither::Atkinson ? 0.25f : 0.07f;
        if (c > prev || fabsf(got - want) > tol) mono = false;
        prev = c;
      }
      snprintf(name, sizeof name, "%s: Grauwerte stimmen und steigen", dn);
      expectTrue(name, mono);
    }
    memset(g, 255, sizeof g);
    img::dither(g, W, H, img::Dither::Atkinson, g);
    int s = 0;
    for (int i = 0; i < W * H; ++i) s += g[i];
    expectTrue("white stays white", s == 0);

    // LUT: neutral = Identität
    img::ToneParams t;
    t.autoLevel = false;
    t.gamma10 = 10;
    uint8_t lut[256];
    img::buildLut(t, lut);
    expectTrue("lut identity", lut[0] == 0 && lut[128] == 128 && lut[255] == 255);
    t.gamma10 = 15;
    img::buildLut(t, lut);
    expectTrue("gamma lightens", lut[128] > 150);

    // Belichtungskorrektur: +1 Blende hellt auf, -1 dunkelt ab, Weiß/Schwarz bleiben
    t.gamma10 = 10;
    uint8_t up[256], down[256];
    t.exposure = 1;  // Blenden
    img::buildLut(t, up);
    t.exposure = -1;
    img::buildLut(t, down);
    t.exposure = 0;
    img::buildLut(t, lut);
    expectTrue("ev 0 = identity", lut[100] == 100);
    expectTrue("ev +1 brighter", up[100] > 125 && up[100] < 140);  // 100 * 2^(1/2.2) ~ 137
    expectTrue("ev -1 darker", down[100] < 80 && down[100] > 65);  // 100 / 2^(1/2.2) ~ 73
    expectTrue("ev +1 clips highlights", up[220] == 255 && up[0] == 0);
    bool mono = true;
    for (int i = 1; i < 256; ++i) mono &= up[i] >= up[i - 1] && down[i] >= down[i - 1];
    expectTrue("ev monotonic", mono);

    // Abtastung: weißes RGB565-Bild -> 255
    static uint8_t fb[64 * 48 * 2];
    memset(fb, 0xFF, sizeof fb);
    uint8_t dst[32 * 24];
    img::sampleRgb565BE(fb, 64, 48, img::Rect{0, 0, 64, 48}, dst, 32, 24, false, false);
    expectTrue("sample white", dst[0] >= 254 && dst[32 * 24 - 1] >= 254);
    // linke Hälfte schwarz -> gespiegelt rechts schwarz
    for (int y = 0; y < 48; ++y)
      for (int x = 0; x < 32; ++x) fb[(y * 64 + x) * 2] = fb[(y * 64 + x) * 2 + 1] = 0;
    img::sampleRgb565BE(fb, 64, 48, img::Rect{0, 0, 64, 48}, dst, 32, 24, true, false);
    expectTrue("sample mirror", dst[0] >= 254 && dst[31] == 0);

    // Drehung
    const uint8_t src[6] = {1, 2, 3, 4, 5, 6};  // 3x2
    uint8_t rot[6];
    img::rotate90cw(src, 3, 2, rot);  // -> 2x3: [4 1 / 5 2 / 6 3]
    expectEq("rotate", hex(rot, 6), "040105020603");
  }

  {  // Sucher-Pipeline (zeilenweise) == bisheriger Weg (ganzes Bild)
    const int FW = 160, FH = 120, DW = 72, DH = 85;
    static uint8_t fb[FW * FH * 2];
    uint32_t seed = 12345;
    for (int y = 0; y < FH; ++y)
      for (int x = 0; x < FW; ++x) {
        seed = seed * 1103515245u + 12345u;
        const int v = (x * 255 / FW + y * 2 + (int)(seed >> 27)) & 255;  // Verlauf + Rauschen
        const uint16_t c = (uint16_t)(((v >> 3) << 11) | ((((v + x) & 255) >> 2) << 5) | (v >> 3));
        fb[(y * FW + x) * 2] = c >> 8;
        fb[(y * FW + x) * 2 + 1] = c & 255;
      }
    const img::Rect crop{20, 5, 101, 110};
    img::ToneParams t;
    t.contrast = 2;
    t.lo = 20;
    t.hi = 230;
    uint8_t lut[256];
    img::buildLut(t, lut);
    struct Out {
      uint8_t bits[DW * DH];
      static void emit(void* ctx, int y, const uint8_t* row) {
        memcpy(((Out*)ctx)->bits + y * DW, row, DW);
      }
    };
    std::vector<uint8_t> scratch(img::previewScratchSize(DW));
    std::vector<uint8_t> scratch2(img::previewScratchSize(DW));
    for (int mi = 0; mi < (int)img::Dither::COUNT; ++mi)
      for (const img::Dither mode : {(img::Dither)mi})
      for (int sharp = 0; sharp <= 3; sharp += 3)
        for (int mf = 0; mf < 4; ++mf) {
          const bool mirror = mf & 1, flip = mf & 2;
          // bisheriger Weg
          static uint8_t ref[DW * DH];
          img::sampleRgb565BE(fb, FW, FH, crop, ref, DW, DH, mirror, flip);
          uint32_t refHist[256] = {0};
          for (int i = 0; i < DW * DH; ++i) refHist[ref[i]]++;
          img::applyLut(ref, DW * DH, lut);
          if (sharp) {
            uint8_t tmp[3 * DW];
            img::sharpen(ref, DW, DH, sharp, tmp);
          }
          img::dither(ref, DW, DH, mode, ref);
          // neue Pipeline am Stück
          img::PreviewParams pp{fb, FW, FH, crop, DW, DH, mirror, flip, lut, (uint8_t)sharp, mode};
          Out o;
          uint32_t hist[256] = {0};
          img::previewRows(pp, 0, DH, 0, scratch.data(), hist, Out::emit, &o);
          char name[64];
          snprintf(name, sizeof name, "preview == ref (dither %d, sharp %d, mf %d)", (int)mode, sharp, mf);
          expectTrue(name, memcmp(o.bits, ref, sizeof ref) == 0);
          expectTrue("preview hist", memcmp(hist, refHist, sizeof hist) == 0);
          // in zwei Hälften mit Vorlauf: Histogramm exakt, Bild fast gleich
          Out h2;
          uint32_t hA[256] = {0};
          img::previewRows(pp, 0, DH / 2, 0, scratch.data(), hA, Out::emit, &h2);
          img::previewRows(pp, DH / 2, DH, 8, scratch2.data(), hA, Out::emit, &h2);
          expectTrue("split hist", memcmp(hA, refHist, sizeof hA) == 0);
          // Fehlerverteilung ist chaotisch: Muster darf abweichen, die Helligkeit nicht.
          // Vergleich der Schwarzanteile in 8x8-Blöcken.
          int worst = 0, diff = 0;
          for (int i = 0; i < DW * DH; ++i) diff += h2.bits[i] != ref[i];
          for (int by = 0; by + 8 <= DH; by += 8)
            for (int bx = 0; bx + 8 <= DW; bx += 8) {
              int a = 0, b = 0;
              for (int y = by; y < by + 8; ++y)
                for (int x = bx; x < bx + 8; ++x) {
                  a += h2.bits[y * DW + x];
                  b += ref[y * DW + x];
                }
              worst = std::max(worst, std::abs(a - b));
            }
          snprintf(name, sizeof name, "split brightness (dither %d): max %d/64 per block", (int)mode, worst);
          expectTrue(name, worst <= 12);
          if (mode == img::Dither::Bayer || mode == img::Dither::Threshold ||
              mode == img::Dither::BlueNoise || mode == img::Dither::Halftone)
            expectTrue("split exact (ordered)", diff == 0);
        }
  }

  {  // 1-Bit-BMP für die SD-Karte
    // 10 x 2: oben links und unten rechts schwarz
    uint8_t bits[20] = {};
    bits[0] = 1;
    bits[19] = 1;
    size_t len = 0;
    uint8_t* b = img::makeBmp1(bits, 10, 2, len);
    expectTrue("bmp alloc", b != nullptr);
    expectTrue("bmp len", len == 62 + 2 * 4);  // Zeilen auf 4 Byte aufgefüllt
    expectEq("bmp magic", hex(b, 2), "424D");
    expectEq("bmp size+offset", hex(b + 2, 4) + hex(b + 10, 4), "46000000" "3E000000");
    expectEq("bmp w/h/bpp", hex(b + 18, 8) + hex(b + 28, 2), "0A000000" "02000000" "0100");
    expectEq("bmp palette", hex(b + 54, 8), "FFFFFF0000000000");
    // erste Datenzeile = untere Bildzeile: Pixel 9 -> Byte 1, Bit 0x40
    expectEq("bmp bottom row", hex(b + 62, 4), "00400000");
    expectEq("bmp top row", hex(b + 66, 4), "80000000");
    if (const char* out = getenv("BMP_OUT")) {  // zum Gegenprüfen mit einem Bildprogramm
      uint8_t big[384 * 200];
      for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 384; ++x) big[y * 384 + x] = ((x / 16 + y / 16) & 1) || y < 8;
      size_t bl = 0;
      uint8_t* bb = img::makeBmp1(big, 384, 200, bl);
      if (FILE* f = fopen(out, "wb")) {
        fwrite(bb, 1, bl, f);
        fclose(f);
      }
      free(bb);
    }
    free(b);
  }

  printf("%d ok, %d failed\n", g_ok, g_fail);
  return g_fail ? 1 : 0;
}
