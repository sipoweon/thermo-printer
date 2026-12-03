#include "sound.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cmath>

#include "config.h"

namespace sound {

static constexpr uint32_t kRate = 16000;  // wie Elecrows Lautsprecher-Beispiel
static I2SClass g_i2s;
static int16_t* g_clip = nullptr;  // Stereo, L = R
static size_t g_frames = 0;
static TaskHandle_t g_task = nullptr;
static std::atomic<bool> g_busy{false};

// Mechanischer Verschluss: kurzes helles "tsch" (Verschluss öffnet), nach 70 ms ein
// dumpferes "k" (Verschluss schließt). Rauschen mit schnell abklingender Hüllkurve,
// dazu ein kurzer Klang bei ~1.7 kHz bzw. ~600 Hz.
static void synth() {
  const float len = 0.14f;
  g_frames = (size_t)(len * kRate);
  g_clip = (int16_t*)malloc(g_frames * 2 * sizeof(int16_t));
  if (!g_clip) {
    g_frames = 0;
    return;
  }
  uint32_t seed = 0x1234567u;
  float lp = 0, prev = 0;
  for (size_t i = 0; i < g_frames; ++i) {
    const float t = (float)i / kRate;
    seed = seed * 1664525u + 1013904223u;
    const float noise = (float)(int32_t)seed / 2147483648.0f;
    lp += 0.35f * (noise - lp);    // etwas weicher
    const float hp = lp - prev;    // ohne Brummen
    prev = lp;
    float s = 0;
    // öffnen
    s += (hp * 2.2f + 0.5f * sinf(2 * (float)M_PI * 1700 * t)) * expf(-t / 0.006f);
    // schließen
    const float t2 = t - 0.070f;
    if (t2 >= 0)
      s += (lp * 1.3f + 0.6f * sinf(2 * (float)M_PI * 600 * t2)) * expf(-t2 / 0.012f);
    s *= 0.5f;
    if (s > 1) s = 1;
    if (s < -1) s = -1;
    const int16_t v = (int16_t)(s * 30000);
    g_clip[2 * i] = v;
    g_clip[2 * i + 1] = v;
  }
}

static void playSilence(int ms) {
  static int16_t zero[2 * 160] = {0};  // 10 ms
  for (int i = 0; i < ms / 10; ++i) g_i2s.write((const uint8_t*)zero, sizeof zero);
}

static void task(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    playSilence(30);  // Verstärker einschwingen lassen (kein Knacken)
    g_i2s.write((const uint8_t*)g_clip, g_frames * 2 * sizeof(int16_t));
    playSilence(60);  // DMA leer spielen, bevor stumm geschaltet wird
    g_busy = false;
  }
}

void begin() {
  synth();
  if (!g_frames) return;
  g_i2s.setPins(cfg::PIN_I2S_BCLK, cfg::PIN_I2S_WS, cfg::PIN_I2S_DOUT);
  if (!g_i2s.begin(I2S_MODE_STD, kRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("[sound] I2S-Start fehlgeschlagen");
    free(g_clip);
    g_clip = nullptr;
    g_frames = 0;
    return;
  }
  xTaskCreatePinnedToCore(task, "sound", 3072, nullptr, 1, &g_task, 0);
}

void shutter() {
  if (!g_task || g_busy) return;
  g_busy = true;
  xTaskNotifyGive(g_task);
}

bool busy() { return g_busy; }

}  // namespace sound
