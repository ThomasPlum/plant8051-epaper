# 顯示實作來源

原 `HelloWorld-HINK-SSD1619/` 未修改。新 SSD1619 驅動的初始化寄存器序列和兩個 70-byte LUT 來自該範例；不保留多灰階展示及大量示範圖片。原始檔 SHA256：

| 檔案 | SHA256 |
|---|---|
| EPaperDrive.cpp | B9BD080068F2A9B40402B644D9979F37D2FD152BC1F5144E88F0A48632AB3964 |
| EPaperDrive.h | 0FC8FE141C1C0F7FD889DBA557C85B33208862352EB63CC056CB1C68450943AA |
| GUI_Paint.cpp | 502FACAB4FE37F096F85C81D3100F2C7F6DC97ED7B5317F1CC5D4A21C9A990A3 |

新 canvas/parser/畫面與任務層為本專案實作；沒有複製原 GUI_Paint 的強制旋轉及鏡像邏輯。保留可選 180° 旋轉，實體朝向仍須四角測試。

官方核對資料：

- [Arduino-ESP32 3.3.12 release，ESP-IDF 5.5.5](https://github.com/espressif/arduino-esp32/releases/tag/3.3.12)
- [ESP-IDF 5.5.5 UART driver source](https://github.com/espressif/esp-idf/blob/v5.5.5/components/esp_driver_uart/src/uart.c)：新 UART context 的 pin 都是 -1；`uart_set_pin` 只對非負參數配置路由，RX GPIO-matrix 分支不掛輸出。
- [ESP32 GPIO 限制](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/gpio.html)
- [Noto Sans TC 官方字型來源](https://github.com/google/fonts/tree/main/ofl/notosanstc)：下載來源及 hash 另見 `font_source/SOURCE.txt`，授權見 `font_source/OFL.txt`。
