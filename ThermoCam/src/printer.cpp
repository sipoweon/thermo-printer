#include "printer.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/queue.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <string>

#include "config.h"
#include "settings.h"

namespace printer {

// ------------------------------------------------------------- Zustand ----
static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
static Status g_status;

static QueueHandle_t g_jobs = nullptr;
struct Note {
  uint16_t len;
  uint8_t d[200];
};
static QueueHandle_t g_notes = nullptr;

static NimBLEClient* g_client = nullptr;
static NimBLERemoteCharacteristic* g_tx = nullptr;    // AE01: Befehle
static NimBLERemoteCharacteristic* g_rx = nullptr;    // AE02: Antworten
static NimBLERemoteCharacteristic* g_bulk = nullptr;  // AE03: Bilddaten (V5X)
static volatile bool g_connected = false;
static volatile bool g_paused = false;
static tp::Family g_family = tp::Family::Unknown;

// Befehle aus der UI
static volatile bool g_cmdScan = false, g_scanRunning = false, g_cmdForget = false,
                     g_cmdChoose = false;
static volatile bool g_cmdShutdown = false, g_down = false;
static std::atomic<int> g_cmdReprint{0};
static Found g_chosen;
static Found g_found[16];
static int g_foundCount = 0;

static Job* g_last = nullptr;  // letztes Bild (Original-Graustufen) für "nochmal"

// Rückmeldungen des Druckers
static volatile bool g_seenV5G = false, g_seenV5X = false;
static const char* g_printerError = nullptr;
// V5X
static volatile bool g_a9Seen = false;
static volatile int g_a9Status = -1;
static uint32_t g_lastA1At = 0;
static int g_taskState = -1;
static bool g_headGaoya = true;
static int g_lastV5xDensity = -1;
static volatile bool g_tiny = false;  // verbundener Drucker aus der Familie "tiny"
static uint32_t g_pollAt = 0;

// --------------------------------------------------------------- Helfer ----
static void setState(State s) {
  portENTER_CRITICAL(&g_mux);
  g_status.state = s;
  if (s != State::Printing) g_status.progress = -1;
  portEXIT_CRITICAL(&g_mux);
}

static void setProgress(int p) {
  portENTER_CRITICAL(&g_mux);
  g_status.progress = p;
  portEXIT_CRITICAL(&g_mux);
}

static void message(const char* fmt, ...) {
  char buf[48];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  Serial.printf("[printer] %s\n", buf);
  portENTER_CRITICAL(&g_mux);
  strncpy(g_status.message, buf, sizeof g_status.message - 1);
  g_status.messageAt = millis();
  portEXIT_CRITICAL(&g_mux);
}

static std::string upper(const std::string& s) {
  std::string u = s;
  for (auto& c : u) c = (char)toupper((unsigned char)c);
  return u;
}

// Familie "tiny" laut TiMini-Print (App "Tiny Print", z. B. SC03h, X6h, GB03): gleicher
// Paketrahmen und gleiche Bildzeilen wie V5G, die Hitze regelt der Drucker selbst. Der
// Bluetooth-Name trägt oft noch eine Kennung dahinter ("SC03h-429D").
static bool isTinyName(const std::string& name) {
  static const char* kPrefixes[] = {"SC03", "SC04", "SC05", "FC02",  "X2H",   "X5H",  "X6H",
                                    "X7H",  "X100", "X101H", "X103H", "GB01", "GB02", "GB03",
                                    "GB04", "GB05", "GB06", "GT01",  "GT02",  "GT03", "GT04",
                                    "LY0",  "DY03", "LGM01", "PT001", "WQ02",  "AN01"};
  const std::string u = upper(name);
  for (const char* p : kPrefixes)
    if (u.rfind(p, 0) == 0) return true;
  return false;
}

// Namen, unter denen "Fun Print"/"iPrint"-kompatible Drucker auftauchen
// (Liste nach TiMini-Print).
static bool looksLikePrinter(const std::string& name) {
  static const char* kPrefixes[] = {
      "MX",  "GB0", "GT0", "YT0", "YTB", "BQ",  "X1",  "X2",   "X6",   "C1",   "K06",
      "PD0", "AI0", "KERUI", "MINIPRINTER", "PORTABLEPRINTER", "INSTANTPRINT", "REKA",
      "JL-BR", "AZ-P", "URBANWORX", "XOPOPPY", "CYLOBT", "EWTTOET", "KP-IM", "GV-MA",
      "HDMDT", "BH03"};
  const std::string u = upper(name);
  for (const char* p : kPrefixes)
    if (u.rfind(p, 0) == 0) return true;
  return isTinyName(name);
}

// Modelle, die laut TiMini-Print ausschließlich V5X sprechen
static bool isV5XOnlyName(const std::string& name) {
  static const char* kNames[] = {"MXW01",    "MXW01-1", "KERUI", "C17",
                                 "X1",       "X2",      "MXW-W5", "PORTABLEPRINTER",
                                 "INSTANTPRINTPLUS", "REKA", "HDMDT-00", "BH03"};
  const std::string u = upper(name);
  for (const char* n : kNames)
    if (u == n) return true;
  return false;
}

// Modelle, die nachweislich V5G sprechen (spart die V5X-Probe beim Verbinden)
static bool isV5GName(const std::string& name) {
  static const char* kNames[] = {"MX06"};  // C15 toy instant ("Fun Print")
  const std::string u = upper(name);
  for (const char* n : kNames)
    if (u == n) return true;
  return isTinyName(name);
}

// --------------------------------------------------------- BLE-Rückrufe ----
static void onNotify(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  const int fc = tp::flowControl(d, n);
  if (fc > 0) g_paused = true;
  else if (fc < 0) g_paused = false;
  Note note;
  note.len = (uint16_t)std::min(n, sizeof note.d);
  memcpy(note.d, d, note.len);
  xQueueSend(g_notes, &note, 0);
}

class ClientCb : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int reason) override {
    g_connected = false;
    g_paused = false;
    Serial.printf("[printer] getrennt (Grund %d)\n", reason);
  }
};
static ClientCb g_clientCb;

