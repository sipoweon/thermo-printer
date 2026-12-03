#include "storage.h"

#include <Arduino.h>
#include <FS.h>
#include <SD.h>
#include <SPI.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <img_converters.h>

#include <algorithm>
#include <atomic>
#include <vector>

#include "board.h"
#include "config.h"

namespace storage {

static constexpr const char* kDir = "/ThermoCam";
static constexpr int kJpegQuality = 90;
static constexpr size_t kChunk = 16 * 1024;     // so viel wird am Stück geschrieben
static constexpr uint32_t kRetryMs = 60 * 1000;  // ohne Karte: höchstens so oft neu suchen

struct SaveJob {
  uint8_t* rgb;
  int w, h;
  uint8_t* gray;
  int gw, gh;
  img::ProcParams print;
  uint8_t turns;
};

static SPIClass g_spi(FSPI);
static QueueHandle_t g_jobs = nullptr;
static std::atomic<State> g_state{State::Unknown};
static std::atomic<bool> g_recheck{true};
static std::atomic<uint32_t> g_lastTry{0};
static constexpr uint32_t kSlowHz = 4000000;
static uint32_t g_freq = 20000000;  // nach einem Schreibfehler dauerhaft langsam
static int g_lastNumber = 0;
static int g_count = 0;  // Bilder im Ordner (jpg)
static uint64_t g_freeBytes = 0;
static char g_stateText[48] = "SD-Karte wird gesucht";
static char g_msg[48] = "";
static std::atomic<uint32_t> g_msgAt{0};
static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

// Alle Kartenzugriffe laufen unter der Display-Sperre (gemeinsame CS-Leitung)
struct Locked {
  Locked() { board::lockDisplay(); }
  ~Locked() { board::unlockDisplay(); }
};

static void setMessage(const char* fmt, ...) {
  char buf[48];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&g_mux);
  memcpy(g_msg, buf, sizeof g_msg);
  portEXIT_CRITICAL(&g_mux);
  g_msgAt = millis();
  Serial.printf("[sd] %s\n", buf);
}

static void setStateText(const char* fmt, ...) {
  char buf[48];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&g_mux);
  memcpy(g_stateText, buf, sizeof g_stateText);
  portEXIT_CRITICAL(&g_mux);
}

static void updateFree() {
  {
    Locked l;
    g_freeBytes = SD.totalBytes() - SD.usedBytes();
  }
  const float gb = g_freeBytes / 1e9f;
  setStateText("%d Bilder · %.1f GB frei", g_count, gb);
}

// ------------------------------------------------------------ Einbinden ----
static bool mount() {
  g_lastTry = millis();
  {
    Locked l;
    SD.end();
    g_spi.end();
    g_spi.begin(cfg::SD_PIN_SCK, cfg::SD_PIN_MISO, cfg::SD_PIN_MOSI, -1);
    bool ok = SD.begin(cfg::SD_PIN_CS, g_spi, g_freq, "/sd", 4, false);
    if (!ok && g_freq > kSlowHz) {  // langsame Karte / lange Leitungen
      g_freq = kSlowHz;
      ok = SD.begin(cfg::SD_PIN_CS, g_spi, g_freq, "/sd", 4, false);
    }
    if (!ok || SD.cardType() == CARD_NONE) {
      SD.end();
      g_state = State::NoCard;
      setStateText("keine Karte");
      Serial.println("[sd] keine Karte gefunden");
      return false;
    }
    if (!SD.exists(kDir)) SD.mkdir(kDir);
  }
  // Höchste vorhandene Bildnummer suchen (Eintrag für Eintrag, Display bleibt flüssig)
  g_lastNumber = 0;
  g_count = 0;
  File dir;
  {
    Locked l;
    dir = SD.open(kDir);
  }
  if (dir) {
    for (;;) {
      String name;
      {
        Locked l;
        File f = dir.openNextFile();
        if (!f) break;
        name = f.name();
        f.close();
      }
      int n = 0;
      if (sscanf(name.c_str(), "IMG_%d", &n) == 1) {
        g_lastNumber = std::max(g_lastNumber, n);
        if (name.endsWith(".jpg")) ++g_count;
      }
    }
    Locked l;
    dir.close();
  }
  g_state = State::Ready;
  updateFree();
  Serial.printf("[sd] Karte bereit (%u MHz), %d Bilder, letzte Nr. %d, %.1f GB frei\n",
                (unsigned)(g_freq / 1000000), g_count, g_lastNumber, g_freeBytes / 1e9f);
  return true;
}

