#include "sound.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cmath>

#include "config.h"

namespace sound {

static constexpr uint32_t kRate = 16000;  // wie Elecrows Lautsprecher-Beispiel
static I2SClass g_i2s;
static int16_t* g_clip = nullptr;  // Stereo, L = R
static size_t g_frames = 0;
static int g_selected = -1;
static TaskHandle_t g_task = nullptr;
static std::atomic<bool> g_busy{false};

const char* name(int i) {
  static const char* const k[kCount] = {"Off", "Click", "SLR", "Rangefinder", "Instant", "Wind-on"};
  return i >= 0 && i < kCount ? k[i] : "?";
}

// ------------------------------------------------------------ Synthese ----
// Alle Geräusche aus Rauschen und kurzen Tönen mit abklingenden Hüllkurven. Bausteine:
//   tick:  heller, sehr kurzer Klick (Verschlusslamellen, Sperrklinke)
//   thump: dumpfer Schlag (Spiegel, Verschlussvorhang)
struct Synth {
  uint32_t seed = 0x1234567u;
  float lp = 0, lp2 = 0, prev = 0;
  float white() {
    seed = seed * 1664525u + 1013904223u;
    return (float)(int32_t)seed / 2147483648.0f;
  }
};

static inline float env(float t, float tau) { return t < 0 ? 0 : expf(-t / tau); }
static inline float ping(float t, float f, float tau) {
  return t < 0 ? 0 : sinf(2 * (float)M_PI * f * t) * expf(-t / tau);
}

// Ein Abtastwert des Geräuschs `id` zur Zeit t (Sekunden). hp/lp: Rauschen hell/dumpf.
static float sample(int id, float t, float hp, float lp, float lp2) {
  float s = 0;
  switch (id) {
    case 1:  // Click: Verschluss auf ("tsch"), nach 70 ms zu ("k")
      s += (hp * 2.2f + 0.5f * sinf(2 * (float)M_PI * 1700 * t)) * env(t, 0.006f);
      s += (lp * 1.3f + 0.6f * sinf(2 * (float)M_PI * 600 * (t - 0.070f))) * env(t - 0.070f, 0.012f);
      return s * 0.5f;
    case 2: {  // SLR: Spiegel hoch (Schlag), Verschluss, Spiegel zurück
      s += (lp2 * 3.0f + 0.9f * ping(t, 170, 0.016f)) * env(t, 0.018f);
      s += hp * 1.6f * env(t - 0.012f, 0.004f);
      s += (hp * 1.8f + 0.5f * ping(t - 0.075f, 2400, 0.004f)) * env(t - 0.075f, 0.005f);
      s += (lp2 * 2.6f + 0.8f * ping(t - 0.095f, 140, 0.020f)) * env(t - 0.095f, 0.022f);
      return s * 0.45f;
    }
    case 3:  // Rangefinder / Zentralverschluss: leises, feines Klicken
      s += (hp * 1.4f + 0.6f * ping(t, 3200, 0.004f)) * env(t, 0.003f);
      s += (hp * 0.6f + 0.3f * ping(t - 0.028f, 2600, 0.004f)) * env(t - 0.028f, 0.003f);
      return s * 0.6f;
    case 4: {  // Instant: Klick, dann surrt der Motor das Bild heraus
      s += (hp * 1.8f + 0.5f * ping(t, 2200, 0.005f)) * env(t, 0.005f);
      const float m = t - 0.09f, mlen = 0.62f;
      if (m >= 0 && m < mlen) {
        const float a = std::min(1.0f, m / 0.03f) * std::min(1.0f, (mlen - m) / 0.08f);
        const float f = 92 + 10 * sinf(2 * (float)M_PI * 3 * m);  // Motor zieht etwas
        const float ph = fmodf(f * m, 1.0f);
        const float saw = 2 * ph - 1;
        const float whine = sinf(2 * (float)M_PI * 1150 * m) * 0.25f;
        s += a * (0.55f * saw + whine + 0.35f * lp);
      }
      s += (lp2 * 2.2f + 0.6f * ping(t - 0.72f, 220, 0.015f)) * env(t - 0.72f, 0.02f);
      return s * 0.45f;
    }
    case 5: {  // Wind-on: Klick, dann Filmtransport mit Sperrklinke
      s += (hp * 2.0f + 0.5f * ping(t, 1900, 0.006f)) * env(t, 0.006f);
      const float w0 = 0.16f;
      for (int k = 0; k < 7; ++k) {
        const float tk = t - (w0 + k * 0.045f);
        s += (hp * 1.5f + 0.5f * ping(tk, 4100, 0.002f)) * env(tk, 0.0018f);
      }
      const float w = t - w0;
      if (w >= 0 && w < 0.32f) s += lp * 0.35f * std::min(1.0f, (0.32f - w) / 0.05f);  // Reibung
      s += (lp2 * 2.0f + 0.6f * ping(t - 0.49f, 900, 0.008f)) * env(t - 0.49f, 0.01f);
      return s * 0.55f;
    }
    default: return 0;
  }
}

static float lengthOf(int id) {
  switch (id) {
    case 1: return 0.14f;
    case 2: return 0.20f;
    case 3: return 0.06f;
    case 4: return 0.80f;
    case 5: return 0.56f;
    default: return 0;
  }
}

static void synth(int id) {
  free(g_clip);
  g_clip = nullptr;
  g_frames = 0;
  const float len = lengthOf(id);
  if (len <= 0) return;
  const size_t n = (size_t)(len * kRate);
  g_clip = (int16_t*)heap_caps_malloc(n * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!g_clip) g_clip = (int16_t*)malloc(n * 2 * sizeof(int16_t));
  if (!g_clip) return;
  Synth z;
  for (size_t i = 0; i < n; ++i) {
    const float t = (float)i / kRate;
    const float w = z.white();
    z.lp += 0.35f * (w - z.lp);    // etwas weicher
    z.lp2 += 0.08f * (w - z.lp2);  // dumpf
    const float hp = z.lp - z.prev;  // ohne Brummen
    z.prev = z.lp;
    float s = sample(id, t, hp, z.lp, z.lp2 * 2.5f);
    // sanft ausblenden, kein Knacken am Ende
    const float tail = (len - t) / 0.01f;
    if (tail < 1) s *= tail;
    if (s > 1) s = 1;
    if (s < -1) s = -1;
    const int16_t v = (int16_t)(s * 30000);
    g_clip[2 * i] = v;
    g_clip[2 * i + 1] = v;
  }
  g_frames = n;
}

// -------------------------------------------------------- Wiedergabe ----
static void playSilence(int ms) {
  static int16_t zero[2 * 160] = {0};  // 10 ms
  for (int i = 0; i < ms / 10; ++i) g_i2s.write((const uint8_t*)zero, sizeof zero);
}

static void task(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (g_clip && g_frames) {
      playSilence(30);  // Verstärker einschwingen lassen (kein Knacken)
      g_i2s.write((const uint8_t*)g_clip, g_frames * 2 * sizeof(int16_t));
      playSilence(60);  // DMA leer spielen, bevor stumm geschaltet wird
    }
    g_busy = false;
  }
}

void begin(int sound) {
  select(sound);
  g_i2s.setPins(cfg::PIN_I2S_BCLK, cfg::PIN_I2S_WS, cfg::PIN_I2S_DOUT);
  if (!g_i2s.begin(I2S_MODE_STD, kRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("[sound] I2S-Start fehlgeschlagen");
    return;
  }
  xTaskCreatePinnedToCore(task, "sound", 3072, nullptr, 1, &g_task, 0);
}

void select(int sound) {
  if (sound == g_selected || g_busy) return;
  g_selected = sound;
  synth(sound);
}

int selected() { return g_selected; }

void shutter() {
  if (!g_task || g_busy || !g_frames) return;
  g_busy = true;
  xTaskNotifyGive(g_task);
}

bool busy() { return g_busy; }

}  // namespace sound
