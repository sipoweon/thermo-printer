#include "ui.h"

#include <Arduino.h>
#include <math.h>

#include <algorithm>
#include <functional>
#include <vector>

#include "board.h"
#include "camera.h"
#include "config.h"
#include "imaging.h"
#include "printer.h"
#include "settings.h"
#include "web.h"

namespace ui {

// ---------------------------------------------------------------- Farben ----
static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return lcd.color565(r, g, b); }
static uint16_t swapped(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

// Thermopapier-Look: warmweißes Papier, fast schwarze Punkte
static uint16_t C_PAPER, C_INK, C_BG, C_BAR, C_TEXT, C_DIM, C_ACCENT, C_OK, C_WARN, C_ERR, C_BLUE;
static uint16_t S_PAPER, S_INK;  // byte-getauscht für den Direktzugriff
static uint16_t S_PAPER_DIM, S_INK_DIM;  // außerhalb des Druckbereichs

static const lgfx::IFont* F_SMALL = &lgfx::fonts::efontJA_12;
static const lgfx::IFont* F_MED = &lgfx::fonts::efontJA_16;

static LGFX_Sprite canvas(&lcd);

enum class Screen { Camera, Menu, Printers, Remote };
static Screen g_screen = Screen::Camera;
static bool g_cameraOk = false;
static bool g_dirty = true;

// Kamera-Ansicht
static uint8_t* g_prev = nullptr;  // Graustufen/1-Bit der Vorschau
static float g_lo = 0, g_hi = 255; // geglättete Auto-Level-Werte
static bool g_loupe = false;       // 1:1-Ansicht der Druckpunkte
static bool g_shootRequest = false;
static uint32_t g_freezeUntil = 0;  // nach dem Auslösen kurz Standbild
static uint32_t g_flashUntil = 0;
static int g_shotCount = 0;
static char g_toast[48] = "";
static uint32_t g_toastAt = 0;
static uint32_t g_lookToastAt = 0;  // großer Hinweis beim Look-Wechsel
static uint32_t g_fpsT0 = 0;
static int g_fpsFrames = 0, g_fps = 0;

// Touch
static bool g_touchDown = false;
static int g_tx0, g_ty0, g_tx, g_ty;
static uint32_t g_touchT0;
static bool g_dragging = false;
// Taster
static bool g_btnLast = false;
static uint32_t g_btnChange = 0;

// Handy-Verbindung
static uint32_t g_remoteViews0 = 0;  // Seitenaufrufe beim Öffnen des QR-Bildschirms

// Menü
static int g_menuScroll = 0;
static int g_menuScrollStart = 0;

static void toast(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(g_toast, sizeof g_toast, fmt, ap);
  va_end(ap);
  g_toastAt = millis();
  g_dirty = true;
}

static void applyLightSetting() {
  board::setLight(settings::get().light == Light::On && g_screen == Screen::Camera);
}

// ----------------------------------------------------- Vorschau-Geometrie ----
// Vollbild-Sucher: Der Druckbereich wird so groß wie möglich gezeigt, der Rest des
// Displays mit dem angrenzenden Kamerabild gefüllt und abgedunkelt (wird nicht gedruckt).
struct View {
  img::Rect src;           // Ausschnitt aus dem Kamerabild
  int x, y, w, h;          // Lage auf dem Display
  int px, py, pw, ph;      // Druckbereich auf dem Display
};

static View viewFor(Format f, int fw, int fh) {
  const img::Rect c = cam::cropFor(f, fw, fh);
  const float s = std::min((float)cfg::PREVIEW_W / c.w, (float)cfg::PREVIEW_H / c.h);
  const int ew = std::min(fw, (int)(cfg::PREVIEW_W / s));
  const int eh = std::min(fh, (int)(cfg::PREVIEW_H / s));
  View v;
  v.src = {std::max(0, std::min(fw - ew, c.x + c.w / 2 - ew / 2)),
           std::max(0, std::min(fh - eh, c.y + c.h / 2 - eh / 2)), ew, eh};
  v.w = std::min(cfg::PREVIEW_W, (int)lroundf(ew * s));
  v.h = std::min(cfg::PREVIEW_H, (int)lroundf(eh * s));
  v.x = (cfg::PREVIEW_W - v.w) / 2;
  v.y = cfg::PREVIEW_Y + (cfg::PREVIEW_H - v.h) / 2;
  v.pw = std::min(v.w, (int)lroundf(c.w * s));
  v.ph = std::min(v.h, (int)lroundf(c.h * s));
  v.px = (cfg::PREVIEW_W - v.pw) / 2;
  v.py = cfg::PREVIEW_Y + (cfg::PREVIEW_H - v.ph) / 2;
  return v;
}

// Sucherbild (0/1) in den Canvas: im Druckbereich Papier/Tinte, außerhalb abgedunkelt
static void blitView(const uint8_t* bits, const View& v) {
  uint16_t* buf = (uint16_t*)canvas.getBuffer();
  for (int y = 0; y < v.h; ++y) {
    const int dy = v.y + y;
    const bool rowIn = dy >= v.py && dy < v.py + v.ph;
    const uint8_t* src = bits + (size_t)y * v.w;
    uint16_t* dst = buf + (size_t)dy * cfg::LCD_W + v.x;
    for (int x = 0; x < v.w; ++x) {
      const int dx = v.x + x;
      const bool in = rowIn && dx >= v.px && dx < v.px + v.pw;
      dst[x] = src[x] ? (in ? S_INK : S_INK_DIM) : (in ? S_PAPER : S_PAPER_DIM);
    }
  }
}

// 1-Bit-Bild in den Canvas kopieren (0/1 -> Papier/Tinte)
static void blitBits(const uint8_t* bits, int sw, int sh, int sx, int sy, int dx, int dy, int w,
                     int h) {
  uint16_t* buf = (uint16_t*)canvas.getBuffer();
  for (int y = 0; y < h; ++y) {
    if (sy + y >= sh || dy + y >= cfg::LCD_H) break;
    const uint8_t* src = bits + (size_t)(sy + y) * sw + sx;
    uint16_t* dst = buf + (size_t)(dy + y) * cfg::LCD_W + dx;
    for (int x = 0; x < w && sx + x < sw; ++x) dst[x] = src[x] ? S_INK : S_PAPER;
  }
}

// ------------------------------------------------------------ Druckjobs ----
static printer::Job* newJob(uint8_t* gray, int w, int h) {
  auto* j = new printer::Job();
  j->gray = gray;
  j->w = (uint16_t)w;
  j->h = (uint16_t)h;
  const Settings& s = settings::get();
  j->density = s.density;
  j->feedRows = s.feedRows;
  j->speed = settings::speedValue(s.speed);
  return j;
}

static void submitOrDrop(printer::Job* j, const char* okMsg) {
  if (printer::submit(j)) {
    if (okMsg) toast("%s", okMsg);
  } else {
    free(j->gray);
    delete j;
    toast("Warteschlange voll!");
  }
}

static void captureFrom(camera_fb_t* fb) {
  const Settings& s = settings::get();
  int w, h;
  uint8_t* gray = cam::captureGray(fb, s, w, h);
  if (!gray) {
    toast("Kein Speicher");
    return;
  }
  uint8_t lo = 0, hi = 255;
  if (settings::look(s).autoLevel) img::findLevels(gray, (size_t)w * h, lo, hi);
  printer::Job* j = newJob(gray, w, h);
  j->proc = settings::procParams(s, lo, hi);
  ++g_shotCount;
  char msg[32];
  snprintf(msg, sizeof msg, "Foto %d  ->  Druck", g_shotCount);
  submitOrDrop(j, msg);
}

static void testPrint() {
  const int W = cfg::PRINT_WIDTH, H = 420;
  LGFX_Sprite spr(&lcd);
  spr.setPsram(true);
  spr.setColorDepth(lgfx::color_depth_t::grayscale_8bit);
  if (!spr.createSprite(W, H)) {
    toast("Kein Speicher");
    return;
  }
  spr.fillScreen(TFT_WHITE);
  spr.setTextColor(TFT_BLACK);
  spr.setFont(&lgfx::fonts::efontJA_24_b);
  spr.drawString("ThermoCam", 8, 6);
  spr.setFont(&lgfx::fonts::efontJA_16);
  const printer::Status st = printer::status();
  char line[64];
  snprintf(line, sizeof line, "%s  (%s)", st.name, tp::familyName(st.family));
  spr.drawString(line, 8, 40);
  const Settings& s = settings::get();
  snprintf(line, sizeof line, "%s  Dichte %d  Tempo %s", settings::look(s).name, s.density,
           settings::speedName(s.speed));
  spr.drawString(line, 8, 62);
  // Graukeil
  for (int x = 0; x < W; ++x) {
    const uint8_t g = (uint8_t)(x * 255 / (W - 1));
    spr.drawFastVLine(x, 92, 60, spr.color888(g, g, g));
  }
  // Stufen 0..100 %
  for (int i = 0; i < 8; ++i) {
    const uint8_t g = (uint8_t)(i * 255 / 7);
    spr.fillRect(i * 48, 160, 48, 48, spr.color888(g, g, g));
  }
  // Linien und Kreise
  for (int i = 0; i < 12; ++i) spr.drawFastHLine(0, 220 + i * 3, W, TFT_BLACK);
  for (int r = 10; r < 90; r += 8) spr.drawCircle(W / 2, 330, r, TFT_BLACK);
  spr.drawRect(0, 0, W, H, TFT_BLACK);

  uint8_t* gray = (uint8_t*)heap_caps_malloc((size_t)W * H, MALLOC_CAP_SPIRAM);
  if (!gray) {
    toast("Kein Speicher");
    return;
  }
  memcpy(gray, spr.getBuffer(), (size_t)W * H);
  spr.deleteSprite();
  printer::Job* j = newJob(gray, W, H);
  j->proc = settings::procParams(s, 0, 255);
  j->proc.tone.autoLevel = false;
  j->proc.sharpen = 0;
  submitOrDrop(j, "Testdruck gesendet");
}

static void feedPaper() {
  const int W = cfg::PRINT_WIDTH, H = 8;
  uint8_t* gray = (uint8_t*)heap_caps_calloc((size_t)W * H, 1, MALLOC_CAP_SPIRAM);
  if (!gray) return;
  printer::Job* j = newJob(gray, W, H);
  j->preDithered = true;
  j->feedRows = 120;
  submitOrDrop(j, "Vorschub");
}

// --------------------------------------------------------------- Menü ----
struct MenuItem {
  const char* label;
  std::function<String()> value;      // nullptr = Aktion
  std::function<void(int)> change;    // +1 / -1 (bei Aktionen: ausführen)
};

static std::vector<MenuItem> g_items;

template <typename T>
static void cycle(T& v, int dir, int count) {
  int i = ((int)v + dir + count) % count;
  v = (T)i;
}
static void clampAdd(int8_t& v, int d, int lo, int hi) { v = (int8_t)std::max(lo, std::min(hi, v + d)); }
static void clampAddU(uint8_t& v, int d, int lo, int hi) { v = (uint8_t)std::max(lo, std::min(hi, (int)v + d)); }

static Settings& S() { return settings::get(); }
static Look& LK() { return settings::look(settings::get()); }

static void switchLook(int dir) {
  Settings& s = settings::get();
  s.preset = (uint8_t)((s.preset + dir + kLooks) % kLooks);
  settings::markDirty();
  g_lookToastAt = millis();
  g_dirty = true;
}

static void openRemote() {
  web::start();
  g_remoteViews0 = web::pageViews();
  g_screen = Screen::Remote;
  g_dirty = true;
}

static void buildMenu() {
  g_items = {
      {"Am Handy einstellen …", nullptr, [](int) { openRemote(); }},
      {"Look", [] { return String(LK().name); }, [](int d) { switchLook(d); }},
      {"· Raster", [] { return String(img::ditherName(LK().dither)); },
       [](int d) { cycle(LK().dither, d, (int)img::Dither::COUNT); }},
      {"· Helligkeit", [] { return String(LK().brightness > 0 ? "+" : "") + String(LK().brightness); },
       [](int d) { clampAdd(LK().brightness, d, -5, 5); }},
      {"· Kontrast", [] { return String(LK().contrast > 0 ? "+" : "") + String(LK().contrast); },
       [](int d) { clampAdd(LK().contrast, d, -5, 5); }},
      {"· Gamma", [] { return String(LK().gamma10 / 10.0f, 1); },
       [](int d) { clampAddU(LK().gamma10, d, 5, 25); }},
      {"· Schärfe", [] { return String(LK().sharpen); }, [](int d) { clampAddU(LK().sharpen, d, 0, 3); }},
      {"· Auto-Kontrast", [] { return String(LK().autoLevel ? "An" : "Aus"); },
       [](int) { LK().autoLevel = !LK().autoLevel; }},
      {"Format", [] { return String(settings::formatName(S().format)); },
       [](int d) { cycle(S().format, d, (int)Format::COUNT); }},
      {"Druckdichte", [] { return String(S().density); }, [](int d) { clampAddU(S().density, d, 1, 5); }},
      {"Vorschub", [] { return String(S().feedRows) + " px"; },
       [](int d) { clampAddU(S().feedRows, d * 20, 0, 240); }},
      {"Drucktempo", [] { return String(settings::speedName(S().speed)); },
       [](int d) { cycle(S().speed, d, (int)Speed::COUNT); }},
      {"Licht", [] { return String(settings::lightName(S().light)); },
       [](int d) { cycle(S().light, d, (int)Light::COUNT); }},
      {"Spiegeln", [] { return String(S().mirror ? "An" : "Aus"); }, [](int) { S().mirror = !S().mirror; }},
      {"Kopfüber", [] { return String(S().flip ? "An" : "Aus"); }, [](int) { S().flip = !S().flip; }},
      {"Display", [] { return String(S().lcdLevel); },
       [](int d) {
         clampAddU(S().lcdLevel, d, 1, 10);
         board::setBacklight(S().lcdLevel);
       }},
      {"Protokoll", [] { return String(settings::protoName(S().protocol)); },
       [](int d) { cycle(S().protocol, d, (int)ProtoChoice::COUNT); }},
      {"Drucker suchen …", nullptr,
       [](int) {
         printer::startScan();
         g_screen = Screen::Printers;
       }},
      {"Letztes Bild nochmal", nullptr, [](int) { printer::reprintLast(); toast("Nochmal"); }},
      {"Testdruck", nullptr, [](int) { testPrint(); }},
      {"Papier vorschieben", nullptr, [](int) { feedPaper(); }},
      {"Drucker vergessen", nullptr, [](int) { printer::forget(); }},
      {"Ausschalten", nullptr,
       [](int) {
         settings::save();
         board::powerOff();
       }},
  };
}

static constexpr int MENU_TITLE_H = 32;
static constexpr int MENU_ROW_H = 32;

static void drawTitle(const char* title) {
  canvas.fillRect(0, 0, cfg::LCD_W, MENU_TITLE_H, C_BAR);
  canvas.setFont(F_MED);
  canvas.setTextColor(C_ACCENT);
  canvas.setTextDatum(lgfx::textdatum_t::middle_left);
  canvas.drawString("‹ Zurück", 6, MENU_TITLE_H / 2);
  canvas.setTextColor(C_TEXT);
  canvas.setTextDatum(lgfx::textdatum_t::middle_right);
  canvas.drawString(title, cfg::LCD_W - 8, MENU_TITLE_H / 2);
}

static int menuMaxScroll() {
  const int total = (int)g_items.size() * MENU_ROW_H;
  return std::max(0, total - (cfg::LCD_H - MENU_TITLE_H));
}

static void drawMenu() {
  canvas.fillScreen(C_BG);
  canvas.setFont(F_MED);
  for (size_t i = 0; i < g_items.size(); ++i) {
    const int y = MENU_TITLE_H + (int)i * MENU_ROW_H - g_menuScroll;
    if (y + MENU_ROW_H < MENU_TITLE_H || y > cfg::LCD_H) continue;
    const MenuItem& it = g_items[i];
    canvas.drawFastHLine(8, y + MENU_ROW_H - 1, cfg::LCD_W - 16, C_BAR);
    canvas.setTextDatum(lgfx::textdatum_t::middle_left);
    canvas.setTextColor(it.value ? C_TEXT : C_ACCENT);
    canvas.drawString(it.label, 10, y + MENU_ROW_H / 2);
    if (it.value) {
      canvas.setTextDatum(lgfx::textdatum_t::middle_center);
      canvas.setTextColor(C_DIM);
      canvas.drawString("‹", 136, y + MENU_ROW_H / 2);
      canvas.drawString("›", 228, y + MENU_ROW_H / 2);
      canvas.setTextColor(C_TEXT);
      canvas.drawString(it.value().c_str(), 182, y + MENU_ROW_H / 2);
    }
  }
  drawTitle("Einstellungen");
}

static void menuTap(int x, int y) {
  if (y < MENU_TITLE_H) {
    if (x < 120) {
      g_screen = Screen::Camera;
      settings::markDirty();
    }
    return;
  }
  const int idx = (y - MENU_TITLE_H + g_menuScroll) / MENU_ROW_H;
  if (idx < 0 || idx >= (int)g_items.size()) return;
  MenuItem& it = g_items[idx];
  if (!it.value) {
    it.change(0);
  } else {
    it.change(x >= 120 && x < 160 ? -1 : +1);  // links von der Mitte = weniger
    settings::markDirty();
  }
}

// ------------------------------------------------------- Druckerauswahl ----
static printer::Found g_found[16];
static int g_foundN = 0;

static void drawPrinters() {
  canvas.fillScreen(C_BG);
  const bool running = printer::scanRunning();
  g_foundN = printer::scanResults(g_found, 16);
  canvas.setFont(F_SMALL);
  canvas.setTextDatum(lgfx::textdatum_t::top_left);
  canvas.setTextColor(C_DIM);
  canvas.drawString(running ? "Suche läuft … (5 s)" : "Antippen zum Verbinden", 10, MENU_TITLE_H + 6);
  const int rowH = 38;
  for (int i = 0; i < g_foundN && i < 5; ++i) {
    const int y = MENU_TITLE_H + 26 + i * rowH;
    const printer::Found& f = g_found[i];
    canvas.fillRoundRect(6, y, cfg::LCD_W - 12, rowH - 4, 6, C_BAR);
    canvas.setFont(F_MED);
    canvas.setTextColor(f.likely ? C_TEXT : C_DIM);
    canvas.drawString(f.name, 14, y + 3);
    canvas.setFont(F_SMALL);
    canvas.setTextColor(C_DIM);
    char sub[40];
    snprintf(sub, sizeof sub, "%s  %d dBm%s", f.addr, f.rssi, f.likely ? "  ✓" : "");
    canvas.drawString(sub, 14, y + 20);
  }
  if (!running && g_foundN == 0) {
    canvas.setTextColor(C_TEXT);
    canvas.drawString("Nichts gefunden. Drucker an?", 10, MENU_TITLE_H + 40);
  }
  // Neu suchen
  canvas.fillRoundRect(40, cfg::LCD_H - 40, cfg::LCD_W - 80, 32, 8, running ? C_BAR : C_ACCENT);
  canvas.setFont(F_MED);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(running ? C_DIM : C_BG);
  canvas.drawString("Neu suchen", cfg::LCD_W / 2, cfg::LCD_H - 24);
  drawTitle("Drucker");
}

static void printersTap(int x, int y) {
  if (y < MENU_TITLE_H) {
    if (x < 120) g_screen = Screen::Menu;
    return;
  }
  if (y > cfg::LCD_H - 44) {
    if (!printer::scanRunning()) printer::startScan();
    return;
  }
  const int idx = (y - MENU_TITLE_H - 26) / 38;
  if (idx >= 0 && idx < g_foundN && idx < 5) {
    printer::choose(g_found[idx]);
    toast("Verbinde mit %s", g_found[idx].name);
    g_screen = Screen::Camera;
  }
}

// ------------------------------------------------------ Handy-Verbindung ----
static constexpr int REMOTE_BTN_H = 34;

static void drawRemote() {
  canvas.fillScreen(C_BG);
  canvas.setTextDatum(lgfx::textdatum_t::top_center);
  const int cx = cfg::LCD_W / 2;
  if (!web::active()) {
    canvas.setFont(F_MED);
    canvas.setTextColor(web::failed() ? C_ERR : C_DIM);
    canvas.drawString(web::failed() ? "WLAN-Start fehlgeschlagen" : "WLAN startet …", cx, 120);
  } else {
    // Schritt 1: WLAN-QR (Handy-Kamera verbindet direkt). Schritt 2: Adresse der Seite.
    const bool joined = web::clients() > 0;
    char qr[96];
    if (joined) snprintf(qr, sizeof qr, "%s", web::url());
    else snprintf(qr, sizeof qr, "WIFI:T:WPA;S:%s;P:%s;;", web::ssid(), web::password());
    const int Q = 172;
    canvas.qrcode(qr, (cfg::LCD_W - Q) / 2, MENU_TITLE_H + 4, Q, 1, true);
    int y = MENU_TITLE_H + Q + 8;
    canvas.setFont(F_SMALL);
    canvas.setTextColor(C_TEXT);
    if (!joined) {
      canvas.drawString("1. Mit der Handy-Kamera scannen", cx, y);
      canvas.setTextColor(C_DIM);
      char line[64];
      snprintf(line, sizeof line, "%s  ·  %s", web::ssid(), web::password());
      canvas.drawString(line, cx, y + 16);
    } else {
      canvas.drawString("2. Seite öffnet sich – sonst scannen", cx, y);
      canvas.setTextColor(C_DIM);
      canvas.drawString("http://192.168.4.1", cx, y + 16);
    }
  }
  // Gerätemenü | WLAN aus
  const int by = cfg::LCD_H - REMOTE_BTN_H - 2, bh = REMOTE_BTN_H - 4;
  canvas.fillRoundRect(8, by, 108, bh, 8, C_BAR);
  canvas.fillRoundRect(124, by, 108, bh, 8, C_BAR);
  canvas.setFont(F_MED);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("Menü", 62, by + bh / 2);
  canvas.drawString("WLAN aus", 178, by + bh / 2);
  drawTitle("Handy");
}

static void remoteTap(int x, int y) {
  if (y < MENU_TITLE_H) {
    if (x < 120) g_screen = Screen::Camera;  // WLAN bleibt an
    return;
  }
  if (y > cfg::LCD_H - REMOTE_BTN_H - 4) {
    g_screen = Screen::Menu;
    g_menuScroll = 0;
    if (x >= cfg::LCD_W / 2) {
      web::stop();
      toast("WLAN aus");
    }
  }
}

// Befehle und Bilder vom Handy (Web-Task) ausführen
static void serviceWeb() {
  for (web::Cmd c; (c = web::takeCommand()) != web::Cmd::None;) {
    switch (c) {
      case web::Cmd::Shoot:
        if (g_screen != Screen::Camera) {
          g_screen = Screen::Camera;
          applyLightSetting();
        }
        g_shootRequest = true;
        break;
      case web::Cmd::TestPrint: testPrint(); break;
      case web::Cmd::Feed: feedPaper(); break;
      case web::Cmd::PowerOff:
        settings::save();
        board::powerOff();
        break;
      default: break;
    }
  }
  uint8_t* gray;
  int w, h;
  if (web::takeUpload(gray, w, h)) {
    const Settings& s = settings::get();
    uint8_t lo = 0, hi = 255;
    if (settings::look(s).autoLevel) img::findLevels(gray, (size_t)w * h, lo, hi);
    printer::Job* j = newJob(gray, w, h);
    j->proc = settings::procParams(s, lo, hi);
    submitOrDrop(j, "Bild vom Handy -> Druck");
  }
  // Seite wurde auf dem Handy geöffnet -> zurück zur Live-Vorschau
  if (g_screen == Screen::Remote && web::pageViews() != g_remoteViews0) {
    g_screen = Screen::Camera;
    applyLightSetting();
    toast("Handy verbunden");
  }
  // Vom Handy geänderte Einstellungen, die Hardware betreffen (I2C nur aus diesem Task)
  static uint8_t lastLcd = 0;
  static Light lastLight = Light::COUNT;
  const Settings& s = settings::get();
  if (s.lcdLevel != lastLcd) {
    lastLcd = s.lcdLevel;
    board::setBacklight(lastLcd);
  }
  if (s.light != lastLight) {
    lastLight = s.light;
    applyLightSetting();
  }
}

// ------------------------------------------------------- Kamera-Ansicht ----
static void pill(int x, int y, int w, int h) { canvas.fillRoundRect(x, y, w, h, h / 2, C_BAR); }

static void roundButton(int cx, int cy) {
  canvas.fillCircle(cx, cy, 15, C_BAR);
  canvas.drawCircle(cx, cy, 15, C_DIM);
}

static void chevron(int cx, int cy, int dir, uint16_t c) {
  for (int t = -1; t <= 1; ++t) {
    canvas.drawLine(cx + 3 * dir + t, cy - 6, cx - 3 * dir + t, cy, c);
    canvas.drawLine(cx - 3 * dir + t, cy, cx + 3 * dir + t, cy + 6, c);
  }
}

// QR-Symbol für den Einstellungs-/Handy-Knopf
static void qrIcon(int cx, int cy, uint16_t c) {
  const int x0 = cx - 8, y0 = cy - 8;
  auto finder = [&](int x, int y) {
    canvas.drawRect(x, y, 7, 7, c);
    canvas.fillRect(x + 2, y + 2, 3, 3, c);
  };
  finder(x0, y0);
  finder(x0 + 10, y0);
  finder(x0, y0 + 10);
  canvas.fillRect(x0 + 10, y0 + 10, 2, 2, c);
  canvas.fillRect(x0 + 14, y0 + 10, 3, 2, c);
  canvas.fillRect(x0 + 11, y0 + 13, 2, 4, c);
  canvas.fillRect(x0 + 15, y0 + 14, 2, 3, c);
}

// "Nochmal"-Symbol: Kreispfeil
static void againIcon(int cx, int cy, uint16_t c) {
  canvas.fillArc(cx, cy, 8, 6, 40, 320, c);
  canvas.fillTriangle(cx + 4, cy - 9, cx + 11, cy - 3, cx + 3, cy - 1, c);
}

static void drawTopOverlay() {
  const printer::Status st = printer::status();
  uint16_t dot = C_WARN;
  char left[40];
  switch (st.state) {
    case printer::State::Ready:
      dot = C_OK;
      snprintf(left, sizeof left, "%s", st.name);
      break;
    case printer::State::Printing:
      dot = C_BLUE;
      snprintf(left, sizeof left, "Druckt %d%%", std::max(0, st.progress));
      break;
    case printer::State::Connecting: snprintf(left, sizeof left, "Verbinde …"); break;
    default: snprintf(left, sizeof left, "Suche …"); break;
  }
  canvas.setFont(F_SMALL);
  canvas.setTextDatum(lgfx::textdatum_t::middle_left);
  const int lw = canvas.textWidth(left) + 24;
  pill(3, 3, lw, 18);
  canvas.fillCircle(12, 12, 4, dot);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(left, 20, 12);

  char right[40];
  const Settings& s = settings::get();
  int n = snprintf(right, sizeof right, "%s%s", web::active() ? "WLAN  " : "",
                   settings::formatName(s.format));
  if (st.queued > 0) n += snprintf(right + n, sizeof right - n, "  ⧗%d", st.queued);
  if (st.battery >= 0) snprintf(right + n, sizeof right - n, "  %d%%", st.battery);
  const int rw = canvas.textWidth(right) + 16;
  pill(cfg::LCD_W - 3 - rw, 3, rw, 18);
  canvas.setTextDatum(lgfx::textdatum_t::middle_right);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(right, cfg::LCD_W - 11, 12);
}

// Untere Reihe:  ‹  [QR]   ••• Look   [↻]  ›
static constexpr int BTN_Y = cfg::LCD_H - 19;
static constexpr int BTN_PREV_X = 18, BTN_SET_X = 53, BTN_AGAIN_X = cfg::LCD_W - 53,
                     BTN_NEXT_X = cfg::LCD_W - 18;

static void drawBottomOverlay() {
  roundButton(BTN_PREV_X, BTN_Y);
  chevron(BTN_PREV_X - 1, BTN_Y, +1, C_ACCENT);
  roundButton(BTN_NEXT_X, BTN_Y);
  chevron(BTN_NEXT_X + 1, BTN_Y, -1, C_ACCENT);
  roundButton(BTN_SET_X, BTN_Y);
  qrIcon(BTN_SET_X, BTN_Y, web::active() ? C_ACCENT : C_TEXT);
  roundButton(BTN_AGAIN_X, BTN_Y);
  againIcon(BTN_AGAIN_X, BTN_Y, C_TEXT);

  // Look-Anzeige: Punkte + Name
  const Settings& s = settings::get();
  canvas.setFont(F_SMALL);
  const int maxW = BTN_AGAIN_X - BTN_SET_X - 38;
  const int tw = std::min(maxW - 30, (int)canvas.textWidth(settings::look(s).name));
  const int w = tw + 30, x = (cfg::LCD_W - w) / 2;
  pill(x, BTN_Y - 11, w, 22);
  for (int i = 0; i < kLooks; ++i)
    canvas.fillCircle(x + 9 + i * 6, BTN_Y, 2, i == s.preset % kLooks ? C_ACCENT : C_DIM);
  canvas.setClipRect(x + 24, BTN_Y - 11, tw + 1, 22);
  canvas.setTextDatum(lgfx::textdatum_t::middle_left);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(settings::look(s).name, x + 24, BTN_Y);
  canvas.clearClipRect();
}

static void drawToast() {
  // Look-Wechsel: groß in der Mitte
  if (millis() - g_lookToastAt < 900) {
    const Look& l = settings::look(settings::get());
    canvas.setFont(F_MED);
    const int w = std::min(cfg::LCD_W - 30, (int)canvas.textWidth(l.name) + 36);
    const int y = cfg::LCD_H / 2 - 22;
    canvas.fillRoundRect((cfg::LCD_W - w) / 2, y, w, 44, 12, C_BAR);
    canvas.setTextColor(C_ACCENT);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.drawString(l.name, cfg::LCD_W / 2, y + 22);
  }
  const printer::Status st = printer::status();
  const char* msg = nullptr;
  uint32_t at = 0;
  if (millis() - g_toastAt < 1600) {
    msg = g_toast;
    at = g_toastAt;
  }
  if (st.messageAt && millis() - st.messageAt < 2500 && st.messageAt > at) msg = st.message;
  if (!msg || !msg[0]) return;
  canvas.setFont(F_SMALL);
  const int w = std::min(cfg::LCD_W - 16, (int)canvas.textWidth(msg) + 20);
  const int y = cfg::LCD_H - cfg::BOTTOM_ZONE - 30;
  canvas.fillRoundRect((cfg::LCD_W - w) / 2, y, w, 24, 12, C_BAR);
  canvas.setTextColor(C_TEXT);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.drawString(msg, cfg::LCD_W / 2, y + 12);
}

static void renderCameraFrame(camera_fb_t* fb) {
  const Settings& s = settings::get();
  canvas.fillRect(0, cfg::PREVIEW_Y, cfg::LCD_W, cfg::PREVIEW_H, C_BG);
  if (!fb) {
    canvas.setFont(F_MED);
    canvas.setTextColor(C_ERR);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.drawString(g_cameraOk ? "Kein Kamerabild" : "Kamera-Fehler", cfg::LCD_W / 2,
                      cfg::PREVIEW_Y + cfg::PREVIEW_H / 2);
    return;
  }

  if (g_loupe) {
    // Exakt die Druck-Pipeline, Mitte 1:1 anzeigen (jedes Pixel = ein Druckpunkt)
    int w, h;
    uint8_t* gray = cam::captureGray(fb, s, w, h);
    if (gray) {
      uint8_t lo, hi;
      img::findLevels(gray, (size_t)w * h, lo, hi);
      g_lo = g_lo * 0.7f + lo * 0.3f;
      g_hi = g_hi * 0.7f + hi * 0.3f;
      img::process(gray, w, h, settings::procParams(s, (uint8_t)g_lo, (uint8_t)g_hi));
      const int vw = std::min(w, cfg::PREVIEW_W), vh = std::min(h, cfg::PREVIEW_H);
      blitBits(gray, w, h, (w - vw) / 2, (h - vh) / 2, (cfg::PREVIEW_W - vw) / 2,
               cfg::PREVIEW_Y + (cfg::PREVIEW_H - vh) / 2, vw, vh);
      free(gray);
    }
    canvas.setFont(F_SMALL);
    canvas.setTextColor(C_ACCENT);
    canvas.setTextDatum(lgfx::textdatum_t::top_left);
    canvas.drawString("1:1 Lupe", 6, cfg::TOP_ZONE);
    return;
  }

  const View v = viewFor(s.format, fb->width, fb->height);
  const int w = v.w, h = v.h;
  img::sampleRgb565BE(fb->buf, fb->width, fb->height, v.src, g_prev, w, h, s.mirror, s.flip);
  uint8_t lo, hi;
  img::findLevels(g_prev, (size_t)w * h, lo, hi);
  g_lo = g_lo * 0.7f + lo * 0.3f;  // ruhiger, kein Flackern
  g_hi = g_hi * 0.7f + hi * 0.3f;
  img::ProcParams p = settings::procParams(s, (uint8_t)g_lo, (uint8_t)g_hi);
  if (p.sharpen) p.sharpen = std::max(1, p.sharpen - 1);  // Vorschau ist kleiner
  img::process(g_prev, w, h, p);
  blitView(g_prev, v);
}

static void shoot(camera_fb_t*& fb) {
  const Settings& s = settings::get();
  if (s.light == Light::Flash) {
    cam::release(fb);
    board::setLight(true);
    delay(220);                  // Belichtung anpassen lassen
    cam::release(cam::grab());   // altes Bild verwerfen
    fb = cam::grab();
    board::setLight(false);
  }
  if (fb) captureFrom(fb);
  g_freezeUntil = millis() + 350;
  g_flashUntil = millis() + 90;
}

static void cameraTap(int x, int y) {
  if (y < cfg::TOP_ZONE) {
    if (x < cfg::LCD_W / 2) {
      g_screen = Screen::Printers;
      printer::startScan();
    } else {
      Settings& s = settings::get();
      cycle(s.format, 1, (int)Format::COUNT);
      settings::markDirty();
      toast("%s", settings::formatName(s.format));
    }
    return;
  }
  if (y >= cfg::LCD_H - cfg::BOTTOM_ZONE) {
    if (x < BTN_PREV_X + 18) {
      switchLook(-1);
    } else if (x < BTN_SET_X + 20) {
      openRemote();
    } else if (x >= BTN_NEXT_X - 18) {
      switchLook(+1);
    } else if (x >= BTN_AGAIN_X - 20) {
      printer::reprintLast();
      toast("Nochmal drucken");
    } else {
      switchLook(+1);  // Look-Anzeige antippen
    }
    return;
  }
  g_loupe = !g_loupe;
  toast(g_loupe ? "Lupe 1:1" : "Vorschau");
}

static void cameraSwipe(int dx, int dy) {
  if (abs(dx) > abs(dy)) {
    switchLook(dx < 0 ? 1 : -1);
  } else {
    Look& l = LK();
    clampAdd(l.brightness, dy < 0 ? 1 : -1, -5, 5);
    toast("Helligkeit %+d", l.brightness);
    settings::markDirty();
  }
}

// ------------------------------------------------------------ Eingaben ----
static void handleInput() {
  // Hardware-Auslöser (GPIO0): löst sofort beim Drücken aus
  const bool btn = board::shutterDown();
  if (btn != g_btnLast && millis() - g_btnChange > 40) {
    g_btnChange = millis();
    g_btnLast = btn;
    if (btn) {
      if (g_screen != Screen::Camera) {
        g_screen = Screen::Camera;
        g_dirty = true;
        applyLightSetting();
      }
      g_shootRequest = true;
    }
  }

  int x, y;
  const bool down = board::readTouch(x, y);
  if (down && !g_touchDown) {
    g_touchDown = true;
    g_dragging = false;
    g_tx0 = g_tx = x;
    g_ty0 = g_ty = y;
    g_touchT0 = millis();
    g_menuScrollStart = g_menuScroll;
  } else if (down) {
    g_tx = x;
    g_ty = y;
    if (abs(g_tx - g_tx0) > 12 || abs(g_ty - g_ty0) > 12) g_dragging = true;
    if (g_dragging && g_screen == Screen::Menu) {
      g_menuScroll = std::max(0, std::min(menuMaxScroll(), g_menuScrollStart - (g_ty - g_ty0)));
      g_dirty = true;
    }
  } else if (g_touchDown) {
    g_touchDown = false;
    g_dirty = true;
    const int dx = g_tx - g_tx0, dy = g_ty - g_ty0;
    if (!g_dragging) {
      switch (g_screen) {
        case Screen::Camera: cameraTap(g_tx0, g_ty0); break;
        case Screen::Menu: menuTap(g_tx0, g_ty0); break;
        case Screen::Printers: printersTap(g_tx0, g_ty0); break;
        case Screen::Remote: remoteTap(g_tx0, g_ty0); break;
      }
      applyLightSetting();
    } else if (g_screen == Screen::Camera && g_ty0 > cfg::TOP_ZONE &&
               g_ty0 < cfg::LCD_H - cfg::BOTTOM_ZONE && (abs(dx) > 30 || abs(dy) > 30)) {
      cameraSwipe(dx, dy);
    }
  }
}

// ----------------------------------------------------------- Öffentlich ----
void begin(bool cameraOk) {
  g_cameraOk = cameraOk;
  C_PAPER = rgb(238, 234, 224);
  C_INK = rgb(28, 28, 34);
  C_BG = rgb(18, 18, 20);
  C_BAR = rgb(40, 41, 46);
  C_TEXT = rgb(235, 235, 235);
  C_DIM = rgb(140, 142, 150);
  C_ACCENT = rgb(255, 176, 0);
  C_OK = rgb(60, 200, 90);
  C_WARN = rgb(240, 180, 40);
  C_ERR = rgb(240, 70, 60);
  C_BLUE = rgb(70, 150, 255);
  S_PAPER = swapped(C_PAPER);
  S_INK = swapped(C_INK);
  S_PAPER_DIM = swapped(rgb(92, 90, 86));
  S_INK_DIM = swapped(rgb(20, 20, 24));

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  canvas.createSprite(cfg::LCD_W, cfg::LCD_H);
  // Vorschaupuffer bevorzugt im schnellen internen RAM, aber genug Reserve fürs WLAN lassen
  const size_t prevSize = (size_t)cfg::PREVIEW_W * cfg::PREVIEW_H;
  if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) > prevSize + 80 * 1024)
    g_prev = (uint8_t*)heap_caps_malloc(prevSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!g_prev) g_prev = (uint8_t*)heap_caps_malloc(prevSize, MALLOC_CAP_SPIRAM);
  buildMenu();
  applyLightSetting();
}

