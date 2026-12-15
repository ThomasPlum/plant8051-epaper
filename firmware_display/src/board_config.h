#ifndef PLANT_DISPLAY_BOARD_CONFIG_H
#define PLANT_DISPLAY_BOARD_CONFIG_H
// Set only after docs/HARDWARE_VERIFIED.md records the measured RX route.
#ifndef DISPLAY_UART_RX_GPIO
#define DISPLAY_UART_RX_GPIO (-1)
#endif
#ifndef DISPLAY_UART_RX_INVERT
#define DISPLAY_UART_RX_INVERT 0
#endif
// These pins are from the active supplied .ino, not proof of the PCB schematic.
#define DISPLAY_EPD_CS 15
#define DISPLAY_EPD_RST 16
#define DISPLAY_EPD_DC 4
#define DISPLAY_EPD_BUSY 17
#define DISPLAY_EPD_CLK 14
#define DISPLAY_EPD_DIN 13
#ifndef DISPLAY_EPD_BUSY_HIGH
#define DISPLAY_EPD_BUSY_HIGH 1
#endif
#ifndef DISPLAY_ROTATE_180
#define DISPLAY_ROTATE_180 0
#endif
// 2026-12-01 SELFTEST：僅翻 X 時「左下 0,299」出現在右上，面板轉 180° 後正常。
// 據此推論面板原始方向為上下鏡像，寫入 RAM 時預設僅翻 Y。
#ifndef PANEL_MIRROR_X
#define PANEL_MIRROR_X 0
#endif
#ifndef PANEL_MIRROR_Y
#define PANEL_MIRROR_Y 1
#endif
// Defaults compile safely without touching the unverified panel or UART route.
// Send SELFTEST via the USB console to run a deliberate one-shot panel check.
#ifndef DISPLAY_PANEL_VERIFIED
#define DISPLAY_PANEL_VERIFIED 0
#endif
#ifndef DISPLAY_PARTIAL_VERIFIED
#define DISPLAY_PARTIAL_VERIFIED 0
#endif
#define DISPLAY_IDLE_REFRESH_MS 60000u
#define DISPLAY_RUNNING_REFRESH_MS 10000u
#define DISPLAY_STALE_MS 60000u
#endif
