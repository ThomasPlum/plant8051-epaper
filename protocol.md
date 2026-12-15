# 8051 → 電子紙通訊 v1

外部線路走兩塊板的 RS-232 接收／發送電路，單向 9600、8N1。ESP32 的 UART RX GPIO 必須符合板內實際接線；這個參數不表示另外拉外線到 ESP32。GPIO 與電氣介面驗證記在 `docs/HARDWARE_VERIFIED.md`。

唯一程式定義為 `shared/protocol.h`、`shared/protocol.c`，兩端直接共用。完整 52-byte payload 表見 `IMPLEMENTATION_PLAN.md` 第 9 節。

```
61 bytes = A5 5A | 01 | 01 | 34 | seq[2] | payload[52] | CRC[2]
offset      0     2    3    4      5          7           59
```

多位元欄位為 little-endian；溫度是有號 16-bit、單位 0.1 °C。CRC-16/CCITT-FALSE：初值 FFFF、多項式 1021、不反射、不另 XOR；覆蓋 frame[2..58]，57 bytes。`123456789` 的 CRC 是 29B1。

| 欄位 | 數值對照，從 0 依序排列 |
|---|---|
| state | BOOT、IDLE、CONFIG、CHECK、WAIT_ADMIN、WAIT_TOUCH、RESERVE、RUNNING、SETTLE、FAULT |
| reason | NONE、SOIL_WET、DAY_LIMIT、LOW_WATER、SOIL_FAIL、TANK_FAIL、RTC_FAIL、EEPROM_FAIL、UNKNOWN_CARD、ADMIN_TIMEOUT、USER_STOP、SCHEDULE_PAUSED、NOT_CALIBRATED、HARDWARE、INVALID_INPUT |
| source | NONE、SCHEDULE、SMALL、LARGE、TOUCH |
| card | UNKNOWN、SMALL、LARGE、PAUSE、ADMIN |
| light | UNKNOWN、DARK、BRIGHT |

`flags` 的 bit 0/1/2 分別為泵開啟、排程暫停、當次授權；`validity` 的 bit 0/1/2/3/4 分別為 RTC、土壤、水位、DHT、光線。其餘位元必須為 0。無效土壤、水位、濕度一律是 255，無效光線是 0；無效溫度由 validity 判斷，不能把 0 °C 當作錯誤標記。

傳送端每秒送完整快照，狀態／原因／選單變化可提前送。剩餘時間一律由同一份快照 `target_ms-run_ms` 計算。普通額度是 120 秒；`day_ms` 可以因管理授權超出，接收端不把超額當損壞，也不自行決定可否澆水。

接收端檢查 CRC、版本、長度、枚舉、位元、百分比與無效標記、日期範圍、時段不重複、交易進度以及泵狀態一致性。完整日期支援 2000～2099；有效水位距離 20～4000 mm；交易總時間不超過 30000 ms。`PP_UI_STEP` 支援 0～21，與 `core/app.h` 的 UI_COUNT～UI_SAVE 一致。

串流 parser 會跳過雜訊、在錯誤包內重新尋找同步點，半包超過 250 ms 丟棄。相同 seq 與 uptime 的重複包不延長資料新鮮度；8051 重啟及序號回繞可以重新同步。沒有 ACK、沒有 ESP32 回傳的水泵指令。

電子紙顯示的是上次回報狀態，時間戳必須常駐。超過 5 秒沒有新包時，顯示端在下一個可刷新機會標出資料中斷；屏幕斷電或刷新故障仍可能保留舊畫面，實際控制狀態看 8051 的 LCD。
