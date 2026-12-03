#include "board.h"

#include <Arduino.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

LGFX::LGFX() {
  {
    auto c = _bus.config();
    c.spi_host = SPI3_HOST;
    c.spi_mode = 0;
    c.freq_write = 60000000;
    c.freq_read = 16000000;
    c.spi_3wire = true;
    c.use_lock = true;
    c.dma_channel = SPI_DMA_CH_AUTO;
    c.pin_sclk = cfg::PIN_LCD_SCK;
    c.pin_mosi = cfg::PIN_LCD_MOSI;
    c.pin_miso = -1;
    c.pin_dc = cfg::PIN_LCD_DC;
    _bus.config(c);
    _panel.setBus(&_bus);
  }
  {
    auto c = _panel.config();
    c.pin_cs = cfg::PIN_LCD_CS;
    c.pin_rst = -1;
    c.pin_busy = -1;
    c.memory_width = cfg::LCD_W;
    c.memory_height = cfg::LCD_H;
    c.panel_width = cfg::LCD_W;
    c.panel_height = cfg::LCD_H;
    c.offset_x = 0;
    c.offset_y = 0;
    c.offset_rotation = 0;
    c.dummy_read_pixel = 16;
    c.dummy_read_bits = 1;
    c.readable = true;
    c.invert = true;
    c.rgb_order = false;
    c.dlen_16bit = false;
    c.bus_shared = true;
    _panel.config(c);
  }
  {
    auto c = _touch.config();
    c.x_min = 0;
    c.x_max = cfg::LCD_W - 1;
    c.y_min = 0;
    c.y_max = cfg::LCD_H - 1;
    c.pin_int = cfg::PIN_TP_INT;
    c.bus_shared = false;
    c.offset_rotation = 2;
    c.i2c_port = cfg::I2C_PORT;
    c.i2c_addr = 0x15;
    c.pin_sda = cfg::PIN_I2C_SDA;
    c.pin_scl = cfg::PIN_I2C_SCL;
    c.freq = 400000;
    _touch.config(c);
    _panel.setTouch(&_touch);
  }
  setPanel(&_panel);
}

LGFX lcd;

// ------------------------------------------------------------- AW9523 ----
// Eigener Mini-Treiber über LovyanGFX' I2C-Funktionen, damit Touch und
// IO-Expander denselben I2C-Treiber benutzen.
namespace {
constexpr uint8_t REG_ID = 0x10, REG_OUT0 = 0x02, REG_CFG0 = 0x04, REG_INT0 = 0x06,
                  REG_GCR = 0x11, REG_LEDMODE0 = 0x12, REG_RESET = 0x7F;
constexpr uint32_t I2C_FREQ = 100000;
bool g_awOk = false;

bool awWrite(uint8_t reg, uint8_t val) {
  return lgfx::i2c::writeRegister8(cfg::I2C_PORT, cfg::AW9523_ADDR, reg, val, 0, I2C_FREQ).has_value();
}
// Bit setzen/löschen per Read-Modify-Write
bool awBit(uint8_t reg, int bit, bool v) {
  const uint8_t m = (uint8_t)(1u << bit);
  return lgfx::i2c::writeRegister8(cfg::I2C_PORT, cfg::AW9523_ADDR, reg, v ? m : 0, (uint8_t)~m,
                                   I2C_FREQ)
      .has_value();
}
void awOutputPin(int pin, bool value) {
  awBit(REG_OUT0 + pin / 8, pin % 8, value);
  awBit(REG_LEDMODE0 + pin / 8, pin % 8, true);  // GPIO-Modus
  awBit(REG_CFG0 + pin / 8, pin % 8, false);     // Ausgang
}
void awLedPin(int pin) {
  awBit(REG_CFG0 + pin / 8, pin % 8, false);
  awBit(REG_LEDMODE0 + pin / 8, pin % 8, false);  // LED-/PWM-Modus
}
void awPwm(int pin, uint8_t val) {
  uint8_t reg;
  if (pin <= 7) reg = 0x24 + pin;
  else if (pin <= 11) reg = 0x20 + pin - 8;
  else reg = 0x2C + pin - 12;
  awWrite(reg, val);
}
}  // namespace