// ------------------------------------------------------------ Schreiben ----
static bool writeRaw(NimBLERemoteCharacteristic* ch, const uint8_t* d, size_t n) {
  if (!ch || !g_connected) return false;
  const bool resp = !ch->canWriteNoResponse();
  for (int attempt = 0; attempt < 6; ++attempt) {
    if (ch->writeValue(d, n, resp)) return true;
    vTaskDelay(pdMS_TO_TICKS(15));
    if (!g_connected) return false;
  }
  return false;
}

static int chunkSize(int cap) {
  int mtu = g_client ? g_client->getMTU() : 23;
  int c = mtu - 8;  // etwas Reserve für write-without-response
  if (c > cap) c = cap;
  if (c < 20) c = 20;
  return c;
}

static void pump();

static bool writeCtrl(const uint8_t* d, size_t n) {
  const int cs = chunkSize(180);
  for (size_t off = 0; off < n; off += cs) {
    const size_t len = std::min((size_t)cs, n - off);
    if (!writeRaw(g_tx, d + off, len)) return false;
  }
  return true;
}
static bool writeCtrl(const tp::Bytes& b) { return writeCtrl(b.data(), b.size()); }

// Großer Datenstrom mit Taktung und Flusskontrolle
static bool writeStream(NimBLERemoteCharacteristic* ch, const uint8_t* d, size_t n, int cap,
                        int bytesPerSec, int progFrom, int progTo) {
  const int cs = chunkSize(cap);
  const uint32_t delayMs = std::max<uint32_t>(4, (uint32_t)cs * 1000u / (uint32_t)bytesPerSec);
  size_t off = 0;
  while (off < n) {
    uint32_t pauseStart = millis();
    while (g_paused) {
      pump();
      vTaskDelay(pdMS_TO_TICKS(10));
      if (!g_connected) return false;
      if (millis() - pauseStart > 30000) {
        message("Printer not responding");
        return false;
      }
    }
    if (g_printerError) return false;
    const size_t len = std::min((size_t)cs, n - off);
    if (!writeRaw(ch, d + off, len)) {
      message("Send failed");
      return false;
    }
    off += len;
    setProgress(progFrom + (int)((int64_t)(progTo - progFrom) * off / n));
    vTaskDelay(pdMS_TO_TICKS(delayMs));
    pump();
  }
  return true;
}

