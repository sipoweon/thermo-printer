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
#include "sound.h"
#include "storage.h"
#include "web.h"

// Bedienung für das 240x284-Display mit runden Ecken:
//  - Bedienelemente groß (Touch-Fläche ≥ 44 px) und mit Abstand zu den Ecken
//  - Kamera: Vollbild-Sucher; Antippen blendet die Bedienelemente ein/aus
//  - Menü: Liste mit großen Zeilen; Werte werden auf einer eigenen Seite mit − / + geändert

namespace ui {

// ---------------------------------------------------------------- Farben ----
static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return lcd.color565(r, g, b); }
static uint16_t swapped(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }

// Thermopapier-Look: warmweißes Papier, fast schwarze Punkte
static uint16_t C_PAPER, C_INK, C_BG, C_BAR, C_BAR2, C_TEXT, C_DIM, C_ACCENT, C_OK, C_WARN, C_ERR,
    C_BLUE;
static uint16_t S_PAPER, S_INK;          // byte-getauscht für den Direktzugriff
static uint16_t S_PAPER_DIM, S_INK_DIM;  // außerhalb des Druckbereichs

static const lgfx::IFont* F_SMALL = &lgfx::fonts::efontJA_12;
static const lgfx::IFont* F_MED = &lgfx::fonts::efontJA_16;
static const lgfx::IFont* F_BIG = &lgfx::fonts::efontJA_24;

static LGFX_Sprite canvas(&lcd);

// Display und SD-Karte teilen sich die CS-Leitung -> Ausgabe unter der Sperre
static void pushCanvas() {
  board::lockDisplay();
  canvas.pushSprite(&lcd, 0, 0);
  board::unlockDisplay();
}

enum class Screen { Camera, Menu, Edit, Printers, Remote };
static Screen g_screen = Screen::Camera;
static bool g_cameraOk = false;
static bool g_dirty = true;

// Kamera-Ansicht
static float g_lo = 0, g_hi = 255;  // geglättete Auto-Level-Werte
static bool g_controls = true;      // Bedienelemente eingeblendet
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
static bool g_dragging = false;
// Taster
static bool g_btnLast = false;
static uint32_t g_btnChange = 0;
static uint32_t g_btnDownAt = 0;
static bool g_btnArmed = true;        // nach dem Einschalten erst loslassen
static bool g_shotFromButton = false;  // Druck/Speichern erst beim Loslassen
static bool g_speakerOn = false;
static bool g_evOpen = false;          // Belichtungs-Leiste eingeblendet
static constexpr int EV_MIN = -4, EV_MAX = 4;  // Belichtungskorrektur in halben Blenden
static uint32_t g_evAt = 0;

// Handy-Verbindung
static uint32_t g_remoteViews0 = 0;  // Seitenaufrufe beim Öffnen des QR-Bildschirms

// Menü
static int g_menuScroll = 0;
static int g_menuScrollStart = 0;
static int g_editIdx = -1;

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

static void goCamera() {
  g_screen = Screen::Camera;
  g_dirty = true;
  settings::markDirty();
  applyLightSetting();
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

// Eine gerasterte Sucherzeile (0/1) in den Canvas: im Druckbereich Papier/Tinte,
// außerhalb abgedunkelt. Wird aus beiden Kernen aufgerufen (verschiedene Zeilen).
static void emitRow(void* ctx, int y, const uint8_t* bits) {
  const View& v = *(const View*)ctx;
  uint16_t* dst = (uint16_t*)canvas.getBuffer() + (size_t)(v.y + y) * cfg::LCD_W + v.x;
  const int dy = v.y + y;
  if (dy < v.py || dy >= v.py + v.ph) {
    for (int x = 0; x < v.w; ++x) dst[x] = bits[x] ? S_INK_DIM : S_PAPER_DIM;
    return;
  }
  const int a = v.px - v.x, b = a + v.pw;  // Druckbereich innerhalb der Zeile
  for (int x = 0; x < a; ++x) dst[x] = bits[x] ? S_INK_DIM : S_PAPER_DIM;
  for (int x = a; x < b; ++x) dst[x] = bits[x] ? S_INK : S_PAPER;
  for (int x = b; x < v.w; ++x) dst[x] = bits[x] ? S_INK_DIM : S_PAPER_DIM;
}

// Helfer auf Core 0: rechnet die untere Hälfte des Sucherbilds parallel zur oberen
struct PreviewWork {
  img::PreviewParams p;
  View v;
  int y0, y1;
  uint32_t hist[256];
};
static PreviewWork g_work;
static uint8_t* g_scratch[2] = {nullptr, nullptr};  // je Kern ein Zeilenpuffer (intern)
static TaskHandle_t g_helper = nullptr;
static SemaphoreHandle_t g_helperDone = nullptr;
static constexpr int kSeamWarmup = 8;  // Vorlauf-Zeilen gegen eine sichtbare Naht

static void helperTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    memset(g_work.hist, 0, sizeof g_work.hist);
    img::previewRows(g_work.p, g_work.y0, g_work.y1, kSeamWarmup, g_scratch[1], g_work.hist,
                     emitRow, &g_work.v);
    xSemaphoreGive(g_helperDone);
  }
}

static void initPreview() {
  const size_t n = img::previewScratchSize(cfg::LCD_W);
  for (auto& sc : g_scratch) {
    sc = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!sc) sc = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
  }
  g_helperDone = xSemaphoreCreateBinary();
  // Priorität unter dem Drucker-Task (3): beim Drucken hat der Vorrang
  if (g_scratch[1] && g_helperDone)
    xTaskCreatePinnedToCore(helperTask, "preview", 4096, nullptr, 2, &g_helper, 0);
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

// Ein aufgenommenes Foto: Druckjob und (optional) Daten für die SD-Karte.
// Beim Auslöser wird es erst beim Loslassen abgeschickt – wer die Taste zum Ausschalten
// hält, bekommt keinen Druck.
struct Shot {
  printer::Job* job = nullptr;
  uint8_t* rgb = nullptr;  // Farbfoto für die SD-Karte
  int cw = 0, ch = 0;
  uint8_t* gray = nullptr;  // Kopie fürs Druckbild auf der SD-Karte
  int w = 0, h = 0;
  img::ProcParams proc;
  uint8_t turns = 0;  // Vierteldrehungen gegen den Uhrzeigersinn (Querformat)
};
static Shot g_pending;

static uint8_t sdTurns(Orient o) {
  return o == Orient::QuerLinks ? 1 : o == Orient::QuerRechts ? 3 : 0;
}

