#include "camera.h"

#include <Arduino.h>

#include "config.h"

#if defined(ESP_PLATFORM)
#include <esp_attr.h>
#include <esp_rom_sys.h>
#include <esp_rom_uart.h>
#endif

namespace cam {

// --- Meldungen über unvollständige Bilder zählen statt ausgeben --------------------------
// Der Kamera-Treiber schreibt "cam_hal: FB-SIZE: ..." per ROM-printf direkt auf den UART
// (aktives Warten, ~2.5 ms pro Zeile bei 115200 Baud) – und zwar aus dem Kamera-Task, der in
// dieser Zeit die nächsten DMA-Stücke (12 Zeilen ≈ 2.5 ms) kopieren müsste. Folge: Das
// nächste Bild ist wieder unvollständig, die nächste Meldung folgt, die Vorschau hängt.
// Dieser Filter auf der ROM-Ausgabe verwirft Zeilen, die mit "cam_hal: FB-" beginnen, und
// zählt sie; alles andere geht unverändert an den UART.
static volatile uint32_t g_badFrames = 0;
#if defined(ESP_PLATFORM)
static DRAM_ATTR const char kDrop[] = "cam_hal: FB-";
static constexpr int kDropLen = sizeof(kDrop) - 1;
static DRAM_ATTR int g_held = 0;  // so viele Zeichen von kDrop zurückgehalten
static DRAM_ATTR bool g_lineStart = true, g_dropping = false;

static void IRAM_ATTR out(char c) { esp_rom_output_tx_one_char((uint8_t)c); }

static void IRAM_ATTR filterPutc(char c) {
  if (g_dropping) {
    if (c == '\n') {
      g_dropping = false;
      g_lineStart = true;
    }
    return;
  }
  if (g_held > 0) {
    if (c == kDrop[g_held]) {
      if (++g_held == kDropLen) {
        g_held = 0;
        g_dropping = true;
        g_badFrames = g_badFrames + 1;
      }
      return;
    }
    for (int i = 0; i < g_held; ++i) out(kDrop[i]);  // doch keine Kamera-Meldung
    g_held = 0;
  } else if (g_lineStart && c == kDrop[0]) {
    g_held = 1;
    g_lineStart = false;
    return;
  }
  out(c);
  g_lineStart = c == '\n';
}
#endif

uint32_t takeBadFrames() {
  const uint32_t n = g_badFrames;
  g_badFrames = g_badFrames - n;
  return n;
}

bool begin(uint8_t mhz) {
#if defined(ESP_PLATFORM)
  esp_rom_install_channel_putc(1, filterPutc);  // nach Serial.begin() (das setzt den UART-putc)
#endif
  camera_config_t c = {};
  c.pin_pwdn = -1;
  c.pin_reset = -1;
  c.pin_xclk = cfg::CAM_PIN_XCLK;
  c.pin_sccb_sda = cfg::CAM_PIN_SDA;
  c.pin_sccb_scl = cfg::CAM_PIN_SCL;
  c.pin_d7 = cfg::CAM_PIN_D7;
  c.pin_d6 = cfg::CAM_PIN_D6;
  c.pin_d5 = cfg::CAM_PIN_D5;
  c.pin_d4 = cfg::CAM_PIN_D4;
  c.pin_d3 = cfg::CAM_PIN_D3;
  c.pin_d2 = cfg::CAM_PIN_D2;
  c.pin_d1 = cfg::CAM_PIN_D1;
  c.pin_d0 = cfg::CAM_PIN_D0;
  c.pin_vsync = cfg::CAM_PIN_VSYNC;
  c.pin_href = cfg::CAM_PIN_HREF;
  c.pin_pclk = cfg::CAM_PIN_PCLK;
  c.xclk_freq_hz = (int)kCamMhz[settings::camMhzIndex(mhz)] * 1000000;
  c.ledc_timer = LEDC_TIMER_0;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.pixel_format = PIXFORMAT_RGB565;
  c.frame_size = FRAMESIZE_VGA;
  c.jpeg_quality = 12;
  c.fb_count = 2;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("[cam] init fehlgeschlagen: 0x%x\n", err);
    return false;
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s) {
    Serial.printf("[cam] Sensor PID 0x%x, Takt %d MHz\n", s->id.PID, c.xclk_freq_hz / 1000000);
    // Automatik an – Tonwert/Kontrast machen wir selbst für den Thermodruck
    if (s->set_whitebal) s->set_whitebal(s, 1);
    if (s->set_exposure_ctrl) s->set_exposure_ctrl(s, 1);
    if (s->set_gain_ctrl) s->set_gain_ctrl(s, 1);
    if (s->set_aec2) s->set_aec2(s, 1);
  }
  setZoom(settings::get().zoom);
  return true;
}