// ------------------------------------------------ Antworten auswerten ----
static void handleV5X(const tp::Frame& f) {
  switch (f.cmd) {
    case 0xA1:  // Status, kommt während des Druckens von selbst
      if (f.len >= 8) {
        g_taskState = f.payload[0];
        g_lastA1At = millis();
        portENTER_CRITICAL(&g_mux);
        g_status.battery = f.payload[3];
        g_status.batteryLow = f.payload[3] < 15;
        portEXIT_CRITICAL(&g_mux);
        if (f.payload[6] || f.payload[7]) {
          message("Printer error %02X/%02X", f.payload[6], f.payload[7]);
        }
      }
      break;
    case 0xA6:  // Drucker möchte die Seriennummer abfragen lassen
      writeCtrl(tp::v5x::kGetSerial, sizeof tp::v5x::kGetSerial);
      break;
    case 0xA9:
      // Kurzform "22 21 A9 00 00 00" (ohne Nutzdaten) bedeutet ebenfalls OK
      g_a9Status = f.len >= 1 ? f.payload[0] : 0;
      g_a9Seen = true;
      break;
    case 0xB0:
      if (f.len >= 1) g_headGaoya = f.payload[0] == 0x01;
      break;
    case 0xB1:  // Firmware-Version, letzte Ziffer = Kopftyp
      if (f.len >= 1) {
        char fw[32] = {0};
        memcpy(fw, f.payload, std::min(f.len, sizeof fw - 1));
        const size_t l = strlen(fw);
        if (l) g_headGaoya = fw[l - 1] != '1';
        Serial.printf("[printer] V5X Firmware: %s\n", fw);
      }
      break;
    case 0xB2:  // Drucker möchte einen Status-Poll
      g_pollAt = millis() + 700;
      break;
    case 0xB3:  // Signatur-Challenge
      if (f.len >= 10) {
        tp::Bytes r = tp::v5x::signResponse(f.payload, (uint64_t)esp_timer_get_time() / 1000);
        writeCtrl(r);
        Serial.println("[printer] V5X Signatur beantwortet");
      }
      break;
    default:
      break;
  }
}

// Meldungen des Druckers im seriellen Monitor zeigen (ohne Wiederholungen),
// um weitere Felder (z. B. Akkustand in %) zu entschlüsseln
static void logFrame(const tp::Frame& f) {
  static uint8_t last[24];
  static size_t lastLen = 0;
  uint8_t cur[24];
  size_t n = 0;
  cur[n++] = f.cmd;
  for (size_t i = 0; i < f.len && n < sizeof cur; ++i) cur[n++] = f.payload[i];
  if (n == lastLen && memcmp(cur, last, n) == 0) return;
  memcpy(last, cur, n);
  lastLen = n;
  char hex[3 * sizeof cur + 1];
  for (size_t i = 0; i < n; ++i) snprintf(hex + 3 * i, 4, "%02X ", cur[i]);
  Serial.printf("[printer] Meldung: %s(%u Byte Daten)\n", hex, (unsigned)f.len);
}

static void handleV5G(const tp::Frame& f) {
  if (g_status.state != State::Printing) logFrame(f);
  if (f.cmd == 0xA3 && f.len >= 1) {
    const bool low = (f.payload[0] & 0x08) != 0;  // Bit 3 = Akku schwach
    if (low != g_status.batteryLow) {
      Serial.printf("[printer] Akku %s\n", low ? "schwach" : "ok");
      portENTER_CRITICAL(&g_mux);
      g_status.batteryLow = low;
      portEXIT_CRITICAL(&g_mux);
      if (low) message("Printer: battery low");
    }
    const char* err = tp::v5g::statusError(f.payload[0]);
    if (err && g_status.state == State::Printing) {
      g_printerError = err;
      message("%s", err);
    }
  }
}