static void dropShot(Shot& sh) {
  if (sh.job) {
    free(sh.job->gray);
    delete sh.job;
  }
  free(sh.rgb);
  free(sh.gray);
  sh = Shot();
}

static void commitShot(Shot& sh) {
  if (!sh.job) return;
  // Foto (farbig) und Druckbild im Hintergrund auf die SD-Karte schreiben
  if (sh.rgb && !storage::queuePhoto(sh.rgb, sh.cw, sh.ch, sh.gray, sh.w, sh.h, sh.proc, sh.turns)) {
    free(sh.rgb);
    free(sh.gray);
  }
  ++g_shotCount;
  char msg[32];
  snprintf(msg, sizeof msg, "Foto %d  ->  Druck", g_shotCount);
  submitOrDrop(sh.job, msg);
  sh = Shot();
}

static bool captureFrom(camera_fb_t* fb, Shot& sh) {
  const Settings& s = settings::get();
  int w, h;
  uint8_t* gray = cam::captureGray(fb, s, w, h);
  if (!gray) {
    toast("Kein Speicher");
    return false;
  }
  uint8_t lo = 0, hi = 255;
  if (settings::look(s).autoLevel) img::findLevels(gray, (size_t)w * h, lo, hi);
  sh.proc = settings::procParams(s, lo, hi);
  sh.w = w;
  sh.h = h;
  sh.turns = sdTurns(s.orient);
  if (s.sdSave != SdSave::Off && storage::accepting()) {
    sh.rgb = cam::captureColor(fb, s, sh.cw, sh.ch);
    if (sh.rgb && s.sdSave == SdSave::Both) {
      sh.gray = (uint8_t*)heap_caps_malloc((size_t)w * h, MALLOC_CAP_SPIRAM);
      if (sh.gray) memcpy(sh.gray, gray, (size_t)w * h);
    }
  }
  sh.job = newJob(gray, w, h);
  sh.job->proc = sh.proc;
  return true;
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

// --------------------------------------------------------- Zeichenhilfen ----
// Layout: Die Ecken des Displays sind abgerundet (Radius ca. 36 px). Alles Bedienbare
// bleibt mindestens so weit vom Rand weg, dass es vollständig sichtbar ist.
static constexpr int TITLE_H = 46;

static constexpr int CB_R_ICON = 22;  // = Radius der runden Kamera-Knöpfe

static void pill(int x, int y, int w, int h, uint16_t c) { canvas.fillRoundRect(x, y, w, h, h / 2, c); }

static void roundButton(int cx, int cy, int r) {
  canvas.fillCircle(cx, cy, r, C_BAR);
  canvas.drawCircle(cx, cy, r, C_BAR2);
}

// dicke Pfeilspitze, dir = -1 links (‹), +1 rechts (›)
static void chevron(int cx, int cy, int dir, int size, uint16_t c) {
  for (int t = -2; t <= 1; ++t) {
    canvas.drawLine(cx - size / 2 * dir + t, cy - size, cx + size / 2 * dir + t, cy, c);
    canvas.drawLine(cx + size / 2 * dir + t, cy, cx - size / 2 * dir + t, cy + size, c);
  }
}

static void menuIcon(int cx, int cy, uint16_t c) {
  for (int i = -1; i <= 1; ++i) canvas.fillRoundRect(cx - 10, cy - 2 + i * 7, 20, 4, 2, c);
}

// Belichtungskorrektur: "+/−" mit Schrägstrich, bei Korrektur der Wert (orange)
static void evIcon(int cx, int cy, int ev) {
  if (!ev) {
    canvas.fillRect(cx - 11, cy - 7, 9, 3, C_TEXT);  // +
    canvas.fillRect(cx - 8, cy - 10, 3, 9, C_TEXT);
    canvas.fillRect(cx + 2, cy + 5, 9, 3, C_TEXT);  // −
    for (int t = 0; t < 2; ++t) canvas.drawLine(cx + 7 + t, cy - 11, cx - 7 + t, cy + 11, C_TEXT);
    return;
  }
  canvas.drawCircle(cx, cy, CB_R_ICON, C_ACCENT);
  canvas.drawCircle(cx, cy, CB_R_ICON - 1, C_ACCENT);
  canvas.setFont(F_MED);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(C_ACCENT);
  canvas.drawString(settings::exposureText(ev).c_str(), cx, cy + 1);
}

static void plusMinus(int cx, int cy, bool plus, uint16_t c) {
  canvas.fillRoundRect(cx - 14, cy - 3, 28, 6, 3, c);
  if (plus) canvas.fillRoundRect(cx - 3, cy - 14, 6, 28, 3, c);
}

static bool hitCircle(int x, int y, int cx, int cy, int r) {
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

// Kopfzeile: "‹ Zurück" als großer Knopf links, Titel rechts
static void drawTitle(const char* title) {
  canvas.fillRect(0, 0, cfg::LCD_W, TITLE_H, C_BG);
  canvas.drawFastHLine(18, TITLE_H - 1, cfg::LCD_W - 36, C_BAR2);
  pill(30, 9, 86, 30, C_BAR);
  chevron(45, 24, -1, 5, C_ACCENT);  // Die Schrift hat kein "‹" -> selbst zeichnen
  canvas.setFont(F_MED);
  canvas.setTextColor(C_ACCENT);
  canvas.setTextDatum(lgfx::textdatum_t::middle_left);
  canvas.drawString("Zurück", 55, 24);
  canvas.setTextColor(C_TEXT);
  canvas.setTextDatum(lgfx::textdatum_t::middle_right);
  canvas.drawString(title, cfg::LCD_W - 30, 24);
}
static bool titleBackHit(int x, int y) { return y < TITLE_H && x < 130; }

// --------------------------------------------------------------- Menü ----
enum class Kind : uint8_t { Header, Value, Toggle, Action };
struct MenuItem {
  Kind kind;
  const char* label;
  std::function<String()> value;     // Value/Toggle: Anzeige
  std::function<void(int)> change;   // Value: ±1; Toggle/Action: ausführen
  bool look = false;                 // gehört zum aktuellen Look
};

static std::vector<MenuItem> g_items;

template <typename T>
static void cycle(T& v, int dir, int count) {
  int i = ((int)v + dir + count) % count;
  v = (T)i;
}
static void clampAdd(int8_t& v, int d, int lo, int hi) { v = (int8_t)std::max(lo, std::min(hi, v + d)); }
static void clampAddU(uint8_t& v, int d, int lo, int hi) { v = (uint8_t)std::max(lo, std::min(hi, (int)v + d)); }
static String signedStr(int v) { return (v > 0 ? "+" : "") + String(v); }
static String onOff(bool b) { return b ? "An" : "Aus"; }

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

static void openMenu() {
  g_screen = Screen::Menu;
  g_menuScroll = 0;
  g_dirty = true;
  applyLightSetting();
}

// Ausschalten (Menü, Handy, AI-Taste lange halten). Kehrt nicht zurück.
static void shutdown() {
  dropShot(g_pending);
  settings::save();
  board::powerOff();
}

static MenuItem header(const char* t) { return {Kind::Header, t, nullptr, nullptr}; }
static MenuItem action(const char* t, std::function<void(int)> f) { return {Kind::Action, t, nullptr, f}; }

static void buildMenu() {
  g_items = {
      action("Am Handy einstellen", [](int) { openRemote(); }),

      header("LOOK"),
      {Kind::Value, "Look", [] { return String(LK().name); }, [](int d) { switchLook(d); }},
      {Kind::Value, "Raster", [] { return String(img::ditherName(LK().dither)); },
       [](int d) { cycle(LK().dither, d, (int)img::Dither::COUNT); }, true},
      {Kind::Value, "Helligkeit", [] { return signedStr(LK().brightness); },
       [](int d) { clampAdd(LK().brightness, d, -5, 5); }, true},
      {Kind::Value, "Kontrast", [] { return signedStr(LK().contrast); },
       [](int d) { clampAdd(LK().contrast, d, -5, 5); }, true},
      {Kind::Value, "Gamma", [] { return String(LK().gamma10 / 10.0f, 1); },
       [](int d) { clampAddU(LK().gamma10, d, 5, 25); }, true},
      {Kind::Value, "Schärfe", [] { return String(LK().sharpen); },
       [](int d) { clampAddU(LK().sharpen, d, 0, 3); }, true},
      {Kind::Toggle, "Auto-Kontrast", [] { return onOff(LK().autoLevel); },
       [](int) { LK().autoLevel = !LK().autoLevel; }, true},
      action("Look zurücksetzen", [](int) {
        // zweimal tippen, damit nichts aus Versehen verloren geht
        static uint32_t armedAt = 0;
        if (!armedAt || millis() - armedAt > 3000) {
          armedAt = millis();
          toast("Zum Zurücksetzen nochmal tippen");
          return;
        }
        armedAt = 0;
        settings::resetLook(S(), S().preset % kLooks);
        settings::markDirty();
        toast("%s zurückgesetzt", LK().name);
      }),

      header("BILD & DRUCK"),
      {Kind::Value, "Belichtung", [] { return settings::exposureText(S().exposure); },
       [](int d) { clampAdd(S().exposure, d, EV_MIN, EV_MAX); }},
      {Kind::Value, "Format", [] { return String(settings::formatName(S().format)); },
       [](int d) { cycle(S().format, d, (int)Format::COUNT); }},
      {Kind::Value, "Druckdichte", [] { return String(S().density); },
       [](int d) { clampAddU(S().density, d, 1, 5); }},
      {Kind::Value, "Drucktempo", [] { return String(settings::speedName(S().speed)); },
       [](int d) { cycle(S().speed, d, (int)Speed::COUNT); }},
      {Kind::Value, "Vorschub", [] { return String(S().feedRows) + " px"; },
       [](int d) { clampAddU(S().feedRows, d * 20, 0, 240); }},
      {Kind::Toggle, "Spiegeln", [] { return onOff(S().mirror); }, [](int) { S().mirror = !S().mirror; }},
      {Kind::Toggle, "Kopfüber", [] { return onOff(S().flip); }, [](int) { S().flip = !S().flip; }},

      header("KAMERA"),
      {Kind::Value, "Ausrichtung", [] { return String(settings::orientName(S().orient)); },
       [](int d) { cycle(S().orient, d, (int)Orient::COUNT); }},
      {Kind::Toggle, "Auslöseton", [] { return onOff(S().shutterSound); },
       [](int) { S().shutterSound = !S().shutterSound; }},
      {Kind::Value, "Licht", [] { return String(settings::lightName(S().light)); },
       [](int d) { cycle(S().light, d, (int)Light::COUNT); }},
      {Kind::Value, "Display", [] { return String(S().lcdLevel); },
       [](int d) {
         clampAddU(S().lcdLevel, d, 1, 10);
         board::setBacklight(S().lcdLevel);
       }},
      {Kind::Toggle, "Schnelle Vorschau", [] { return onOff(S().fastCam); },
       [](int) { S().fastCam = !S().fastCam; }},  // Kamera startet in serviceWeb() neu

      header("SD-KARTE"),
      {Kind::Value, "Speichern", [] { return String(settings::sdSaveName(S().sdSave)); },
       [](int d) { cycle(S().sdSave, d, (int)SdSave::COUNT); }},
      action("Karte prüfen", [](int) {
        storage::recheck();
        toast("SD-Karte wird gesucht");
      }),

      header("DRUCKER"),
      action("Testdruck", [](int) { testPrint(); }),
      action("Papier vorschieben", [](int) { feedPaper(); }),
      action("Letztes Bild nochmal", [](int) { printer::reprintLast(); toast("Nochmal"); }),
      action("Drucker suchen", [](int) {
        printer::startScan();
        g_screen = Screen::Printers;
      }),
      {Kind::Value, "Protokoll", [] { return String(settings::protoName(S().protocol)); },
       [](int d) { cycle(S().protocol, d, (int)ProtoChoice::COUNT); }},
      action("Drucker vergessen", [](int) { printer::forget(); }),

      header("SYSTEM"),
      action("Ausschalten", [](int) { shutdown(); }),
  };
}

static constexpr int ROW_H = 44;
static constexpr int HEAD_H = 28;
static constexpr int MENU_BOTTOM_PAD = 44;  // letzte Zeile über die runden Ecken scrollen

static int itemH(const MenuItem& it) { return it.kind == Kind::Header ? HEAD_H : ROW_H; }

static int menuContentH() {
  int h = 0;
  for (const MenuItem& it : g_items) h += itemH(it);
  return h + MENU_BOTTOM_PAD;
}

static int menuMaxScroll() { return std::max(0, menuContentH() - (cfg::LCD_H - TITLE_H)); }

static void drawMenu() {
  canvas.fillScreen(C_BG);
  int y = TITLE_H + 4 - g_menuScroll;
  for (const MenuItem& it : g_items) {
    const int h = itemH(it);
    if (y + h > TITLE_H && y < cfg::LCD_H) {
      if (it.kind == Kind::Header) {
        canvas.setFont(F_SMALL);
        canvas.setTextColor(C_DIM);
        canvas.setTextDatum(lgfx::textdatum_t::bottom_left);
        canvas.drawString(it.label, 24, y + h - 5);
      } else {
        canvas.fillRoundRect(14, y + 3, cfg::LCD_W - 28, h - 6, 10, C_BAR);
        canvas.setFont(F_MED);
        canvas.setTextDatum(lgfx::textdatum_t::middle_left);
        canvas.setTextColor(it.kind == Kind::Action ? C_ACCENT : C_TEXT);
        canvas.drawString(it.label, 26, y + h / 2);
        if (it.value) {
          canvas.setTextDatum(lgfx::textdatum_t::middle_right);
          canvas.setTextColor(it.kind == Kind::Toggle && it.value() == "Aus" ? C_DIM : C_ACCENT);
          canvas.drawString(it.value().c_str(), cfg::LCD_W - 26, y + h / 2);
        } else {
          chevron(cfg::LCD_W - 32, y + h / 2, +1, 5, C_DIM);
        }
      }
    }
    y += h;
  }
  drawTitle("Menü");
}

static void menuTap(int x, int y) {
  if (titleBackHit(x, y)) {
    goCamera();
    return;
  }
  if (y < TITLE_H) return;
  int top = TITLE_H + 4 - g_menuScroll;
  for (size_t i = 0; i < g_items.size(); ++i) {
    MenuItem& it = g_items[i];
    const int h = itemH(it);
    if (y >= top && y < top + h) {
      switch (it.kind) {
        case Kind::Header: break;
        case Kind::Action: it.change(0); break;
        case Kind::Toggle:
          it.change(0);
          settings::markDirty();
          break;
        case Kind::Value:
          g_editIdx = (int)i;
          g_screen = Screen::Edit;
          break;
      }
      g_dirty = true;
      return;
    }
    top += h;
  }
}

// ------------------------------------------------- Wert ändern (− / +) ----
static constexpr int EDIT_BTN_Y = 150, EDIT_BTN_H = 64;
static constexpr int EDIT_DONE_Y = 234;

static void drawEdit() {
  canvas.fillScreen(C_BG);
  if (g_editIdx < 0 || g_editIdx >= (int)g_items.size()) return;
  const MenuItem& it = g_items[g_editIdx];
  const int cx = cfg::LCD_W / 2;
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  // Wert groß
  canvas.setFont(F_BIG);
  canvas.setTextColor(C_ACCENT);
  canvas.drawString(it.value().c_str(), cx, 92);
  if (it.look) {
    canvas.setFont(F_SMALL);
    canvas.setTextColor(C_DIM);
    char line[40];
    snprintf(line, sizeof line, "im Look \"%s\"", LK().name);
    canvas.drawString(line, cx, 122);
  }
  // − und +
  canvas.fillRoundRect(24, EDIT_BTN_Y, 92, EDIT_BTN_H, 14, C_BAR);
  canvas.fillRoundRect(124, EDIT_BTN_Y, 92, EDIT_BTN_H, 14, C_BAR);
  plusMinus(70, EDIT_BTN_Y + EDIT_BTN_H / 2, false, C_TEXT);
  plusMinus(170, EDIT_BTN_Y + EDIT_BTN_H / 2, true, C_TEXT);
  // Fertig
  pill(60, EDIT_DONE_Y, 120, 34, C_ACCENT);
  canvas.setFont(F_MED);
  canvas.setTextColor(C_BG);
  canvas.drawString("Fertig", cx, EDIT_DONE_Y + 17);
  drawTitle(it.label);
}

static void editTap(int x, int y) {
  if (titleBackHit(x, y) || (y >= EDIT_DONE_Y - 6 && x > 40 && x < 200)) {
    g_screen = Screen::Menu;
    settings::markDirty();
    g_dirty = true;
    return;
  }
  if (g_editIdx < 0 || g_editIdx >= (int)g_items.size()) return;
  if (y >= EDIT_BTN_Y - 10 && y < EDIT_BTN_Y + EDIT_BTN_H + 10) {
    g_items[g_editIdx].change(x < cfg::LCD_W / 2 ? -1 : +1);
    settings::markDirty();
    g_dirty = true;
  }
}

// ------------------------------------------------------- Druckerauswahl ----
static printer::Found g_found[16];
static int g_foundN = 0;
static constexpr int PR_TOP = TITLE_H + 26, PR_ROW = 42, PR_ROWS = 4;
static constexpr int PR_BTN_Y = 238;

static void drawPrinters() {
  canvas.fillScreen(C_BG);
  const bool running = printer::scanRunning();
  g_foundN = printer::scanResults(g_found, 16);
  canvas.setFont(F_SMALL);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(C_DIM);
  canvas.drawString(running ? "Suche läuft ... (5 s)" : "Antippen zum Verbinden", cfg::LCD_W / 2,
                    TITLE_H + 13);
  for (int i = 0; i < g_foundN && i < PR_ROWS; ++i) {
    const int y = PR_TOP + i * PR_ROW;
    const printer::Found& f = g_found[i];
    canvas.fillRoundRect(14, y, cfg::LCD_W - 28, PR_ROW - 6, 10, C_BAR);
    canvas.setFont(F_MED);
    canvas.setTextDatum(lgfx::textdatum_t::middle_left);
    canvas.setTextColor(f.likely ? C_TEXT : C_DIM);
    canvas.drawString(f.name[0] ? f.name : f.addr, 26, y + (PR_ROW - 6) / 2);
    canvas.setFont(F_SMALL);
    canvas.setTextDatum(lgfx::textdatum_t::middle_right);
    canvas.setTextColor(f.likely ? C_OK : C_DIM);
    char sub[16];
    snprintf(sub, sizeof sub, "%s%d", f.likely ? "✓ " : "", f.rssi);
    canvas.drawString(sub, cfg::LCD_W - 26, y + (PR_ROW - 6) / 2);
  }
  if (!running && g_foundN == 0) {
    canvas.setFont(F_MED);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.setTextColor(C_TEXT);
    canvas.drawString("Nichts gefunden.", cfg::LCD_W / 2, 130);
    canvas.setFont(F_SMALL);
    canvas.setTextColor(C_DIM);
    canvas.drawString("Drucker an? Fun-Print-App zu?", cfg::LCD_W / 2, 154);
  }
  pill(50, PR_BTN_Y, 140, 34, running ? C_BAR : C_ACCENT);
  canvas.setFont(F_MED);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(running ? C_DIM : C_BG);
  canvas.drawString("Neu suchen", cfg::LCD_W / 2, PR_BTN_Y + 17);
  drawTitle("Drucker");
}

static void printersTap(int x, int y) {
  if (titleBackHit(x, y)) {
    openMenu();
    return;
  }
  if (y >= PR_BTN_Y - 6) {
    if (!printer::scanRunning()) printer::startScan();
    return;
  }
  const int idx = (y - PR_TOP) / PR_ROW;
  if (y >= PR_TOP && idx < g_foundN && idx < PR_ROWS) {
    printer::choose(g_found[idx]);
    toast("Verbinde mit %s", g_found[idx].name);
    goCamera();
  }
}

// ------------------------------------------------------ Handy-Verbindung ----
static constexpr int RM_BTN_Y = 238, RM_BTN_H = 34;

static void drawRemote() {
  canvas.fillScreen(C_BG);
  canvas.setTextDatum(lgfx::textdatum_t::top_center);
  const int cx = cfg::LCD_W / 2;
  if (!web::active()) {
    canvas.setFont(F_MED);
    canvas.setTextColor(web::failed() ? C_ERR : C_DIM);
    canvas.drawString(web::failed() ? "WLAN-Start fehlgeschlagen" : "WLAN startet ...", cx, 120);
  } else {
    // Schritt 1: WLAN-QR (Handy-Kamera verbindet direkt). Schritt 2: Adresse der Seite.
    const bool joined = web::clients() > 0;
    char qr[96];
    if (joined) snprintf(qr, sizeof qr, "%s", web::url());
    else snprintf(qr, sizeof qr, "WIFI:T:WPA;S:%s;P:%s;;", web::ssid(), web::password());
    const int Q = 150;
    canvas.qrcode(qr, (cfg::LCD_W - Q) / 2, TITLE_H + 2, Q, 1, true);
    const int y = TITLE_H + Q + 6;
    canvas.setFont(F_SMALL);
    canvas.setTextColor(C_TEXT);
    if (!joined) {
      canvas.drawString("1. WLAN: mit Handy-Kamera scannen", cx, y);
      canvas.setTextColor(C_DIM);
      char line[64];
      snprintf(line, sizeof line, "%s · %s", web::ssid(), web::password());
      canvas.drawString(line, cx, y + 15);
    } else {
      canvas.drawString("2. Jetzt diesen Code scannen", cx, y);
      canvas.setTextColor(C_DIM);
      canvas.drawString("http://192.168.4.1", cx, y + 15);
    }
  }
  // Zur Kamera | WLAN aus
  pill(36, RM_BTN_Y, 82, RM_BTN_H, C_BAR);
  pill(122, RM_BTN_Y, 82, RM_BTN_H, C_BAR);
  canvas.setFont(F_MED);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("Kamera", 77, RM_BTN_Y + RM_BTN_H / 2);
  canvas.drawString("WLAN aus", 163, RM_BTN_Y + RM_BTN_H / 2);
  drawTitle("Handy");
}

static void remoteTap(int x, int y) {
  if (titleBackHit(x, y)) {
    openMenu();
    return;
  }
  if (y >= RM_BTN_Y - 8) {
    if (x < cfg::LCD_W / 2) {
      goCamera();  // WLAN bleibt an
    } else {
      web::stop();
      toast("WLAN aus");
      openMenu();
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
      case web::Cmd::PowerOff: shutdown(); break;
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
  // Meldungen der SD-Karte (voll, Schreibfehler) als Hinweis
  static uint32_t lastSdMsg = 0;
  uint32_t sdAt = 0;
  const char* sdMsg = storage::message(sdAt);
  if (sdAt != lastSdMsg) {
    lastSdMsg = sdAt;
    if (sdMsg[0]) toast("%s", sdMsg);
  }
  // Kameratakt geändert (Menü oder Handy): Kamera neu starten. Hier wird gerade kein
  // Kamerabild gehalten.
  static bool lastFast = settings::get().fastCam;
  if (settings::get().fastCam != lastFast) {
    lastFast = settings::get().fastCam;
    g_cameraOk = cam::restart(lastFast);
    toast(g_cameraOk ? (lastFast ? "Kamera: 20 MHz" : "Kamera: 10 MHz") : "Kamera-Fehler");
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
// Bedienelemente (eingeblendet):
//      [☰]        ● MX06        [±]     ± = Belichtungskorrektur
//
//                Vollbild
//
//      [‹]     ••• Natürlich     [›]
//
// Querformat: Kamera und Display drehen sich gemeinsam, das Sucherbild stimmt also
// immer. Gedreht werden nur Bedienelemente, Hinweise und die Touch-Koordinaten
// (Rotation des Canvas gilt nur fürs Zeichnen, nicht für pushSprite).
static int VW() { return canvas.width(); }  // Größe der (evtl. gedrehten) Ansicht
static int VH() { return canvas.height(); }

static uint8_t viewRotation() {
  switch (settings::get().orient) {
    case Orient::QuerLinks: return 1;   // Oberkante der Ansicht = rechter Displayrand
    case Orient::QuerRechts: return 3;  // Oberkante der Ansicht = linker Displayrand
    default: return 0;
  }
}

// Touch (Display hochkant) -> Koordinaten der Ansicht
static void toView(int& x, int& y) {
  const int px = x, py = y;
  switch (viewRotation()) {
    case 1:
      x = py;
      y = cfg::LCD_W - 1 - px;
      break;
    case 3:
      x = cfg::LCD_H - 1 - py;
      y = px;
      break;
    default: break;
  }
}

static constexpr int CB_R = CB_R_ICON;  // Radius der runden Knöpfe
static constexpr int CB_L = 46, CB_TOP = 40;
static constexpr int CB_HIT = 32;  // großzügige Touch-Fläche
static int cbRX() { return VW() - 46; }
static int cbBot() { return VH() - 40; }

static constexpr uint32_t EV_SHOW_MS = 4000;  // Leiste blendet sich danach aus
static constexpr int EV_H = 44;
static int evBarW() { return std::min(VW() - 32, 216); }
static int evBarX() { return (VW() - evBarW()) / 2; }
static int evBarY() { return CB_TOP + CB_R + 12; }

static void changeExposure(int d) {
  clampAdd(S().exposure, d, EV_MIN, EV_MAX);
  settings::markDirty();
  g_evOpen = true;
  g_evAt = millis();
}

// Taste lange halten = ausschalten
static constexpr uint32_t HOLD_HINT_MS = 600;  // ab hier Hinweis; das Foto wird verworfen

// Akku des Druckers: Füllstand (wenn bekannt), rot bei "Akku schwach". 16 x 9 Pixel.
static constexpr int BAT_W = 16;
static bool hasBattery(const printer::Status& st) { return st.battery >= 0 || st.batteryLow; }
static void batteryIcon(int x, int cy, const printer::Status& st) {
  const uint16_t col = st.batteryLow ? C_ERR : C_TEXT;
  const int y = cy - 4;
  canvas.drawRect(x, y, BAT_W - 2, 9, col);
  canvas.fillRect(x + BAT_W - 2, y + 3, 2, 3, col);
  int fill = 0;
  if (st.battery >= 0) fill = (BAT_W - 6) * std::min(100, st.battery) / 100;
  else if (st.batteryLow) fill = 2;
  if (fill > 0) canvas.fillRect(x + 2, y + 2, std::max(1, fill), 5, col);
}

static void drawControls() {
  const printer::Status st = printer::status();
  const Settings& s = settings::get();

  // oben: Menü, Status, Belichtung
  roundButton(CB_L, CB_TOP, CB_R);
  menuIcon(CB_L, CB_TOP, web::active() ? C_ACCENT : C_TEXT);
  roundButton(cbRX(), CB_TOP, CB_R);
  evIcon(cbRX(), CB_TOP, s.exposure);

  uint16_t dot = C_WARN;
  char txt[32];
  switch (st.state) {
    case printer::State::Ready:
      dot = C_OK;
      snprintf(txt, sizeof txt, "%s", st.name);
      break;
    case printer::State::Printing:
      dot = C_BLUE;
      snprintf(txt, sizeof txt, "%d%%", std::max(0, st.progress));
      break;
    case printer::State::Connecting: snprintf(txt, sizeof txt, "Verbinde"); break;
    default: snprintf(txt, sizeof txt, "Suche"); break;
  }
  canvas.setFont(F_SMALL);
  const int qw = st.queued > 0 ? 18 : 0;  // Warteschlange als kleine Zahl im Kreis
  const bool bat = st.state == printer::State::Ready && hasBattery(st);
  const int bw = bat ? BAT_W + 8 : 0;
  const int sw = std::min(VW() - 140, (int)canvas.textWidth(txt) + 26 + qw + bw);
  const int sx = (VW() - sw) / 2;
  pill(sx, 8, sw, 24, C_BAR);
  canvas.fillCircle(sx + 12, 20, 4, dot);
  canvas.setClipRect(sx + 20, 8, sw - 24 - qw - bw, 24);
  canvas.setTextDatum(lgfx::textdatum_t::middle_left);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(txt, sx + 21, 20);
  canvas.clearClipRect();
  if (bat) batteryIcon(sx + sw - 8 - qw - BAT_W, 20, st);
  if (qw) {
    canvas.fillCircle(sx + sw - 14, 20, 8, C_BLUE);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.drawString(String(std::min<int>(st.queued, 9)).c_str(), sx + sw - 14, 20);
  }

  // unten: Look wechseln
  const int bot = cbBot(), rx = cbRX();
  roundButton(CB_L, bot, CB_R);
  chevron(CB_L - 2, bot, -1, 8, C_ACCENT);
  roundButton(rx, bot, CB_R);
  chevron(rx + 2, bot, +1, 8, C_ACCENT);

  const int lx = CB_L + CB_R + 6, lw = rx - CB_R - 6 - lx;  // Platz zwischen den Pfeilen
  pill(lx, bot - 19, lw, 38, C_BAR);
  for (int i = 0; i < kLooks; ++i)
    canvas.fillCircle(VW() / 2 - 8 + i * 8, bot - 9, 2, i == s.preset % kLooks ? C_ACCENT : C_DIM);
  canvas.setFont(F_MED);
  canvas.setClipRect(lx + 6, bot - 19, lw - 12, 38);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(C_TEXT);
  canvas.drawString(settings::look(s).name, VW() / 2, bot + 7);
  canvas.clearClipRect();
}

// Leiste unter dem ±-Knopf:  ( − )   Belichtung +0.5   ( + )
//                                    ' ' ' ' | ' ' ' '
static void drawEvBar() {
  const int ev = settings::get().exposure;
  const int w = evBarW(), x = evBarX(), y = evBarY(), cy = y + EV_H / 2;
  pill(x, y, w, EV_H, C_BAR);
  canvas.drawRoundRect(x, y, w, EV_H, EV_H / 2, C_BAR2);
  const int bl = x + EV_H / 2, br = x + w - EV_H / 2, br2 = EV_H / 2 - 5;
  canvas.fillCircle(bl, cy, br2, C_BAR2);
  canvas.fillCircle(br, cy, br2, C_BAR2);
  const uint16_t cm = ev > EV_MIN ? C_TEXT : C_DIM, cp = ev < EV_MAX ? C_TEXT : C_DIM;
  canvas.fillRoundRect(bl - 8, cy - 2, 16, 4, 2, cm);
  canvas.fillRoundRect(br - 8, cy - 2, 16, 4, 2, cp);
  canvas.fillRoundRect(br - 2, cy - 8, 4, 16, 2, cp);
  // Wert
  const int mx = x + w / 2;
  canvas.setFont(F_SMALL);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(ev ? C_ACCENT : C_TEXT);
  canvas.drawString(("Belichtung " + settings::exposureText(ev)).c_str(), mx, cy - 7);
  // Skala
  const int step = std::min(12, (w - 2 * EV_H - 8) / (EV_MAX - EV_MIN));
  for (int i = EV_MIN; i <= EV_MAX; ++i) {
    const int tx = mx + i * step;
    const int th = i == 0 ? 7 : (i % 2 ? 3 : 5);
    canvas.fillRect(tx, cy + 13 - th, 1 + (i == 0), th, C_DIM);
  }
  canvas.fillCircle(mx + ev * step, cy + 12, 3, C_ACCENT);
}

// Antippen in der Leiste: − / + / Mitte = zurück auf 0. false = nicht getroffen.
static bool evBarTap(int x, int y) {
  const int w = evBarW(), bx = evBarX(), by = evBarY();
  if (y < by - 6 || y > by + EV_H + 6 || x < bx - 6 || x > bx + w + 6) return false;
  if (x < bx + EV_H + 6) changeExposure(-1);
  else if (x > bx + w - EV_H - 6) changeExposure(+1);
  else {
    S().exposure = 0;
    changeExposure(0);
  }
  return true;
}

// Taste wird gehalten: "Ausschalten" mit Fortschritt
static void drawPowerHold() {
  if (!g_btnLast || !g_btnArmed) return;
  const uint32_t held = millis() - g_btnDownAt;
  if (held < HOLD_HINT_MS) return;
  const float f = std::min(1.0f, (float)(held - HOLD_HINT_MS) / (cfg::POWER_OFF_HOLD_MS - HOLD_HINT_MS));
  const int w = 176, h = 70, x = (VW() - w) / 2, y = (VH() - h) / 2;
  canvas.fillRoundRect(x, y, w, h, 16, C_BAR);
  canvas.drawRoundRect(x, y, w, h, 16, C_BAR2);
  canvas.setFont(F_MED);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.setTextColor(C_TEXT);
  canvas.drawString("Ausschalten …", VW() / 2, y + 22);
  canvas.fillRoundRect(x + 20, y + 44, w - 40, 8, 4, C_BAR2);
  canvas.fillRoundRect(x + 20, y + 44, std::max(8, (int)((w - 40) * f)), 8, 4, C_ERR);
}

static void drawToast() {
  // Look-Wechsel: groß in der Mitte
  if (millis() - g_lookToastAt < 900) {
    const Look& l = settings::look(settings::get());
    canvas.setFont(F_BIG);
    const int w = std::min(VW() - 30, (int)canvas.textWidth(l.name) + 40);
    const int y = VH() / 2 - 26;
    canvas.fillRoundRect((VW() - w) / 2, y, w, 52, 14, C_BAR);
    canvas.setTextColor(C_ACCENT);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.drawString(l.name, VW() / 2, y + 26);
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
  canvas.setFont(F_MED);
  if (canvas.textWidth(msg) > VW() - 64) canvas.setFont(F_SMALL);  // lange Meldung
  const int w = std::min(VW() - 40, (int)canvas.textWidth(msg) + 24);
  const int y = VH() - 100;
  canvas.fillRoundRect((VW() - w) / 2, y, w, 30, 15, C_BAR);
  canvas.setTextColor(C_TEXT);
  canvas.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas.drawString(msg, VW() / 2, y + 15);
}

// Zeitmessung der Vorschau (Mittelwerte im seriellen Monitor alle 5 s)
static uint32_t g_tWait, g_tProc, g_tPush, g_tN;

static void renderCameraFrame(camera_fb_t* fb) {
  const Settings& s = settings::get();
  if (!fb) {
    canvas.fillScreen(C_BG);
    canvas.setFont(F_MED);
    canvas.setTextColor(C_ERR);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.drawString(g_cameraOk ? "Kein Kamerabild" : "Kamera-Fehler", cfg::LCD_W / 2,
                      cfg::LCD_H / 2);
    return;
  }
  const uint32_t t = micros();
  const View v = viewFor(s.format, fb->width, fb->height);
  if (v.w < cfg::LCD_W || v.h < cfg::LCD_H) canvas.fillScreen(C_BG);  // Rand sichtbar

  // Tonwert mit den Auto-Levels der letzten Bilder (geglättet, kein Flackern)
  img::ProcParams pp = settings::procParams(s, (uint8_t)g_lo, (uint8_t)g_hi);
  uint8_t lut[256];
  img::buildLut(pp.tone, lut);
  const uint8_t sharp = pp.sharpen ? (uint8_t)std::max(1, pp.sharpen - 1) : 0;  // Vorschau ist kleiner
  const img::PreviewParams p{fb->buf, (int)fb->width, (int)fb->height, v.src, v.w, v.h,
                             s.mirror, s.flip, lut, sharp, pp.dither};

  // Untere Hälfte auf Core 0, obere hier; ohne Helfer alles hier
  uint32_t hist[256] = {0};
  const bool split = g_helper && g_scratch[0];
  const int mid = split ? v.h / 2 : v.h;
  if (split) {
    g_work.p = p;
    g_work.v = v;
    g_work.y0 = mid;
    g_work.y1 = v.h;
    xTaskNotifyGive(g_helper);
  }
  uint8_t* sc = g_scratch[0] ? g_scratch[0] : g_scratch[1];
  if (sc) img::previewRows(p, 0, mid, 0, sc, hist, emitRow, (void*)&v);
  if (split) {
    xSemaphoreTake(g_helperDone, portMAX_DELAY);
    for (int i = 0; i < 256; ++i) hist[i] += g_work.hist[i];
  }
  uint8_t lo, hi;
  img::levelsFromHist(hist, (size_t)v.w * v.h, lo, hi);
  g_lo = g_lo * 0.7f + lo * 0.3f;
  g_hi = g_hi * 0.7f + hi * 0.3f;
  g_tProc += micros() - t;
}

static void shoot(camera_fb_t*& fb) {
  const Settings& s = settings::get();
  if (s.light == Light::Flash) {
    cam::release(fb);
    board::setLight(true);
    delay(220);                 // Belichtung anpassen lassen
    cam::release(cam::grab());  // altes Bild verwerfen
    fb = cam::grab();
    board::setLight(false);
  }
  if (s.shutterSound) {
    board::setSpeaker(true);  // wird in loop() wieder stumm geschaltet
    g_speakerOn = true;
    sound::shutter();
  }
  Shot sh;
  if (fb && captureFrom(fb, sh)) {
    // Taste noch gedrückt: erst beim Loslassen drucken (langes Halten = Ausschalten)
    if (g_shotFromButton && g_btnLast) {
      dropShot(g_pending);
      g_pending = sh;
    } else {
      commitShot(sh);
    }
  }
  g_shotFromButton = false;
  g_freezeUntil = millis() + 350;
  g_flashUntil = millis() + 90;
}

static void cameraTap(int x, int y) {
  const int rx = cbRX(), bot = cbBot();
  if (g_evOpen) {  // Belichtungs-Leiste offen: bedienen oder (daneben) schließen
    if (evBarTap(x, y)) return;
    if (!(g_controls && hitCircle(x, y, rx, CB_TOP, CB_HIT))) {
      g_evOpen = false;
      return;
    }
  }
  if (!g_controls) {  // ausgeblendet: jeder Tipp blendet ein
    g_controls = true;
    return;
  }
  if (hitCircle(x, y, CB_L, CB_TOP, CB_HIT)) {
    openMenu();
  } else if (hitCircle(x, y, rx, CB_TOP, CB_HIT)) {
    g_evOpen = !g_evOpen;
    g_evAt = millis();
  } else if (hitCircle(x, y, CB_L, bot, CB_HIT)) {
    switchLook(-1);
  } else if (hitCircle(x, y, rx, bot, CB_HIT)) {
    switchLook(+1);
  } else if (y > bot - 26 && x > CB_L + CB_R && x < rx - CB_R) {
    switchLook(+1);  // Look-Anzeige
  } else if (y < 36 && x > 70 && x < VW() - 70) {
    g_screen = Screen::Printers;  // Status antippen -> Drucker
    printer::startScan();
    applyLightSetting();
  } else {
    g_controls = false;  // freie Fläche: ausblenden
  }
}

static void cameraSwipe(int dx, int dy) {
  if (abs(dx) > abs(dy)) {
    switchLook(dx < 0 ? 1 : -1);
  } else {
    changeExposure(dy < 0 ? 1 : -1);  // hoch = heller
  }
}

// ------------------------------------------------------------ Eingaben ----
static void handleInput() {
  // Hardware-Auslöser (GPIO0): nimmt sofort beim Drücken auf, gedruckt und gespeichert
  // wird beim Loslassen. Lange halten = ausschalten (das Foto wird dann verworfen).
  const bool btn = board::shutterDown();
  if (btn != g_btnLast && millis() - g_btnChange > 40) {
    g_btnChange = millis();
    g_btnLast = btn;
    if (btn && g_btnArmed) {
      g_btnDownAt = millis();
      if (g_screen != Screen::Camera) goCamera();
      g_shootRequest = true;
      g_shotFromButton = true;
    } else if (!btn) {
      if (!g_btnArmed) {
        g_btnArmed = true;  // Einschalt-Druck ist vorbei
      } else if (millis() - g_btnDownAt < HOLD_HINT_MS) {
        commitShot(g_pending);
      } else if (g_pending.job) {
        dropShot(g_pending);
        toast("Foto verworfen");
      }
    }
  }
  if (g_btnLast && g_btnArmed && millis() - g_btnDownAt >= cfg::POWER_OFF_HOLD_MS) shutdown();

  int x, y;
  const bool down = board::readTouch(x, y);
  if (down && !g_touchDown) {
    g_touchDown = true;
    g_dragging = false;
    g_tx0 = g_tx = x;
    g_ty0 = g_ty = y;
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
    if (g_screen == Screen::Camera) {  // Kamera-Ansicht kann gedreht sein (Querformat)
      int x0 = g_tx0, y0 = g_ty0, x1 = g_tx, y1 = g_ty;
      toView(x0, y0);
      toView(x1, y1);
      if (!g_dragging) cameraTap(x0, y0);
      else if (abs(dx) > 30 || abs(dy) > 30) cameraSwipe(x1 - x0, y1 - y0);
      applyLightSetting();
    } else if (!g_dragging) {
      switch (g_screen) {
        case Screen::Menu: menuTap(g_tx0, g_ty0); break;
        case Screen::Edit: editTap(g_tx0, g_ty0); break;
        case Screen::Printers: printersTap(g_tx0, g_ty0); break;
        case Screen::Remote: remoteTap(g_tx0, g_ty0); break;
        default: break;
      }
      applyLightSetting();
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
  C_BAR2 = rgb(70, 72, 80);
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
  initPreview();
  buildMenu();
  // Taste beim Start gedrückt (= Einschalten aus dem Tiefschlaf): erst nach dem
  // Loslassen wieder als Auslöser werten
  g_btnLast = board::shutterDown();
  g_btnArmed = !g_btnLast;
  g_btnChange = millis();
  applyLightSetting();
}

void loop() {
  handleInput();
  serviceWeb();

  if (g_screen == Screen::Camera) {
    uint32_t t0 = micros();
    camera_fb_t* fb = g_cameraOk ? cam::grab() : nullptr;
    g_tWait += micros() - t0;
    const bool frozen = millis() < g_freezeUntil;
    if (g_shootRequest && fb) {
      g_shootRequest = false;
      shoot(fb);
    } else if (g_shootRequest && !g_cameraOk) {
      g_shootRequest = false;
      g_shotFromButton = false;
      toast("Keine Kamera");
    }
    if (!frozen) renderCameraFrame(fb);
    cam::release(fb);

    canvas.setRotation(viewRotation());  // nur Overlay; das Sucherbild steht schon richtig
    if (millis() < g_flashUntil) canvas.fillScreen(C_PAPER);
    if (g_evOpen && millis() - g_evAt > EV_SHOW_MS) g_evOpen = false;
    if (g_controls) drawControls();
    if (g_evOpen) drawEvBar();
    drawToast();
    drawPowerHold();
    canvas.setRotation(0);
    t0 = micros();
    pushCanvas();
    g_tPush += micros() - t0;
    ++g_tN;

    ++g_fpsFrames;
    if (millis() - g_fpsT0 > 5000) {
      g_fps = g_fpsFrames / 5;
      g_fpsFrames = 0;
      g_fpsT0 = millis();
      Serial.printf("[ui] %d fps, Chip %.0f °C, PSRAM frei %u KB, intern %u KB\n", g_fps,
                    temperatureRead(),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
      if (g_tN) {  // wo die Zeit pro Bild bleibt (ms)
        const float n = g_tN * 1000.0f;
        Serial.printf("[ui] pro Bild: Kamera warten %.1f | Bild berechnen %.1f | Display %.1f ms "
                      "(%s, %d MHz)\n",
                      g_tWait / n, g_tProc / n, g_tPush / n,
                      g_helper ? "2 Kerne" : "1 Kern", settings::get().fastCam ? 20 : 10);
        g_tWait = g_tProc = g_tPush = g_tN = 0;
      }
    }
  } else {
    // Menüs: nur neu zeichnen, wenn nötig (Druckerliste/QR regelmäßig)
    static uint32_t lastDraw = 0;
    const uint32_t every = g_screen == Screen::Printers ? 300
                           : g_screen == Screen::Remote ? 400
                           : web::active()              ? 600  // Änderungen vom Handy zeigen
                                                        : 0;
    if (g_dirty || (every && millis() - lastDraw > every) || millis() - g_toastAt < 1700 ||
        millis() - g_lookToastAt < 1000) {
      g_dirty = false;
      lastDraw = millis();
      switch (g_screen) {
        case Screen::Menu: drawMenu(); break;
        case Screen::Edit: drawEdit(); break;
        case Screen::Remote: drawRemote(); break;
        default: drawPrinters(); break;
      }
      drawToast();
      pushCanvas();
    }
    delay(15);
  }

  // Verstärker nach dem Auslöseton wieder stumm (I2C nur aus diesem Task)
  if (g_speakerOn && !sound::busy()) {
    board::setSpeaker(false);
    g_speakerOn = false;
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