// ----------------------------------------------------------- Schreiben ----
static bool writeFile(const char* path, const uint8_t* data, size_t len) {
  File f;
  {
    Locked l;
    f = SD.open(path, FILE_WRITE);
  }
  if (!f) return false;
  bool ok = true;
  for (size_t off = 0; off < len && ok; off += kChunk) {
    const size_t n = std::min(kChunk, len - off);
    Locked l;
    ok = f.write(data + off, n) == n;
  }
  Locked l;
  f.close();
  return ok;
}

// JPEG-Ausgabe in einen wachsenden PSRAM-Puffer (fmt2jpg hat feste 128 KB und schneidet ab)
struct JpgBuf {
  uint8_t* data = nullptr;
  size_t len = 0, cap = 0;
  bool fail = false;
};

static size_t jpgOut(void* arg, size_t index, const void* data, size_t len) {
  auto* b = (JpgBuf*)arg;
  if (!len) return 0;  // Ende
  if (b->fail) return 0;
  if (index + len > b->cap) {
    size_t cap = b->cap ? b->cap : 128 * 1024;
    while (cap < index + len) cap *= 2;
    auto* n = (uint8_t*)heap_caps_realloc(b->data, cap, MALLOC_CAP_SPIRAM);
    if (!n) {
      b->fail = true;
      return 0;
    }
    b->data = n;
    b->cap = cap;
  }
  memcpy(b->data + index, data, len);
  b->len = std::max(b->len, index + len);
  return len;
}

// Bild um Vierteldrehungen gegen den Uhrzeigersinn drehen (neuer PSRAM-Puffer).
// Bei Speichermangel bleibt es ungedreht.
template <typename T>
static void rotate(T*& buf, int& w, int& h, uint8_t turns) {
  turns &= 3;
  if (!turns || !buf) return;
  T* out = (T*)heap_caps_malloc((size_t)w * h * sizeof(T), MALLOC_CAP_SPIRAM);
  if (!out) return;
  const int W = w, H = h;
  if (turns == 2) {
    for (size_t i = 0, n = (size_t)W * H; i < n; ++i) out[n - 1 - i] = buf[i];
  } else {
    // neue Breite = H, neue Höhe = W
    for (int y = 0; y < H; ++y) {
      const T* src = buf + (size_t)y * W;
      for (int x = 0; x < W; ++x) {
        const int nx = turns == 1 ? y : H - 1 - y;
        const int ny = turns == 1 ? W - 1 - x : x;
        out[(size_t)ny * H + nx] = src[x];
      }
    }
    w = H;
    h = W;
  }
  free(buf);
  buf = out;
}

static void save(SaveJob& j) {
  const int nr = g_lastNumber + 1;
  char path[48];
  bool ok = true;

  // Farbfoto als JPEG (Kodieren ohne Sperre, Schreiben in Häppchen)
  JpgBuf jpg;
  if (j.rgb) {
    uint16_t* px = (uint16_t*)j.rgb;
    rotate(px, j.w, j.h, j.turns);
    j.rgb = (uint8_t*)px;
    const bool enc = fmt2jpg_cb(j.rgb, (size_t)j.w * j.h * 2, j.w, j.h, PIXFORMAT_RGB565,
                                kJpegQuality, jpgOut, &jpg);
    free(j.rgb);
    j.rgb = nullptr;
    if (enc && !jpg.fail && jpg.len) {
      snprintf(path, sizeof path, "%s/IMG_%04d.jpg", kDir, nr);
      ok = writeFile(path, jpg.data, jpg.len);
    } else {
      ok = false;
    }
    free(jpg.data);
  }

  // Druckbild: gleiche Rasterung wie beim Drucker
  if (ok && j.gray) {
    img::process(j.gray, j.gw, j.gh, j.print);
    rotate(j.gray, j.gw, j.gh, j.turns);
    size_t bmpLen = 0;
    uint8_t* bmp = img::makeBmp1(j.gray, j.gw, j.gh, bmpLen);
    if (bmp) {
      snprintf(path, sizeof path, "%s/IMG_%04d_druck.bmp", kDir, nr);
      ok = writeFile(path, bmp, bmpLen);
      free(bmp);
    }
  }
  free(j.gray);
  j.gray = nullptr;

  if (ok) {
    g_lastNumber = nr;
    ++g_count;
    updateFree();
    Serial.printf("[sd] IMG_%04d gespeichert (%u KB JPEG)\n", nr, (unsigned)(jpg.len / 1024));
    if (g_freeBytes < 20ull * 1024 * 1024) setMessage("SD-Karte fast voll");
  } else {
    g_freq = kSlowHz;  // beim nächsten Einbinden langsamer versuchen
    g_state = State::Error;
    setStateText("Fehler beim Schreiben");
    setMessage("SD: Speichern fehlgeschlagen");
  }
}

