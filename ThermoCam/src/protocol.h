// Druckerprotokolle der "Fun Print"/"iPrint"/"Cat Printer"-Familie.
//
// Plattformunabhängig (kein Arduino), damit es auf dem PC getestet werden kann
// (siehe test/host). Protokolldetails stammen aus dem Reverse Engineering von
//   - TiMini-Print  (github.com/Dejniel/TiMini-Print, Apache-2.0)
//   - catprinter    (github.com/rbaron/catprinter, MIT)
//
// Zwei Familien sind für "Fun Print" (Android-Paket com.fun.mxw) relevant:
//
//   V5G  Rahmen: 51 78 | cmd | 00 | lenLo lenHi | payload | crc8 | FF
//        Klassische "Cat Printer" (GB01/GT01/MX05/MX06/MX10 ...). Jede Bildzeile
//        ist ein eigenes 0xA2-Paket mit 48 Byte (384 Punkte, LSB zuerst).
//
//   V5X  Rahmen: 22 21 | cmd | 00 | lenLo lenHi | payload | crc8 | FF
//        Neuere Geräte (MXW01, C17, X1/X2, viele Kinderkameras). Steuerbefehle
//        über AE01, das gesamte Rasterbild als Block über AE03, danach AD.
//        Der Drucker kann eine HMAC-"Signatur" (0xB3) verlangen.
//
// CRC-8: Polynom 0x07, Init 0, nicht reflektiert, nur über die Nutzdaten.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace tp {

using Bytes = std::vector<uint8_t>;

enum class Family : uint8_t { Unknown = 0, V5G = 1, V5X = 2 };

const char* familyName(Family f);

// ---------------------------------------------------------------- Rahmen ----
uint8_t crc8(const uint8_t* data, size_t len);

// Hängt ein komplettes Paket an `out` an.
void appendPacket(Bytes& out, Family fam, uint8_t cmd, const uint8_t* payload, size_t len);
Bytes makePacket(Family fam, uint8_t cmd, const uint8_t* payload, size_t len);

struct Frame {
  Family fam = Family::Unknown;
  uint8_t cmd = 0;
  const uint8_t* payload = nullptr;
  size_t len = 0;       // Länge der Nutzdaten
  size_t frameLen = 0;  // Länge des gesamten Rahmens inkl. Header/Footer
};

// Sucht ab `data` den nächsten Rahmen. Gibt die Anzahl verbrauchter Bytes
// zurück (0 = nichts gefunden). Kurze V5X-Antworten ohne CRC/Footer
// (z.B. "22 21 A9 00 00 00") werden ebenfalls akzeptiert.
size_t parseFrame(const uint8_t* data, size_t len, Frame& out);

// Flusskontrolle: +1 = Drucker-Puffer voll (pausieren), -1 = weiter, 0 = nichts
int flowControl(const uint8_t* data, size_t len);

// ---------------------------------------------------------------- Raster ----
// 1-Bit-Raster: ein Byte pro Pixel, 1 = schwarz (Punkt wird gebrannt).
struct Raster {
  int width = 0;   // Vielfaches von 8, typisch 384
  int height = 0;
  const uint8_t* pixels = nullptr;
};

// Packt eine Zeile LSB-first: Bit i von Byte k = Pixel 8k+i.
void packRowLsbFirst(const uint8_t* row, int width, uint8_t* out);

// Anteil schwarzer Pixel (0..1)
float coverage(const Raster& r);

// ------------------------------------------------------------------- V5G ----
namespace v5g {

extern const uint8_t kConnectQuery[9];      // 51 78 A3 00 01 00 00 00 FF
extern const uint8_t kTemperatureQuery[9];  // 51 78 D3 00 01 00 00 00 FF

struct JobParams {
  uint8_t blackening = 3;   // 1..5  (Befehl A4, 0x30+n)
  uint16_t energy = 10000;  // Heizenergie (Befehl AF), 0 = nicht senden
  int density = -1;         // optionaler F2-Befehl (1..200), -1 = aus
  int paperPackets = 1;     // Anzahl A1-"Papier"-Befehle am Ende
  uint8_t speed = 10;       // Befehl BD vor dem Bild: Motor-Schrittzeit, größer = langsamer
  bool textMode = false;    // BE 01 (Text) statt 00 (Bild)
  bool plain = false;       // Folge wie TiMini-Print für "tiny": ohne A3/A6-Lattice am Anfang
};

// Komplette Befehlsfolge eines Druckauftrags (wie die Original-App).
Bytes buildJob(const Raster& r, const JobParams& p);

// Status-Byte aus A3-Antwort -> Fehlertext oder nullptr
const char* statusError(uint8_t status);

}  // namespace v5g

// ------------------------------------------------------------------- V5X ----
namespace v5x {

extern const uint8_t kConnectInit[9];  // 22 21 B1 00 01 00 00 00 FF  (Firmware-Info)
extern const uint8_t kGetSerial[8];    // 22 21 A7 00 00 00 00 00
extern const uint8_t kStatusPoll[10];  // 22 21 A3 00 02 00 00 00 00 00
extern const uint8_t kFinalize[9];     // 22 21 AD 00 01 00 00 00 00

// Dichte-Stufe 1..5 -> Byte für Befehl A2 (Punktmodus)
uint8_t densityByte(int level);
Bytes densityPacket(int level);

// Startbefehl A9 (ohne CRC/Footer!), mode 0 = Punkt/Endlospapier
Bytes startPacket(uint16_t height, uint8_t widthBytes, uint8_t mode = 0);

// Rasterdaten für den Block-Transfer (Zeilen LSB-first hintereinander)
Bytes packRaster(const Raster& r);

// Antwort auf die Signatur-Challenge (B3, 10 Byte) des Druckers.
Bytes signResponse(const uint8_t challenge[10], uint64_t timestampMs);

}  // namespace v5x

// --------------------------------------------------- SHA-256 / HMAC (klein) ----
void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen,
                uint8_t out[32]);

}  // namespace tp