namespace board {

static SemaphoreHandle_t g_displayLock = nullptr;

void lockDisplay() {
  if (g_displayLock) xSemaphoreTake(g_displayLock, portMAX_DELAY);
}
void unlockDisplay() {
  if (g_displayLock) xSemaphoreGive(g_displayLock);
}

bool begin() {
  if (!g_displayLock) g_displayLock = xSemaphoreCreateMutex();
  pinMode(cfg::PIN_SHUTTER, INPUT_PULLUP);
  lgfx::i2c::init(cfg::I2C_PORT, cfg::PIN_I2C_SDA, cfg::PIN_I2C_SCL);
  delay(20);
  awWrite(REG_RESET, 0x00);
  delay(5);
  auto id = lgfx::i2c::readRegister8(cfg::I2C_PORT, cfg::AW9523_ADDR, REG_ID, I2C_FREQ);
  g_awOk = id.has_value() && id.value() == 0x23;
  if (!g_awOk) {
    Serial.println("[board] AW9523 nicht gefunden!");
    return false;
  }
  awWrite(REG_CFG0, 0xFF);  // alle Pins Eingang
  awWrite(REG_CFG0 + 1, 0xFF);
  awWrite(REG_INT0, 0xFF);  // keine Interrupts
  awWrite(REG_INT0 + 1, 0xFF);
  awWrite(REG_GCR, 0x10);   // Port 0 Push-Pull
  awOutputPin(cfg::AW_POWER, true);  // Versorgung halten
  awOutputPin(cfg::AW_MUTE, true);   // Lautsprecher stumm
  awOutputPin(cfg::AW_LIGHT, false);
  awLedPin(cfg::AW_LED_R);
  awLedPin(cfg::AW_LED_G);
  awLedPin(cfg::AW_LED_B);
  awLedPin(cfg::AW_BACKLIGHT);
  setRgb(0, 0, 0);
  awPwm(cfg::AW_BACKLIGHT, 0);
  return true;
}

void setBacklight(uint8_t level) {
  if (!g_awOk) return;
  if (level > 10) level = 10;
  // wie Elecrow: 0 = aus, sonst 55..255
  awPwm(cfg::AW_BACKLIGHT, level ? (uint8_t)(55 + level * 20) : 0);
}

void setLight(bool on) {
  if (g_awOk) awBit(REG_OUT0 + cfg::AW_LIGHT / 8, cfg::AW_LIGHT % 8, on);
}

void setRgb(uint8_t r, uint8_t g, uint8_t b) {
  if (!g_awOk) return;
  awPwm(cfg::AW_LED_R, r);
  awPwm(cfg::AW_LED_G, g);
  awPwm(cfg::AW_LED_B, b);
}

bool shutterDown() { return digitalRead(cfg::PIN_SHUTTER) == LOW; }

bool readTouch(int& x, int& y) {
  int32_t tx = 0, ty = 0;
  if (!lcd.getTouch(&tx, &ty)) return false;  // wie Elecrow (inkl. offset_rotation)
  if (cfg::TOUCH_FLIP_X) tx = cfg::LCD_W - tx;
  ty += cfg::TOUCH_OFFSET_Y;
  x = tx < 0 ? 0 : (tx >= cfg::LCD_W ? cfg::LCD_W - 1 : tx);
  y = ty < 0 ? 0 : (ty >= cfg::LCD_H ? cfg::LCD_H - 1 : ty);
  return true;
}

void setSpeaker(bool on) {
  if (g_awOk) awBit(REG_OUT0 + cfg::AW_MUTE / 8, cfg::AW_MUTE % 8, !on);
}

void powerOff() {
  setBacklight(0);
  setLight(false);
  setRgb(0, 0, 0);
  setSpeaker(false);
  if (g_awOk) awBit(REG_OUT0 + cfg::AW_POWER / 8, cfg::AW_POWER % 8, false);
  // Geweckt wird bei LOW an GPIO0: erst loslassen, sonst sofort wieder an
  while (shutterDown()) delay(10);
  delay(50);  // Prellen abwarten
  Serial.println("[board] aus (Tiefschlaf, AI-Taste weckt)");
  Serial.flush();
  // Pull-up im Tiefschlaf selbst halten (unabhängig von der abgeschalteten Peripherie)
  rtc_gpio_pullup_en((gpio_num_t)cfg::PIN_SHUTTER);
  rtc_gpio_pulldown_dis((gpio_num_t)cfg::PIN_SHUTTER);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)cfg::PIN_SHUTTER, 0);
  esp_deep_sleep_start();
}

}  // namespace board
