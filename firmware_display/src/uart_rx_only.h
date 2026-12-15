#ifndef PLANT_UART_RX_ONLY_H
#define PLANT_UART_RX_ONLY_H
#include <stddef.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "driver/uart.h"
namespace plant {
bool isRxCandidate(int gpio);
// Dedicated, fresh UART1 driver, never Serial1.begin(). No TX/RTS GPIO mapping.
class RxOnlyUart {
 public:
  bool begin(int gpio, bool invert = false);
  bool selectRx(int gpio, bool invert = false);
  int read(uint8_t *data, size_t size, uint32_t waitMs);
  bool takeInputLoss();
  void stop();
  int pin() const { return pin_; }
  bool inverted() const { return inverted_; }
 private:
  static constexpr uart_port_t kPort = UART_NUM_1;
  bool installed_ = false;
  bool inverted_ = false;
  int pin_ = -1;
  QueueHandle_t events_ = nullptr;
};
} // namespace plant
#endif