static void task(void*) {
  for (;;) {
    if (g_recheck.exchange(false)) mount();
    SaveJob j;
    if (xQueueReceive(g_jobs, &j, pdMS_TO_TICKS(200)) == pdTRUE) {
      if (g_state != State::Ready) mount();  // Fehler/neu eingesteckt: nochmal versuchen
      if (g_state == State::Ready) {
        save(j);
      } else {
        free(j.rgb);
        free(j.gray);
      }
    }
  }
}

// ---------------------------------------------------------- Öffentlich ----
void begin() {
  g_jobs = xQueueCreate(3, sizeof(SaveJob));
  xTaskCreatePinnedToCore(task, "sd", 8192, nullptr, 1, nullptr, 0);
}

State state() { return g_state; }

const char* stateText() {
  static char buf[48];
  portENTER_CRITICAL(&g_mux);
  memcpy(buf, g_stateText, sizeof buf);
  portEXIT_CRITICAL(&g_mux);
  return buf;
}

void recheck() {
  setStateText("SD-Karte wird gesucht");
  g_recheck = true;
}

bool accepting() {
  if (!g_jobs) return false;
  // Ohne Karte nicht bei jedem Foto suchen (das bremst kurz das Display)
  return !(g_state == State::NoCard && millis() - g_lastTry < kRetryMs);
}

bool queuePhoto(uint8_t* rgb565, int w, int h, uint8_t* gray, int gw, int gh,
                const img::ProcParams& print, uint8_t turns) {
  if (!accepting()) return false;
  SaveJob j{rgb565, w, h, gray, gw, gh, print, turns};
  return xQueueSend(g_jobs, &j, 0) == pdTRUE;
}

// ------------------------------------------------------- Handy-Galerie ----
// Ordnerinhalt zwischenspeichern: neu lesen nur, wenn sich Anzahl oder letzte Nummer ändert
static std::vector<uint16_t> g_list;
static int g_listCount = -1, g_listLast = -1;

int listPhotos(uint16_t* out, int max) {
  if (g_state != State::Ready) return 0;
  if (g_listCount != g_count || g_listLast != g_lastNumber) {
    g_listCount = g_count;
    g_listLast = g_lastNumber;
    std::vector<uint16_t> jpg, bmp;
    File dir;
    {
      Locked l;
      dir = SD.open(kDir);
    }
    if (dir) {
      for (;;) {
        String name;
        {
          Locked l;
          File f = dir.openNextFile();
          if (!f) break;
          name = f.name();
          f.close();
        }
        int n = 0;
        if (sscanf(name.c_str(), "IMG_%d", &n) != 1 || n <= 0 || n > 0x7FFF) continue;
        if (name.endsWith("_druck.bmp")) bmp.push_back((uint16_t)n);
        else if (name.endsWith(".jpg")) jpg.push_back((uint16_t)n);
      }
      Locked l;
      dir.close();
    }
    std::sort(jpg.begin(), jpg.end(), [](uint16_t a, uint16_t b) { return a > b; });
    std::sort(bmp.begin(), bmp.end());
    for (uint16_t& n : jpg)
      if (std::binary_search(bmp.begin(), bmp.end(), n)) n |= 0x8000;
    g_list.swap(jpg);
  }
  const int n = std::min(max, (int)g_list.size());
  std::copy(g_list.begin(), g_list.begin() + n, out);
  return n;
}

void* openPhoto(int nr, bool print, size_t& size) {
  if (g_state != State::Ready || nr <= 0) return nullptr;
  char path[48];
  snprintf(path, sizeof path, print ? "%s/IMG_%04d_druck.bmp" : "%s/IMG_%04d.jpg", kDir, nr);
  Locked l;
  File f = SD.open(path, FILE_READ);
  if (!f || f.isDirectory()) return nullptr;
  size = f.size();
  return new File(f);
}

size_t readPhoto(void* h, uint8_t* buf, size_t len) {
  if (!h) return 0;
  Locked l;
  return ((File*)h)->read(buf, len);
}

void closePhoto(void* h) {
  if (!h) return;
  Locked l;
  ((File*)h)->close();
  delete (File*)h;
}

const char* message(uint32_t& at) {
  static char buf[48];
  at = g_msgAt;
  portENTER_CRITICAL(&g_mux);
  memcpy(buf, g_msg, sizeof buf);
  portEXIT_CRITICAL(&g_mux);
  return buf;
}

}  // namespace storage
