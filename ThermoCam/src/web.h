// Einstellungen per Smartphone: eigenes WLAN (Access Point), Captive Portal und Webseite.
//
// Ablauf: Display zeigt einen WLAN-QR-Code -> Handy verbindet sich -> die Einstellungsseite
// öffnet sich automatisch (Captive Portal) bzw. über einen zweiten QR-Code.
// Der Webserver läuft in einem eigenen Task (Core 0). Alles, was Display, Kamera oder
// I2C braucht, wird als Befehl an die Bedienung (Core 1) weitergereicht.
#pragma once

#include <stdint.h>

namespace web {

enum class Cmd : uint8_t { None = 0, Shoot, TestPrint, Feed, PowerOff };

void begin();         // Task anlegen (WLAN bleibt aus)
void start();         // WLAN + Webserver einschalten
void stop();          // ausschalten
bool active();        // WLAN läuft
bool failed();        // letzter Start fehlgeschlagen
int clients();        // verbundene Handys
uint32_t pageViews(); // Aufrufe der Startseite (zum Erkennen "Seite ist offen")

const char* ssid();
const char* password();
const char* url();    // http://192.168.4.1/

// Von der Bedienung regelmäßig abzuholen
Cmd takeCommand();
// Vom Handy hochgeladenes Graustufenbild (Breite = Druckbreite). Gehört danach dem Aufrufer.
bool takeUpload(uint8_t*& gray, int& w, int& h);

}  // namespace web