static void pump() {
  Note note;
  while (xQueueReceive(g_notes, &note, 0) == pdTRUE) {
    size_t off = 0;
    tp::Frame f;
    while (off < note.len) {
      const size_t used = tp::parseFrame(note.d + off, note.len - off, f);
      if (!used) break;
      off += used;
      if (f.fam == tp::Family::V5X) {
        g_seenV5X = true;
        handleV5X(f);
      } else if (f.fam == tp::Family::V5G) {
        g_seenV5G = true;
        if (g_family == tp::Family::V5X) handleV5X(f);  // manche V5X melden 51 78 ...
        else handleV5G(f);
      }
    }
  }
  if (g_pollAt && (int32_t)(millis() - g_pollAt) >= 0) {
    g_pollAt = 0;
    writeCtrl(tp::v5x::kStatusPoll, sizeof tp::v5x::kStatusPoll);
  }
}

static bool waitFor(volatile bool& flag, uint32_t ms) {
  const uint32_t t0 = millis();
  while (!flag && millis() - t0 < ms) {
    pump();
    vTaskDelay(pdMS_TO_TICKS(10));
    if (!g_connected) return false;
  }
  return flag;
}

// ----------------------------------------------------------- Verbinden ----
static tp::Family detectFamily(const std::string& name) {
  const ProtoChoice forced = settings::get().protocol;
  if (forced == ProtoChoice::V5G) return tp::Family::V5G;
  if (forced == ProtoChoice::V5X) return tp::Family::V5X;
  if (isV5GName(name)) {
    writeCtrl(tp::v5g::kConnectQuery, sizeof tp::v5g::kConnectQuery);
    return tp::Family::V5G;
  }
  if (isV5XOnlyName(name)) {
    writeCtrl(tp::v5x::kConnectInit, sizeof tp::v5x::kConnectInit);
    return tp::Family::V5X;
  }
  // Erst die harmlose V5X-Infoabfrage, dann die V5G-Statusabfrage
  g_seenV5X = false;
  g_seenV5G = false;
  writeCtrl(tp::v5x::kConnectInit, sizeof tp::v5x::kConnectInit);
  if (waitFor(g_seenV5X, 800)) return tp::Family::V5X;
  writeCtrl(tp::v5g::kConnectQuery, sizeof tp::v5g::kConnectQuery);
  if (waitFor(g_seenV5G, 800)) return tp::Family::V5G;
  if (g_seenV5X) return tp::Family::V5X;
  return tp::Family::V5G;
}

static void disconnect() {
  if (g_client && g_client->isConnected()) g_client->disconnect();
  g_connected = false;
  g_tx = g_rx = g_bulk = nullptr;
  g_family = tp::Family::Unknown;
  g_lastV5xDensity = -1;
  g_tiny = false;
  portENTER_CRITICAL(&g_mux);
  g_status.family = tp::Family::Unknown;
  g_status.battery = -1;
  g_status.batteryLow = false;
  portEXIT_CRITICAL(&g_mux);
}

static bool connectTo(const NimBLEAddress& addr, const std::string& name) {
  setState(State::Connecting);
  portENTER_CRITICAL(&g_mux);
  strncpy(g_status.name, name.empty() ? addr.toString().c_str() : name.c_str(),
          sizeof g_status.name - 1);
  portEXIT_CRITICAL(&g_mux);

  if (!g_client) {
    g_client = NimBLEDevice::createClient();
    g_client->setClientCallbacks(&g_clientCb, false);
    g_client->setConnectTimeout(6000);
  }
  if (!g_client->connect(addr)) {
    setState(State::Searching);
    return false;
  }
  g_connected = true;
  g_paused = false;

  NimBLERemoteService* svc = g_client->getService(NimBLEUUID((uint16_t)0xAE30));
  if (!svc) svc = g_client->getService(NimBLEUUID((uint16_t)0xAF30));
  if (!svc) {  // irgendein Dienst mit AE01
    for (auto* s : g_client->getServices(true))
      if (s->getCharacteristic(NimBLEUUID((uint16_t)0xAE01))) {
        svc = s;
        break;
      }
  }
  if (svc) {
    g_tx = svc->getCharacteristic(NimBLEUUID((uint16_t)0xAE01));
    g_rx = svc->getCharacteristic(NimBLEUUID((uint16_t)0xAE02));
    g_bulk = svc->getCharacteristic(NimBLEUUID((uint16_t)0xAE03));
  }
  if (!g_tx) {
    message("No printer service found");
    disconnect();
    setState(State::Searching);
    return false;
  }
  if (g_rx) {
    if (g_rx->canNotify()) g_rx->subscribe(true, onNotify);
    else if (g_rx->canIndicate()) g_rx->subscribe(false, onNotify);
  }
  xQueueReset(g_notes);

  vTaskDelay(pdMS_TO_TICKS(200));
  g_tiny = isTinyName(name);
  g_family = detectFamily(name);
  Serial.printf("[printer] verbunden mit %s, MTU %u, Protokoll %s, AE03 %s\n", name.c_str(),
                g_client->getMTU(), tp::familyName(g_family), g_bulk ? "ja" : "nein");
  portENTER_CRITICAL(&g_mux);
  g_status.family = g_family;
  portEXIT_CRITICAL(&g_mux);
  setState(State::Ready);
  message("Connected (%s)", tp::familyName(g_family));
  return true;
}

