#ifndef PLANT_ARDUINO_EPD_BUS_H
#define PLANT_ARDUINO_EPD_BUS_H
#include <Arduino.h>
#include "../board_config.h"
#include "ssd1619.h"
namespace plant {
class ArduinoEpdBus : public EpdBus {
 public:
  // A/B diagnostic option only. Selecting it never accesses GPIO, even before begin().
  void setStreamTransactions(bool enabled) { streamTransactions_ = enabled; }
  void begin() override {
    digitalWrite(DISPLAY_EPD_CS,HIGH); digitalWrite(DISPLAY_EPD_CLK,LOW);
    digitalWrite(DISPLAY_EPD_DIN,LOW); digitalWrite(DISPLAY_EPD_DC,LOW);
    digitalWrite(DISPLAY_EPD_RST,HIGH);
    pinMode(DISPLAY_EPD_CS,OUTPUT); pinMode(DISPLAY_EPD_CLK,OUTPUT);
    pinMode(DISPLAY_EPD_DIN,OUTPUT); pinMode(DISPLAY_EPD_DC,OUTPUT);
    pinMode(DISPLAY_EPD_RST,OUTPUT); pinMode(DISPLAY_EPD_BUSY,INPUT);
    started_ = true;
  }
  void reset(bool high) override { digitalWrite(DISPLAY_EPD_RST,high ? HIGH : LOW); }
  void beginTransaction() override {
    if (started_ && streamTransactions_) {
      digitalWrite(DISPLAY_EPD_CS,LOW);
      transactionActive_ = true;
    }
  }
  void endTransaction() override {
    if (transactionActive_) {
      digitalWrite(DISPLAY_EPD_CS,HIGH);
      transactionActive_ = false;
    }
  }
  void command(uint8_t value) override { transfer(value,false); }
  void data(uint8_t value) override { transfer(value,true); }
  bool busy() override { return digitalRead(DISPLAY_EPD_BUSY) == (DISPLAY_EPD_BUSY_HIGH ? HIGH : LOW); }
  uint32_t now() override { return millis(); }
  void waitMs(uint32_t duration) override { delay(duration); }
 private:
  bool streamTransactions_ = false;
  bool started_ = false;
  bool transactionActive_ = false;
  void transfer(uint8_t value, bool data) {
    if (!transactionActive_) digitalWrite(DISPLAY_EPD_CS,LOW);
    digitalWrite(DISPLAY_EPD_DC,data ? HIGH : LOW);
    for (unsigned i = 0; i < 8; ++i) {
      digitalWrite(DISPLAY_EPD_CLK,LOW);
      digitalWrite(DISPLAY_EPD_DIN,(value & 0x80) ? HIGH : LOW);
      delayMicroseconds(1);
      digitalWrite(DISPLAY_EPD_CLK,HIGH); delayMicroseconds(1);
      digitalWrite(DISPLAY_EPD_CLK,LOW); value <<= 1;
    }
    if (!transactionActive_) digitalWrite(DISPLAY_EPD_CS,HIGH);
  }
};
} // namespace plant
#endif
