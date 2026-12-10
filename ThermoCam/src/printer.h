// BLE-Anbindung an den Thermodrucker + Druckwarteschlange.
// Läuft als eigener FreeRTOS-Task auf Core 0, damit Kamera/UI flüssig bleiben.
#pragma once

#include <stdint.h>

#include "imaging.h"
#include "protocol.h"

namespace printer {

enum class State : uint8_t { Idle, Searching, Connecting, Ready, Printing };

struct Status {
  State state = State::Idle;
  tp::Family family = tp::Family::Unknown;
  char name[24] = "";
  int queued = 0;       // wartende Aufträge
  int progress = -1;    // 0..100 während des Drucks
  int battery = -1;     // Akkustand in % (nur V5X meldet ihn)
  bool batteryLow = false;  // Drucker meldet "Akku schwach" (V5G: Statusbit, V5X: < 15 %)
  char message[48] = "";
  uint32_t messageAt = 0;
};

struct Job {
  uint8_t* gray = nullptr;  // Graustufenbild (PSRAM), gehört danach dem Druckermodul
  uint16_t w = 0, h = 0;
  img::ProcParams proc;
  uint8_t density = 3;      // 1..5
  uint8_t feedRows = 80;    // leere Zeilen am Ende
  uint8_t speed = 22;       // V5G-Motortempo (BD), größer = langsamer
  bool preDithered = false; // gray enthält bereits 0/1
  // Nur für die Hitze-Diagnose (V5G): feste Rohwerte statt der üblichen
  bool raw = false;         // true = die Felder darunter gelten
  uint8_t rawBlack = 3;     // A4 1..5
  uint16_t rawEnergy = 0;   // AF, 0 = nicht senden
  int16_t rawF2 = 0;        // F2 1..200, 0 = nicht senden
  bool textMode = false;    // BE 01 statt 00
  bool plain = false;       // ohne A3/A6-Lattice (Folge wie TiMini-Print für "tiny")
};

void begin();
Status status();

// Übergibt den Auftrag. false = Warteschlange voll (Auftrag bleibt beim Aufrufer).
bool submit(Job* job);
int queueFree();

// Lässt sich die Druckdichte einstellen? V5X-Drucker und die Tiny-Familie (SC03h u. a., über
// die Schwärzung A4) setzen sie um; der C15 (MX06, V5G) ignoriert alle Hitze-Befehle. Ohne
// Verbindung zählt die feste Protokollwahl im Menü.
bool densityAdjustable();
void reprintLast();

// Bluetooth ganz abschalten (vor dem leichten Schlaf beim Ausschalten). Wartet, bis der
// Drucker-Task fertig ist, höchstens timeoutMs. true = Funk ist aus.
bool shutdown(uint32_t timeoutMs);

// Druckerwahl
struct Found {
  char name[24];
  char addr[18];
  uint8_t addrType;
  int rssi;
  bool likely;  // sieht nach kompatiblem Drucker aus
};
void startScan();
bool scanRunning();
int scanResults(Found* out, int max);
void choose(const Found& f);
void forget();

}  // namespace printer