static void scan(uint32_t ms) {
  NimBLEScan* s = NimBLEDevice::getScan();
  s->setActiveScan(true);
  // 40 % Funkzeit statt 80 %: lässt Core 0 Luft für den Kamera-Task (sonst häufen sich
  // unvollständige Kamerabilder, solange kein Drucker verbunden ist)
  s->setInterval(100);
  s->setWindow(40);
  NimBLEScanResults res = s->getResults(ms, false);
  Found tmp[16];
  int n = 0;
  for (int i = 0; i < res.getCount() && n < 16; ++i) {
    const NimBLEAdvertisedDevice* d = res.getDevice(i);
    const std::string name = d->getName();
    const bool svc = d->isAdvertisingService(NimBLEUUID((uint16_t)0xAE30)) ||
                     d->isAdvertisingService(NimBLEUUID((uint16_t)0xAF30));
    if (name.empty() && !svc) continue;
    Found& f = tmp[n++];
    memset(&f, 0, sizeof f);
    strncpy(f.name, name.empty() ? "(no name)" : name.c_str(), sizeof f.name - 1);
    strncpy(f.addr, d->getAddress().toString().c_str(), sizeof f.addr - 1);
    f.addrType = d->getAddress().getType();
    f.rssi = d->getRSSI();
    f.likely = svc || looksLikePrinter(name);
    Serial.printf("[printer] gefunden: %-20s %s %4d dBm%s%s\n", f.name, f.addr, f.rssi,
                  svc ? " Druckerdienst" : "", f.likely ? " -> Drucker" : "");
  }
  std::sort(tmp, tmp + n, [](const Found& a, const Found& b) {
    if (a.likely != b.likely) return a.likely;
    return a.rssi > b.rssi;
  });
  portENTER_CRITICAL(&g_mux);
  memcpy(g_found, tmp, sizeof(Found) * n);
  g_foundCount = n;
  portEXIT_CRITICAL(&g_mux);
  s->clearResults();
}

static void remember(const Found& f) {
  Settings& s = settings::get();
  strncpy(s.printerAddr, f.addr, sizeof s.printerAddr - 1);
  strncpy(s.printerName, f.name, sizeof s.printerName - 1);
  s.printerAddrType = f.addrType;
  settings::markDirty();
}

static void autoConnect() {
  Settings& s = settings::get();
  setState(State::Searching);
  if (s.printerAddr[0]) {
    if (connectTo(NimBLEAddress(std::string(s.printerAddr), s.printerAddrType), s.printerName))
      return;
  }
  if (g_cmdShutdown) return;  // Ausschalten: nicht mehr suchen
  scan(4000);
  Found list[16];
  const int n = scanResults(list, 16);
  // Der gespeicherte Drucker hat Vorrang. Ist er nicht zu sehen (aus, oder ein neuer Drucker
  // ist an), den stärksten anderen Drucker nehmen und ihn sich merken. Die Liste ist schon
  // sortiert: wahrscheinliche Drucker zuerst, dann nach Signalstärke.
  int pick = -1;
  for (int i = 0; i < n && pick < 0; ++i)
    if (s.printerAddr[0] && !strcasecmp(list[i].addr, s.printerAddr)) pick = i;
  for (int i = 0; i < n && pick < 0; ++i)
    if (list[i].likely) pick = i;
  if (pick < 0 || g_cmdShutdown) return;
  if (connectTo(NimBLEAddress(std::string(list[pick].addr), list[pick].addrType), list[pick].name))
    remember(list[pick]);
}

