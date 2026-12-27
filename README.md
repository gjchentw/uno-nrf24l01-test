# uno-nrf24l01-test

使用一張 Arduino UNO 交叉測試兩片 nRF24L01+：模組 A 使用 UNO 的硬體 SPI，模組 B 使用一般數位腳位模擬 SPI。此測試可確認兩片模組的 SPI 暫存器讀寫，以及兩者之間的雙向無線收發。

## 功能與測試條件

- 不需安裝外部函式庫；使用 Arduino IDE 內建的 `SPI` 函式庫。
- 先分別檢查兩片模組的 SPI 暫存器讀寫，再進行無線測試。
- 無線設定：頻道 76（2476 MHz）、1 Mbps、-6 dBm、5-byte 位址、4-byte 固定封包、2-byte CRC；關閉 Auto-Ack。
- 連續測試 3 輪，每輪都必須通過 A→B 與 B→A 封包比對，才算完全通過。
- 完全通過後，程式呼叫 `SPI.end()` 釋放 D13，UNO 內建 L 燈以 200 ms 間隔持續閃爍。

## 接線

兩片模組都接 UNO 的 **3.3V** 與 GND。模組 A 使用硬體 SPI（D11–D13）；模組 B 使用軟體 SPI（D4–D6）。

```text
                         Arduino UNO
                    +-------------------+
                    |                   |
     3.3V ----------| 3V3          D13  |---------- SCK      [模組 A: HW SPI]
     GND -----------| GND          D12  |---------- MISO     [模組 A]
                    |              D11  |---------- MOSI     [模組 A]
                    |              D10  |---------- CSN      [模組 A]
                    |               D9  |---------- CE       [模組 A]
                    |                   |
                    |               D6  |---------- MISO     [模組 B: SOFT SPI]
                    |               D5  |---------- MOSI     [模組 B]
                    |               D4  |---------- SCK      [模組 B]
                    |               D3  |---------- CSN      [模組 B]
                    |               D2  |---------- CE       [模組 B]
                    |                   |
                    +-------------------+

       模組 A (nRF24L01+)                模組 B (nRF24L01+)
       VCC  -> UNO 3.3V                  VCC  -> UNO 3.3V
       GND  -> UNO GND                   GND  -> UNO GND
```

| nRF24L01+ 腳位 | 模組 A（硬體 SPI） | 模組 B（軟體 SPI） |
| --- | --- | --- |
| VCC | UNO 3.3V | UNO 3.3V |
| GND | UNO GND | UNO GND |
| CE | D9 | D2 |
| CSN (CS) | D10 | D3 |
| SCK | D13 | D4 |
| MOSI | D11 | D5 |
| MISO | D12 | D6 |

> **供電注意：** nRF24L01+ 使用 3.3V，請勿將 VCC 接到 UNO 的 5V。建議在每片模組的 VCC 與 GND 之間、靠近模組處加接 10–47 µF 電容；若使用外部 3.3V 電源，電源地必須與 UNO GND 共地。

## 使用方式

1. 依照上表接妥兩片模組，確認供電為 3.3V 且共地。
2. 使用 Arduino IDE 開啟 `uno-nrf24l01-test.ino`，選擇 Arduino UNO 與正確連接埠後燒錄。
3. 開啟序列埠監控視窗，設定為 **115200 baud**。
4. 觀察 SPI 狀態與每輪 A→B、B→A 的結果。若 3 輪皆雙向成功，內建 L 燈會開始持續閃爍。

## 訊息判讀與排查

- `SPI 檢查 ... FAIL`：該模組的基本 SPI 暫存器讀寫未通過。檢查 CE、CSN、SCK、MOSI、MISO 接線、供電與共地；程式會約每秒重試。
- `SPI ... OK` 但任一方向顯示 `FAIL`：SPI 可讀寫，但無線封包未收到或內容不符。檢查兩片模組的 3.3V 供電穩定度、天線及接線；程式會約每秒重試整組測試。
- `A->B: OK`、`B->A: OK`：該輪兩個方向的封包內容都比對正確。必須連續完成的 3 輪均雙向成功才會進入通過狀態。

## 雙軟體 SPI 配對測試

如需以兩片皆使用軟體 SPI 的方式輪測多個 nRF24L01+ 模組，請參考 [dual-soft-spi-test/README.md](dual-soft-spi-test/README.md)，其中包含接線、Arduino CLI 指令、8 片輪測流程與實測結果。

## HW/SW 角色交換配對測試

如需驗證每片模組在 hardware SPI 與 software SPI 兩個角色下的表現，請參考 [hw-sw-pair-test/README.md](hw-sw-pair-test/README.md)。每次配對需完成兩個方向，並實體交換模組本體後重測。

## 實測結果與開發 Guide

- [#1–#8 HW/SW 角色交換驗證結果](docs/nrf24-role-swap-results.md)
- [nRF24L01+ Hardware SPI 開發 Guide](docs/nrf24-hw-spi-agent-guide.md)
- [nRF24L01+ Soft SPI 開發 Guide](docs/nrf24-soft-spi-agent-guide.md)
