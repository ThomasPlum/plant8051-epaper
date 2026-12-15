#include "uart_rx_only.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_idf_version.h"
#include "sdkconfig.h"
#if !CONFIG_IDF_TARGET_ESP32
#error This pin policy is only for the photographed classic ESP32-WROOM-32E.
#endif
namespace plant {
bool isRxCandidate(int pin) {
  switch (pin) {
    case 18: case 19: case 21: case 22: case 23: case 25: case 26:
    case 27: case 32: case 33: case 34: case 35: case 36: case 39: return true;
    default: return false;
  }
}
bool RxOnlyUart::begin(int pin, bool invert) {
  if (!isRxCandidate(pin) || installed_ || uart_is_driver_installed(kPort)) return false;
  // The standalone firmware does not use Arduino HardwareSerial for UART1.
  // IDF's fresh UART1 context has tx_io_num/rts_io_num == -1. param_config and
  // driver_install do not attach TX pads; only the single RX is mapped below.
  uart_config_t config = {};
  config.baud_rate = 9600; config.data_bits = UART_DATA_8_BITS;
  config.parity = UART_PARITY_DISABLE; config.stop_bits = UART_STOP_BITS_1;
  config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE; config.source_clk = UART_SCLK_APB;
  if (uart_param_config(kPort,&config) != ESP_OK) return false;
  if (uart_driver_install(kPort,2048,0,16,&events_,0) != ESP_OK) return false;
  installed_ = true;
  if (!selectRx(pin, invert)) { stop(); return false; }
  uart_set_rx_full_threshold(kPort,32);
  uart_set_rx_timeout(kPort,3);
  return true;
}
bool RxOnlyUart::selectRx(int pin, bool invert) {
  if (!installed_ || !isRxCandidate(pin)) return false;
  gpio_config_t input = {};
  input.pin_bit_mask = 1ULL << pin;
  input.mode = GPIO_MODE_INPUT;
  input.pull_up_en = GPIO_PULLUP_DISABLE; input.pull_down_en = GPIO_PULLDOWN_DISABLE;
  input.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&input) != ESP_OK) return false;
  if (uart_set_pin(kPort,UART_PIN_NO_CHANGE,pin,UART_PIN_NO_CHANGE,
                   UART_PIN_NO_CHANGE) != ESP_OK) return false;
  // The pinned IDF 5.5.5 RX GPIO-matrix path enables input without a pull.
  // Explicitly keep output-capable RX pads floating; GPIO34..39 have no pulls.
  if (pin < 34 && gpio_set_pull_mode(static_cast<gpio_num_t>(pin),GPIO_FLOATING) != ESP_OK)
    return false;
  if (uart_set_line_inverse(kPort, invert ? UART_SIGNAL_RXD_INV : UART_SIGNAL_INV_DISABLE) != ESP_OK)
    return false;
  pin_ = pin;
  inverted_ = invert;
  uart_flush_input(kPort);
  xQueueReset(events_);
  return true;
}
int RxOnlyUart::read(uint8_t *data, size_t size, uint32_t waitMs) {
  return installed_ ? uart_read_bytes(kPort,data,size,pdMS_TO_TICKS(waitMs)) : 0;
}
bool RxOnlyUart::takeInputLoss() {
  if (!installed_) return false;
  uart_event_t event;
  bool lost = false;
  while (xQueueReceive(events_,&event,0) == pdTRUE) {
    if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
        event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) lost = true;
  }
  if (lost) uart_flush_input(kPort);
  return lost;
}
void RxOnlyUart::stop() {
  if (installed_) uart_driver_delete(kPort);
  installed_ = false; pin_ = -1; inverted_ = false; events_ = nullptr;
}
} // namespace plant
