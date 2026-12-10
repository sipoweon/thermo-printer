#include "protocol.h"

#include <string.h>

namespace tp {

const char* familyName(Family f) {
  switch (f) {
    case Family::V5G: return "V5G";
    case Family::V5X: return "V5X";
    default: return "?";
  }
}

// ---------------------------------------------------------------- CRC-8 ----
static uint8_t g_crcTable[256];
static bool g_crcInit = false;

static void initCrc() {
  for (int i = 0; i < 256; ++i) {
    uint8_t c = (uint8_t)i;
    for (int b = 0; b < 8; ++b) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    g_crcTable[i] = c;
  }
  g_crcInit = true;
}

uint8_t crc8(const uint8_t* data, size_t len) {
  if (!g_crcInit) initCrc();
  uint8_t crc = 0;
  for (size_t i = 0; i < len; ++i) crc = g_crcTable[(crc ^ data[i]) & 0xFF];
  return crc;
}

static void prefixFor(Family fam, uint8_t& a, uint8_t& b) {
  if (fam == Family::V5X) {
    a = 0x22; b = 0x21;
  } else {
    a = 0x51; b = 0x78;
  }
}

void appendPacket(Bytes& out, Family fam, uint8_t cmd, const uint8_t* payload, size_t len) {
  uint8_t p0, p1;
  prefixFor(fam, p0, p1);
  out.reserve(out.size() + len + 8);
  out.push_back(p0);
  out.push_back(p1);
  out.push_back(cmd);
  out.push_back(0x00);
  out.push_back((uint8_t)(len & 0xFF));
  out.push_back((uint8_t)((len >> 8) & 0xFF));
  if (len) out.insert(out.end(), payload, payload + len);
  out.push_back(crc8(payload, len));
  out.push_back(0xFF);
}

Bytes makePacket(Family fam, uint8_t cmd, const uint8_t* payload, size_t len) {
  Bytes b;
  appendPacket(b, fam, cmd, payload, len);
  return b;
}

size_t parseFrame(const uint8_t* d, size_t n, Frame& out) {
  for (size_t i = 0; i + 1 < n; ++i) {
    Family fam;
    if (d[i] == 0x51 && d[i + 1] == 0x78) fam = Family::V5G;
    else if (d[i] == 0x22 && d[i + 1] == 0x21) fam = Family::V5X;
    else continue;
    const size_t rest = n - i;
    if (rest < 5) return 0;
    out.fam = fam;
    out.cmd = d[i + 2];
    if (rest < 6) {  // z.B. "22 21 AA 00 00"
      out.payload = nullptr;
      out.len = 0;
      out.frameLen = rest;
      return n;
    }
    const size_t plen = (size_t)d[i + 4] | ((size_t)d[i + 5] << 8);
    if (rest >= 6 + plen) {
      out.payload = d + i + 6;
      out.len = plen;
      size_t total = 6 + plen;
      // CRC + FF (oder 00) sind optional – kurze Antworten haben keinen Footer
      if (rest >= total + 2) total += 2;
      out.frameLen = total;
      return i + total;
    }
    // unvollständige Längenangabe: Rest als Nutzdaten melden
    out.payload = d + i + 6;
    out.len = rest - 6;
    out.frameLen = rest;
    return n;
  }
  return 0;
}

// Pausen-/Weiter-Marker, wie sie TiMini-Print bei V5X-Firmwares mitgeschnitten hat
static const uint8_t kPause[][9] = {
    {0x51, 0x78, 0xAE, 0x01, 0x01, 0x00, 0x10, 0x70, 0xFF},
    {0x22, 0x21, 0xA8, 0x00, 0x01, 0x00, 0x20, 0xE0, 0xFF},
    {0x22, 0x21, 0xAE, 0x01, 0x01, 0x00, 0x10, 0x70, 0xFF},
};
static const uint8_t kResume[][9] = {
    {0x51, 0x78, 0xAE, 0x01, 0x01, 0x00, 0x00, 0x00, 0xFF},
    {0x22, 0x21, 0xA8, 0x00, 0x01, 0x00, 0x30, 0x90, 0xFF},
    {0x22, 0x21, 0xAE, 0x01, 0x01, 0x00, 0x00, 0x00, 0xFF},
};
static const uint8_t kPause8[8] = {0x22, 0x21, 0xAE, 0x00, 0x01, 0x00, 0x00, 0x00};
static const uint8_t kResume8[8] = {0x22, 0x21, 0xAE, 0x00, 0x01, 0x00, 0x10, 0x00};

int flowControl(const uint8_t* d, size_t n) {
  if (n == 2 && d[0] == 0xAA) {
    if (d[1] == 0x01) return 1;
    if (d[1] == 0x00) return -1;
  }
  if (n == 9) {
    for (auto& p : kPause)
      if (!memcmp(p, d, 9)) return 1;
    for (auto& p : kResume)
      if (!memcmp(p, d, 9)) return -1;
  }
  if (n == 8) {
    if (!memcmp(kPause8, d, 8)) return 1;
    if (!memcmp(kResume8, d, 8)) return -1;
  }
  // Generisch für V5G: Befehl AE mit Nutzdaten 0x10 (Pause) / 0x00 (weiter)
  Frame f;
  if (parseFrame(d, n, f) && f.fam == Family::V5G && f.cmd == 0xAE && f.len == 1) {
    if (f.payload[0] == 0x10) return 1;
    if (f.payload[0] == 0x00) return -1;
  }
  return 0;
}

// ---------------------------------------------------------------- Raster ----
void packRowLsbFirst(const uint8_t* row, int width, uint8_t* out) {
  const int bytes = (width + 7) / 8;
  for (int k = 0; k < bytes; ++k) {
    uint8_t v = 0;
    for (int bit = 0; bit < 8; ++bit) {
      const int x = k * 8 + bit;
      if (x < width && row[x]) v |= (uint8_t)(1u << bit);
    }
    out[k] = v;
  }
}

float coverage(const Raster& r) {
  const size_t n = (size_t)r.width * r.height;
  if (!n) return 0.f;
  size_t black = 0;
  for (size_t i = 0; i < n; ++i) black += r.pixels[i] ? 1 : 0;
  return (float)black / (float)n;
}

// ------------------------------------------------------------------- V5G ----
namespace v5g {

const uint8_t kConnectQuery[9] = {0x51, 0x78, 0xA3, 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF};
const uint8_t kTemperatureQuery[9] = {0x51, 0x78, 0xD3, 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF};

static const uint8_t kLatticeStart[11] = {0xAA, 0x55, 0x17, 0x38, 0x44, 0x5F,
                                          0x5F, 0x5F, 0x44, 0x38, 0x2C};
static const uint8_t kLatticeEnd[11] = {0xAA, 0x55, 0x17, 0x00, 0x00, 0x00,
                                        0x00, 0x00, 0x00, 0x00, 0x17};

Bytes buildJob(const Raster& r, const JobParams& p) {
  const Family F = Family::V5G;
  const int wb = r.width / 8;
  Bytes out;
  out.reserve((size_t)r.height * (wb + 8) + 128);

  if (p.density > 0) {
    int d = p.density > 200 ? 200 : p.density;
    const uint8_t pl[2] = {0x01, (uint8_t)d};
    appendPacket(out, F, 0xF2, pl, 2);
  }
  const uint8_t zero = 0x00;
  if (!p.plain) appendPacket(out, F, 0xA3, &zero, 1);  // Gerätestatus
  int lvl = p.blackening < 1 ? 1 : (p.blackening > 5 ? 5 : p.blackening);
  const uint8_t black = (uint8_t)(0x30 + lvl);
  appendPacket(out, F, 0xA4, &black, 1);  // "Qualität"/Schwärzung
  if (!p.plain) appendPacket(out, F, 0xA6, kLatticeStart, sizeof(kLatticeStart));
  if (p.energy > 0) {
    const uint8_t e[2] = {(uint8_t)(p.energy & 0xFF), (uint8_t)(p.energy >> 8)};
    appendPacket(out, F, 0xAF, e, 2);
  }
  const uint8_t mode = p.textMode ? 0x01 : 0x00;
  appendPacket(out, F, 0xBE, &mode, 1);  // Bildmodus (1 = Text)
  const uint8_t speed = p.speed ? p.speed : 0x0A;
  appendPacket(out, F, 0xBD, &speed, 1);

  uint8_t line[256];
  for (int y = 0; y < r.height; ++y) {
    packRowLsbFirst(r.pixels + (size_t)y * r.width, r.width, line);
    appendPacket(out, F, 0xA2, line, (size_t)wb);
  }

  const uint8_t feedPost = 0x19;
  appendPacket(out, F, 0xBD, &feedPost, 1);
  const uint8_t paper[2] = {0x30, 0x00};
  for (int i = 0; i < p.paperPackets; ++i) appendPacket(out, F, 0xA1, paper, 2);
  if (!p.plain) {
    appendPacket(out, F, 0xA6, kLatticeEnd, sizeof(kLatticeEnd));
    appendPacket(out, F, 0xA3, &zero, 1);
  }
  appendPacket(out, F, 0xA3, &zero, 1);
  return out;
}

const char* statusError(uint8_t s) {
  switch (s) {
    case 0x01:
    case 0x09: return "Kein Papier";
    case 0x04: return "Ueberhitzt";
    case 0x08: return "Akku schwach";
    default: return nullptr;
  }
}

}  // namespace v5g

// ------------------------------------------------------------------- V5X ----
namespace v5x {

const uint8_t kConnectInit[9] = {0x22, 0x21, 0xB1, 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF};
const uint8_t kGetSerial[8] = {0x22, 0x21, 0xA7, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kStatusPoll[10] = {0x22, 0x21, 0xA3, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kFinalize[9] = {0x22, 0x21, 0xAD, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00};

static const uint8_t kDotDensity[5] = {0x58, 0x5A, 0x5D, 0x5F, 0x62};

uint8_t densityByte(int level) {
  if (level < 1) level = 1;
  if (level > 5) level = 5;
  return kDotDensity[level - 1];
}

Bytes densityPacket(int level) {
  const uint8_t d = densityByte(level);
  return makePacket(Family::V5X, 0xA2, &d, 1);
}

Bytes startPacket(uint16_t height, uint8_t widthBytes, uint8_t mode) {
  // A9 deklariert 4 Byte Nutzdaten, hat aber KEIN CRC/FF am Ende
  return Bytes{0x22, 0x21, 0xA9, 0x00, 0x04, 0x00,
               (uint8_t)(height & 0xFF), (uint8_t)(height >> 8),
               widthBytes, mode, 0x00, 0x00};
}

Bytes packRaster(const Raster& r) {
  const int wb = r.width / 8;
  Bytes out((size_t)wb * r.height);
  for (int y = 0; y < r.height; ++y)
    packRowLsbFirst(r.pixels + (size_t)y * r.width, r.width, out.data() + (size_t)y * wb);
  return out;
}

Bytes signResponse(const uint8_t challenge[10], uint64_t timestampMs) {
  const unsigned tail = (unsigned)(timestampMs % 10000ULL);
  const uint8_t t0 = (uint8_t)(tail / 100), t1 = (uint8_t)(tail % 100);
  const uint8_t mask[10] = {0xA9, t1, 0xD3, 0x03, 0x78, 0xB6, 0x15, t0, 0xEA, 0x82};
  static const char* HEXU = "0123456789ABCDEF";
  static const char* HEXL = "0123456789abcdef";
  char msg[20];
  for (int i = 0; i < 10; ++i) {
    const uint8_t v = challenge[i] ^ mask[i];
    msg[2 * i] = HEXU[v >> 4];
    msg[2 * i + 1] = HEXU[v & 15];
  }
  // key = "93" + t0 + "e8ae5e93d79683dcaf9e" + t1 + "3ede35"
  char key[64];
  size_t k = 0;
  auto put = [&](const char* s) { while (*s) key[k++] = *s++; };
  auto hex2 = [&](uint8_t v) { key[k++] = HEXL[v >> 4]; key[k++] = HEXL[v & 15]; };
  put("93");
  hex2(t0);
  put("e8ae5e93d79683dcaf9e");
  hex2(t1);
  put("3ede35");
  uint8_t dg[32];
  hmacSha256((const uint8_t*)key, k, (const uint8_t*)msg, sizeof(msg), dg);

  Bytes out = {0x22, 0x21, 0xB3, 0x00, 0x22, 0x00};
  out.push_back(dg[0]);
  out.push_back(t1);
  out.insert(out.end(), dg + 1, dg + 29);
  out.push_back(t0);
  out.insert(out.end(), dg + 29, dg + 32);
  out.push_back(0x00);
  out.push_back(0xFF);
  return out;
}

}  // namespace v5x

// ---------------------------------------------------------------- SHA-256 ----
static const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
    0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
    0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
    0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
    0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
    0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
    0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
    0xc67178f2};

static inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

namespace {
struct Sha256 {
  uint32_t h[8];
  uint8_t buf[64];
  size_t bufLen = 0;
  uint64_t total = 0;