// Zoom über das Sensorfenster des GC2145 (1600x1200). Der Treiber liest für VGA die Mitte
// 1280x960 und halbiert sie (Register 0x99 = 0x22). Für 2x lesen wir stattdessen die Mitte
// 640x480 ohne Verkleinerung: echte Sensorpixel, nichts wird hochgerechnet. Die Werte
// entsprechen set_framesize() im Treiber (gc2145.c, SUBSAMPLE_MODE).
bool setZoom(bool on) {
  sensor_t* s = esp_camera_sensor_get();
  if (!s || !s->set_reg || s->id.PID != GC2145_PID) return false;
  const uint16_t winW = on ? 640 : 1280, winH = on ? 480 : 960;
  const uint16_t row = (1200 - winH) / 2, col = (1600 - winW) / 2;
  const uint8_t regs[][2] = {
      {0xfe, 0x00},  // Registerseite 0
      {0x09, (uint8_t)(row >> 8)},  {0x0a, (uint8_t)row},
      {0x0b, (uint8_t)(col >> 8)},  {0x0c, (uint8_t)col},
      {0x0d, (uint8_t)((winH + 8) >> 8)},  {0x0e, (uint8_t)(winH + 8)},
      {0x0f, (uint8_t)((winW + 16) >> 8)}, {0x10, (uint8_t)(winW + 16)},
      {0x99, on ? (uint8_t)0x11 : (uint8_t)0x22},  // Verkleinerung 1/1 bzw. 1/2
  };
  bool ok = true;
  for (const auto& r : regs) ok &= s->set_reg(s, r[0], 0xff, r[1]) >= 0;
  for (int reg = 0x9b; reg <= 0xa2; ++reg) ok &= s->set_reg(s, reg, 0xff, 0x00) >= 0;
  return ok;
}

bool restart(uint8_t mhz) {
  esp_camera_deinit();
  return begin(mhz);
}

camera_fb_t* grab() { return esp_camera_fb_get(); }

void release(camera_fb_t* fb) {
  if (fb) esp_camera_fb_return(fb);
}

void printSize(Format f, int& w, int& h) {
  w = cfg::PRINT_WIDTH;
  const int screenH = w * cfg::LCD_H / cfg::LCD_W;  // 454: Seitenverhältnis des Displays
  switch (f) {
    case Format::Square: h = w; break;            // 384 x 384
    case Format::Wide: h = 2 * screenH; break;    // 384 x 908: zwei Vollbilder hintereinander
    case Format::Screen:
    default: h = screenH; break;                  // 384 x 454 wie das Display
  }
}

img::Rect cropFor(Format f, int fw, int fh) {
  // Bildzeilen (fh) laufen entlang des Papiers, Bildspalten über die Druckbreite
  int w;
  switch (f) {
    case Format::Square: w = fh; break;
    case Format::Wide: w = fh * cfg::LCD_W / (2 * cfg::LCD_H); break;
    case Format::Screen:
    default: w = fh * cfg::LCD_W / cfg::LCD_H; break;
  }
  if (w > fw) w = fw;
  return {(fw - w) / 2, 0, w, fh};
}

uint8_t* captureGray(const camera_fb_t* fb, const Settings& s, int& w, int& h) {
  // Einstellungen einmal lesen: sie können parallel vom Handy (Web-Task) geändert werden
  const Format fmt = s.format;
  const bool mirror = s.mirror, flip = s.flip;
  printSize(fmt, w, h);
  const img::Rect crop = cropFor(fmt, fb->width, fb->height);
  uint8_t* out = (uint8_t*)heap_caps_malloc((size_t)w * h, MALLOC_CAP_SPIRAM);
  if (!out) return nullptr;
  img::sampleRgb565BE(fb->buf, fb->width, fb->height, crop, out, w, h, mirror, flip);
  return out;
}

uint8_t* captureColor(const camera_fb_t* fb, const Settings& s, int& w, int& h) {
  const Format fmt = s.format;
  const bool mirror = s.mirror, flip = s.flip;
  const img::Rect c = cropFor(fmt, fb->width, fb->height);
  w = c.w;
  h = c.h;
  uint8_t* out = (uint8_t*)heap_caps_malloc((size_t)w * h * 2, MALLOC_CAP_SPIRAM);
  if (!out) return nullptr;
  for (int dy = 0; dy < h; ++dy) {
    const int sy = c.y + (flip ? h - 1 - dy : dy);
    const uint8_t* src = fb->buf + ((size_t)sy * fb->width + c.x) * 2;
    uint8_t* dst = out + (size_t)dy * w * 2;
    if (!mirror) {
      memcpy(dst, src, (size_t)w * 2);
    } else {
      for (int x = 0; x < w; ++x) {
        dst[x * 2] = src[(w - 1 - x) * 2];
        dst[x * 2 + 1] = src[(w - 1 - x) * 2 + 1];
      }
    }
  }
  return out;
}

}  // namespace cam