void loop() {
  handleInput();
  serviceWeb();

  if (g_screen == Screen::Camera) {
    camera_fb_t* fb = g_cameraOk ? cam::grab() : nullptr;
    const bool frozen = millis() < g_freezeUntil;
    if (g_shootRequest && fb) {
      g_shootRequest = false;
      shoot(fb);
    } else if (g_shootRequest && !g_cameraOk) {
      g_shootRequest = false;
      toast("Keine Kamera");
    }
    if (!frozen) renderCameraFrame(fb);
    cam::release(fb);

    if (millis() < g_flashUntil) canvas.fillRect(0, cfg::PREVIEW_Y, cfg::LCD_W, cfg::PREVIEW_H, C_PAPER);
    drawTopOverlay();
    drawBottomOverlay();
    drawToast();
    canvas.pushSprite(&lcd, 0, 0);

    ++g_fpsFrames;
    if (millis() - g_fpsT0 > 5000) {
      g_fps = g_fpsFrames / 5;
      g_fpsFrames = 0;
      g_fpsT0 = millis();
      Serial.printf("[ui] %d fps, PSRAM frei %u KB, intern %u KB\n", g_fps,
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
    }
  } else {
    // Menü / Druckerliste: nur neu zeichnen, wenn nötig (Liste: regelmäßig)
    static uint32_t lastDraw = 0;
    const uint32_t every = g_screen == Screen::Printers ? 300
                           : g_screen == Screen::Remote ? 400
                           : web::active() ? 600   // Menü: Änderungen vom Handy zeigen
                                           : 0;
    if (g_dirty || (every && millis() - lastDraw > every) || millis() - g_toastAt < 1700) {
      g_dirty = false;
      lastDraw = millis();
      if (g_screen == Screen::Menu) drawMenu();
      else if (g_screen == Screen::Remote) drawRemote();
      else drawPrinters();
      drawToast();
      canvas.pushSprite(&lcd, 0, 0);
    }
    delay(15);
  }

  // Status-LED: blau beim Drucken
  static printer::State lastState = printer::State::Idle;
  const printer::State st = printer::status().state;
  if (st != lastState) {
    lastState = st;
    if (st == printer::State::Printing) board::setRgb(0, 0, 40);
    else board::setRgb(0, 0, 0);
  }
  settings::loop();
}

}  // namespace ui