  Sha256() {
    static const uint32_t init[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(h, init, sizeof(h));
  }
  void block(const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
      w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 |
             (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t t1 = hh + S1 + ch + K256[i] + w[i];
      uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = S0 + mj;
      hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }
  void update(const uint8_t* d, size_t n) {
    total += n;
    while (n) {
      size_t take = 64 - bufLen;
      if (take > n) take = n;
      memcpy(buf + bufLen, d, take);
      bufLen += take; d += take; n -= take;
      if (bufLen == 64) { block(buf); bufLen = 0; }
    }
  }
  void final(uint8_t out[32]) {
    const uint64_t bits = total * 8;
    const uint8_t pad = 0x80;
    update(&pad, 1);
    const uint8_t zero = 0;
    while (bufLen != 56) update(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    update(len, 8);
    for (int i = 0; i < 8; ++i) {
      out[4 * i] = (uint8_t)(h[i] >> 24); out[4 * i + 1] = (uint8_t)(h[i] >> 16);
      out[4 * i + 2] = (uint8_t)(h[i] >> 8); out[4 * i + 3] = (uint8_t)h[i];
    }
  }
};
}  // namespace

void sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
  Sha256 s;
  s.update(data, len);
  s.final(out);
}

void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen,
                uint8_t out[32]) {
  uint8_t k[64] = {0};
  if (keyLen > 64) sha256(key, keyLen, k);
  else memcpy(k, key, keyLen);
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; ++i) { ipad[i] = k[i] ^ 0x36; opad[i] = k[i] ^ 0x5c; }
  uint8_t inner[32];
  Sha256 a;
  a.update(ipad, 64);
  a.update(msg, msgLen);
  a.final(inner);
  Sha256 b;
  b.update(opad, 64);
  b.update(inner, 32);
  b.final(out);
}

}  // namespace tp
