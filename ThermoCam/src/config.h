// Hardware-Konfiguration: Elecrow AI Camera Module (ESP32-S3R8, V1.x)
// Pinbelegung aus Elecrows Firmware (AICamera_V1.h, LovyanGFX_Driver.h,
// elecrow_aw9523.cpp) übernommen.
#pragma once

#include <stdint.h>

namespace cfg {

// ------------------------------------------------------------ Display ----
// 1.83" ST7789, 240 x 284, SPI (nur MOSI), Hintergrundbeleuchtung über AW9523
constexpr int LCD_W = 240;
constexpr int LCD_H = 284;
constexpr int PIN_LCD_SCK = 14;
constexpr int PIN_LCD_MOSI = 13;
constexpr int PIN_LCD_DC = 9;
constexpr int PIN_LCD_CS = 10;

// Touch CST816S (I2C 0x15) – teilt sich den I2C-Bus mit dem AW9523
constexpr int I2C_PORT = 0;
constexpr int PIN_I2C_SDA = 16;
constexpr int PIN_I2C_SCL = 15;
constexpr int PIN_TP_INT = 11;
// Elecrows Firmware korrigiert die Touch-Koordinaten nachträglich so:
//   x = 240 - touchX ; y = touchY + 10
// Falls Tippen am falschen Ort landet, hier anpassen.
constexpr bool TOUCH_FLIP_X = true;
constexpr int TOUCH_OFFSET_Y = 10;

// ------------------------------------------------------- microSD (SPI) ----
// Wie in Elecrows Beispielen: eigener SPI-Bus, kein eigener CS-Pin auf der Platine.
// Die SD-Bibliothek braucht trotzdem einen CS-Pin; Elecrow nutzt den Standard (GPIO 10 =
// Display-CS). Deshalb laufen SD-Zugriffe und Display-Ausgabe nie gleichzeitig (Sperre).
constexpr int SD_PIN_SCK = 7;
constexpr int SD_PIN_MISO = 6;
constexpr int SD_PIN_MOSI = 8;
constexpr int SD_PIN_CS = 10;

// ------------------------------------------------------------- Kamera ----
// GC2145 (2 MP), DVP 8 Bit, RGB565
constexpr int CAM_PIN_XCLK = 39;
constexpr int CAM_PIN_SCL = 40;
constexpr int CAM_PIN_SDA = 41;
constexpr int CAM_PIN_D0 = 20;
constexpr int CAM_PIN_D1 = 18;
constexpr int CAM_PIN_D2 = 17;
constexpr int CAM_PIN_D3 = 19;
constexpr int CAM_PIN_D4 = 21;
constexpr int CAM_PIN_D5 = 47;
constexpr int CAM_PIN_D6 = 38;
constexpr int CAM_PIN_D7 = 46;
constexpr int CAM_PIN_VSYNC = 42;
constexpr int CAM_PIN_HREF = 45;
constexpr int CAM_PIN_PCLK = 48;
// Elecrow nutzt 10 MHz (~6 Bilder/s). Höher = flüssiger, aber bei 16/20 MHz verwirft der
// Treiber bei schnellen Helligkeitswechseln viele unvollständige Bilder.
// Der Takt ist im Menü wählbar (KAMERA -> Kameratakt), siehe kCamMhz in settings.h.
constexpr int CAM_W = 640;  // FRAMESIZE_VGA
constexpr int CAM_H = 480;

// ----------------------------------------------------------- Taster ----
// "AI-Taste" = GPIO0 (low-aktiv). Dient als Auslöser.
constexpr int PIN_SHUTTER = 0;
// Externer Auslöser: Taster zwischen Pin 3 (RX) und Pin 1 (Masse) der 4-poligen UART-Buchse
// J5 (HY2.0). RX führt über einen Pegelwandler (BSS138) auf GPIO44 (U0RXD); die serielle
// Ausgabe über TX bleibt erhalten. Ohne Taster liegt RX auf High und stört nicht.
constexpr int PIN_SHUTTER_EXT = 44;
constexpr uint32_t POWER_OFF_HOLD_MS = 1000;  // so lange halten = ausschalten
constexpr uint32_t POWER_ON_HOLD_MS = 30;    // Einschalten: kurzer Klick (nur gegen Störimpulse), gestartet wird beim Loslassen

// ------------------------------------------- Lautsprecher (NS4168, I2S) ----
constexpr int PIN_I2S_BCLK = 5;
constexpr int PIN_I2S_WS = 4;
constexpr int PIN_I2S_DOUT = 3;

// ------------------------------------------------- IO-Expander AW9523 ----
constexpr uint8_t AW9523_ADDR = 0x5A;
// Optionaler Akku-Messchip MAX17048 an den I2C-Pads P1–P4 (die Platine misst den Akku nicht)
constexpr uint8_t GAUGE_ADDR = 0x36;
constexpr int AW_LED_G = 4;       // RGB-LED (LED-Modus, PWM)
constexpr int AW_LED_R = 5;
constexpr int AW_LED_B = 6;
constexpr int AW_POWER = 8;       // Selbsthaltung der Versorgung (Akku-Betrieb!)
constexpr int AW_LIGHT = 9;       // Zusatzlicht ("Auxiliary Light")
constexpr int AW_BACKLIGHT = 11;  // LCD-Hintergrundbeleuchtung (LED-Modus, PWM)
constexpr int AW_MUTE = 12;       // Lautsprecher-Verstärker stumm

// ------------------------------------------------------------ Drucker ----
constexpr int PRINT_WIDTH = 384;  // Punkte pro Zeile (58-mm-Papier, 203 dpi)
constexpr int JOB_QUEUE_LEN = 4;  // so viele Fotos können auf den Druck warten

// ------------------------------------------------------------ UI-Layout ----
// Vorschau im Vollbild, Bedienelemente liegen als kleine Inseln darüber
constexpr int PREVIEW_Y = 0;
constexpr int PREVIEW_H = LCD_H;
constexpr int PREVIEW_W = LCD_W;


}  // namespace cfg