// ------------------------------------------------------------- Drucken ----
// V5G: Die Druckdichte ist gesperrt. Der C15 (meldet sich als MX06) ignoriert alle Hitze-
// Befehle – F2 (Dichte, 50/180/aus), AF (Energie 3000/30000), A4, das Tempo (BD 8/60) und den
// Textmodus (BE 01), gemessen mit einem Diagnosedruck. Geschickt werden deshalb immer die Werte
// der Fun-Print-App für "normal": F2 180, A4 Stufe 3, AF 10000. (Die Diagnose ist inzwischen
// wieder entfernt.)
// Drucker der Familie "tiny" (SC03h …) bekommen die Folge der Tiny-Print-App: A4 3, AF 20000,
// ohne F2 und ohne A3/A6-Lattice. Die Hitze-Diagnose am SC03h hat gezeigt, dass er wie der C15
// keinen Hitze-Befehl beachtet (A4 1/5, AF 3000/60000, F2 200, Tempo 8/60, Textmodus).
static bool runV5G(const tp::Raster& r, const Job& j) {
  tp::v5g::JobParams p;
  p.density = g_tiny ? 0 : 180;
  p.blackening = 3;
  p.energy = g_tiny ? 20000 : 10000;
  p.plain = g_tiny;
  p.speed = j.speed;
  tp::Bytes data = tp::v5g::buildJob(r, p);
  if (!writeStream(g_tx, data.data(), data.size(), 448, 15000, 0, 95)) return false;
  // Kurz auf Statusmeldungen (Papier leer etc.) warten
  const uint32_t t0 = millis();
  while (millis() - t0 < 400) {
    pump();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return g_printerError == nullptr;
}

static bool runV5X(const tp::Raster& r, const Job& j) {
  const float cov = tp::coverage(r);
  bool densityChanged = false;
  if (g_lastV5xDensity != j.density) {
    if (!writeCtrl(tp::v5x::densityPacket(j.density))) return false;
    g_lastV5xDensity = j.density;
    densityChanged = true;
  }
  const uint32_t settle = (g_headGaoya && cov > 0.4f) ? 200 : (densityChanged ? 60 : 0);
  if (settle) vTaskDelay(pdMS_TO_TICKS(settle));

  // Start (A9) – bei "busy" (0x01) wiederholen
  const tp::Bytes start = tp::v5x::startPacket((uint16_t)r.height, (uint8_t)(r.width / 8), 0);
  const uint32_t deadline = millis() + 60000;
  for (;;) {
    g_a9Seen = false;
    g_a9Status = -1;
    if (!writeCtrl(start)) return false;
    if (!waitFor(g_a9Seen, 3000)) {
      message("No start confirmation");
      return false;
    }
    if (g_a9Status == 0) break;
    if (g_a9Status != 1 || (int32_t)(millis() - deadline) > 0) {
      message("Print rejected (0x%02X)", g_a9Status);
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(400));
  }

  tp::Bytes raster = tp::v5x::packRaster(r);
  NimBLERemoteCharacteristic* ch = g_bulk ? g_bulk : g_tx;
  if (!writeStream(ch, raster.data(), raster.size(), 180, 6000, 0, 95)) return false;
  if (!writeCtrl(tp::v5x::kFinalize, sizeof tp::v5x::kFinalize)) return false;

  // Fertig, wenn der Drucker "idle" meldet oder 3 s Ruhe herrscht
  const uint32_t t0 = millis();
  g_lastA1At = millis();
  g_taskState = -1;
  while (millis() - t0 < 60000) {
    pump();
    if (g_taskState == 0 && millis() - t0 > 300) break;
    if (millis() - g_lastA1At > 3000) break;
    vTaskDelay(pdMS_TO_TICKS(20));
    if (!g_connected) break;
  }
  return true;
}

static void freeJob(Job* j) {
  if (!j) return;
  free(j->gray);
  delete j;
}

static void runJob(Job* j) {
  setState(State::Printing);
  setProgress(0);
  g_printerError = nullptr;

  const int w = j->w, h = j->h, H = h + j->feedRows;
  uint8_t* bits = (uint8_t*)heap_caps_malloc((size_t)w * H, MALLOC_CAP_SPIRAM);
  if (!bits) {
    message("Out of memory");
    freeJob(j);
    setState(State::Ready);
    return;
  }
  memcpy(bits, j->gray, (size_t)w * h);
  if (!j->preDithered) img::process(bits, w, h, j->proc);
  memset(bits + (size_t)w * h, 0, (size_t)w * j->feedRows);  // Vorschub = leere Zeilen

  tp::Raster r{w, H, bits};
  const uint32_t t0 = millis();
  const bool ok = (g_family == tp::Family::V5X) ? runV5X(r, *j) : runV5G(r, *j);
  free(bits);
  if (ok) message("Printed (%.1f s)", (millis() - t0) / 1000.0f);
  else if (!g_connected) message("Connection lost");

  if (!j->preDithered) {  // als "letztes Bild" behalten
    freeJob(g_last);
    g_last = j;
  } else {
    freeJob(j);
  }
  setState(g_connected ? State::Ready : State::Searching);
}

static Job* cloneLast() {
  if (!g_last) return nullptr;
  Job* j = new Job(*g_last);
  j->gray = (uint8_t*)heap_caps_malloc((size_t)j->w * j->h, MALLOC_CAP_SPIRAM);
  if (!j->gray) {
    delete j;
    return nullptr;
  }
  memcpy(j->gray, g_last->gray, (size_t)j->w * j->h);
  return j;
}

// ----------------------------------------------------------------- Task ----
static volatile bool g_bleReady = false;

static void task(void*) {
  // Bluetooth hier starten statt in begin(): Das dauert, und setup() soll schnell zum
  // Sucherbild kommen
  const uint32_t t0 = millis();
  NimBLEDevice::init("ThermoCam");
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setPower(9);
  g_bleReady = true;
  Serial.printf("[boot] Bluetooth bereit nach %lu ms (Start %lu ms)\n", (unsigned long)millis(),
                (unsigned long)(millis() - t0));
  uint32_t nextTry = 0;
  for (;;) {
    if (g_cmdShutdown) {  // Ausschalten: Funk aus, Task bleibt stehen
      disconnect();
      // Trennung abwarten: deinit() löscht sonst den noch verbundenen Client und dessen
      // zweites disconnect() trifft den schon gestoppten Stack (ble_gap_terminate rc=30)
      // (isConnected() ist schon beim Trennen false, erst das freie Handle zeigt das Ende)
      for (int i = 0; i < 50 && g_client && g_client->getConnHandle() != BLE_HS_CONN_HANDLE_NONE; ++i)
        vTaskDelay(pdMS_TO_TICKS(10));
      NimBLEDevice::deinit(true);
      g_down = true;
      vTaskSuspend(nullptr);
    }
    if (g_cmdForget) {
      g_cmdForget = false;
      disconnect();
      Settings& s = settings::get();
      s.printerAddr[0] = 0;
      s.printerName[0] = 0;
      settings::markDirty();
      message("Printer forgotten");
      nextTry = millis() + 2000;
    }
    if (g_cmdScan) {
      g_cmdScan = false;
      scan(5000);
      g_scanRunning = false;
    }
    if (g_cmdChoose) {
      g_cmdChoose = false;
      disconnect();
      if (connectTo(NimBLEAddress(std::string(g_chosen.addr), g_chosen.addrType), g_chosen.name))
        remember(g_chosen);
    }
    while (g_cmdReprint > 0) {
      --g_cmdReprint;
      Job* j = cloneLast();
      if (j && xQueueSend(g_jobs, &j, 0) != pdTRUE) freeJob(j);
    }

    if (!g_connected) {
      if (g_status.state == State::Ready || g_status.state == State::Printing) {
        disconnect();
        message("Printer disconnected");
      }
      if ((int32_t)(millis() - nextTry) >= 0) {
        autoConnect();
        // Drucker aus/außer Reichweite: Pausen wachsen bis 15 s (Funk, Akku, Kamera)
        static uint32_t backoff = 3000;
        if (!g_connected) {
          nextTry = millis() + backoff;
          backoff = std::min<uint32_t>(15000, backoff + 3000);
        } else {
          backoff = 3000;
        }
      } else {
        setState(State::Searching);
        vTaskDelay(pdMS_TO_TICKS(100));
      }
    } else {
      pump();
      // Im Leerlauf regelmäßig den Status (Akku) abfragen
      static uint32_t lastPoll = 0;
      if (g_status.state == State::Ready && millis() - lastPoll > 60000) {
        lastPoll = millis();
        if (g_family == tp::Family::V5G)
          writeCtrl(tp::v5g::kConnectQuery, sizeof tp::v5g::kConnectQuery);
        else if (g_family == tp::Family::V5X)
          writeCtrl(tp::v5x::kStatusPoll, sizeof tp::v5x::kStatusPoll);
      }
      Job* j = nullptr;
      if (xQueueReceive(g_jobs, &j, pdMS_TO_TICKS(50)) == pdTRUE && j) runJob(j);
    }
    portENTER_CRITICAL(&g_mux);
    g_status.queued = (int)uxQueueMessagesWaiting(g_jobs);
    portEXIT_CRITICAL(&g_mux);
  }
}

// ------------------------------------------------------- öffentliche API ----
void begin() {
  g_jobs = xQueueCreate(cfg::JOB_QUEUE_LEN, sizeof(Job*));
  g_notes = xQueueCreate(24, sizeof(Note));
  xTaskCreatePinnedToCore(task, "printer", 12288, nullptr, 3, nullptr, 0);
}

Status status() {
  portENTER_CRITICAL(&g_mux);
  Status s = g_status;
  portEXIT_CRITICAL(&g_mux);
  return s;
}

bool densityAdjustable() {
  const tp::Family f = status().family;
  if (f != tp::Family::Unknown) return f == tp::Family::V5X;
  return settings::get().protocol == ProtoChoice::V5X;
}

bool submit(Job* job) {
  if (!g_jobs || xQueueSend(g_jobs, &job, 0) != pdTRUE) return false;
  portENTER_CRITICAL(&g_mux);
  g_status.queued = (int)uxQueueMessagesWaiting(g_jobs);
  portEXIT_CRITICAL(&g_mux);
  return true;
}

int queueFree() { return g_jobs ? (int)uxQueueSpacesAvailable(g_jobs) : 0; }

void reprintLast() { ++g_cmdReprint; }

void startScan() {
  g_scanRunning = true;
  g_cmdScan = true;
}

bool scanRunning() { return g_scanRunning; }

int scanResults(Found* out, int max) {
  portENTER_CRITICAL(&g_mux);
  const int n = std::min(max, g_foundCount);
  memcpy(out, g_found, sizeof(Found) * n);
  portEXIT_CRITICAL(&g_mux);
  return n;
}

void choose(const Found& f) {
  g_chosen = f;
  g_cmdChoose = true;
}

void forget() { g_cmdForget = true; }

bool shutdown(uint32_t timeoutMs) {
  const uint32_t t0 = millis();
  g_cmdShutdown = true;
  // Ohne Drucker hängt der Task sonst bis zu 10 s im Verbindungsversuch (6 s) und in der
  // Suche (4 s): beides sofort abbrechen
  if (g_bleReady) {
    if (g_client && !g_connected) g_client->cancelConnect();
    NimBLEScan* s = NimBLEDevice::getScan();
    if (s && s->isScanning()) s->stop();
  }
  while (!g_down && millis() - t0 < timeoutMs) delay(20);
  Serial.printf("[printer] Bluetooth %s (%u ms)\n", g_down ? "aus" : "lässt sich nicht abschalten",
                (unsigned)(millis() - t0));
  return g_down;
}

}  // namespace printer
