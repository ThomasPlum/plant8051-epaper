# plant8051-epaper

智慧植栽照護站（8051 微處理機期末專題）的**電子紙顯示端**：ESP32 驅動 400×300 SSD1619 黑白電子紙。

8051 主控板負責感測、刷卡、排程與澆水，透過 UART 把狀態封包送過來；ESP32 只接收、驗證封包並畫出畫面，不會控制 8051。

![18 頁畫面總覽](firmware_display/previews/pages-sheet.png)

## 畫面是怎麼畫的

- **沒有整張底圖**：每一頁都在執行時由程式畫出框線、圓角框、分隔線和文字（`firmware_display/src/pages.cpp` 的 `drawPage`）。
- **中文字**：ESP32 不渲染 TTF，所以用 `tools/generate_page_assets.py` 把 Noto Sans TC（字重 600）裡頁面有用到的字轉成 1-bit 點陣，分 15／18／24／28／32 px 存進 `src/page_assets.h`，顯示時逐字查表貼上。
- **圖示**：`tools/page_icons.py` 產生 18／36 px 點陣圖示。
- **數值與時間**：來自 8051 即時送來的封包。

## 資料夾

| 路徑 | 內容 |
|---|---|
| `firmware_display/` | Arduino 草稿碼：`src/` 畫面、封包解析、SSD1619 驅動；`tools/` 字型與圖示產生器；`previews/` 主機產生的預覽圖 |
| `shared/protocol.h`、`shared/protocol.c` | 與 8051 共用的封包格式與 CRC |
| `protocol.md` | 封包格式說明 |
| `tests/host/test_display.cpp` | 不接硬體的主機端測試（`firmware_display/test_host.ps1`） |

## 建置

Arduino CLI，核心 `esp32:esp32` 3.3.12（`firmware_display/sketch.yaml` 的 `esp32_3_3_12` profile）。在 repo 根目錄（Windows PowerShell）：

```powershell
.\firmware_display\build.ps1 -ArduinoCli <arduino-cli.exe> -ConfigFile <arduino-cli.yaml> -RxGpio 25 -RxInvert -PanelVerified -PartialVerified
```

腳本只編譯、不上傳。8051 的 P13 訊號經板上 SP3232 反相後接到 ESP32 GPIO25，所以要加 `-RxInvert`。

## 字型授權

Noto Sans TC 採 SIL Open Font License 1.1，見 `firmware_display/font_source/OFL.txt`；字型檔本身不放在 repo，下載來源見 `SOURCE.txt`。
