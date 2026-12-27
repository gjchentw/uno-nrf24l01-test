# 雙軟體 SPI nRF24L01+ 配對測試

此 sketch 使用一張 Arduino UNO 同時驅動兩片 nRF24L01+，並**兩片都改用一般數位腳位模擬 SPI（SOFT SPI）**。它可用於逐對測試多個未知狀態的模組，確認 SPI 暫存器讀寫與雙向無線封包收發。

此測試獨立於根目錄的 `uno-nrf24l01-test.ino`。根目錄原程式的 A Slot 硬體 SPI 路徑在實測中出現 payload 內容錯誤，因此本 sketch 特意令 A、B 兩個 Slot 都使用 SOFT SPI。本文件的通過結果不代表原硬體 SPI vs SOFT SPI 測試已通過。

## 測試條件

- 不需安裝外部函式庫；使用 Arduino 內建的 `SPI` 函式庫。
- 無線頻道 76（2476 MHz）、1 Mbps、-6 dBm。
- 5-byte 位址 `TEST1`、4-byte 固定封包、2-byte CRC。
- 關閉 Auto-Ack 與自動重傳。
- 先檢查兩片模組的 SPI 暫存器讀寫，再執行無線測試。
- 必須連續 3 輪的 A→B 與 B→A 封包內容都比對正確，才輸出 `PAIR PASS`。
- 通過後不釋放 D13，也不進入 L 燈無限閃爍；D13 在此 sketch 中是 A Slot 的 SOFT SPI SCK。程式會持續重複測試。

## 接線

兩片模組都必須接 **3.3V** 與 GND，且兩者共地。請勿將 nRF24L01+ 的 VCC 接到 UNO 的 5V。

| nRF24L01+ 腳位 | A Slot（SOFT SPI） | B Slot（SOFT SPI） |
| --- | --- | --- |
| VCC | UNO 3V3 | UNO 3V3 |
| GND | UNO GND | UNO GND |
| CE | D9 | D2 |
| CSN (CS) | D10 | D3 |
| SCK | D13 | D4 |
| MOSI | D11 | D5 |
| MISO | D12 | D6 |

> 建議在每片模組靠近 VCC/GND 處加接 10–47 µF 電容。若使用外部 3.3V 電源，其 GND 必須與 UNO GND 共地。更換或插拔接線前請先斷電。

## 正確使用 Guide

此 sketch 會在 `initRadio()` 完成 nRF24 的暫存器初始化，**不需要使用者手動設定暫存器**。請依以下順序操作：

1. **斷電接線**：依上方接線表連接兩片模組，確認 3.3V、GND 共地與電容；不要帶電插拔。
2. **燒錄並重置 UNO**：使用下方指令燒錄，上傳會重置 UNO。開啟 **115200 baud** 監控，等待 `DUAL SOFT SPI PAIR TEST` 訊息。
3. **讓 sketch 完成初始化**：`checkSpi()` 會先將 CE 拉 LOW 再讀寫暫存器，避免前一輪 RX 殘留 CE HIGH；`initRadio()` 會為兩片模組設定相同的頻道、速率、位址、payload 與 CRC。
4. **判讀結果**：先確認兩個 `SPI ... OK`，再等待 3 輪 A→B／B→A 測試。只有出現 `PAIR PASS` 才代表該次配對通過。
5. **更換模組**：先關閉序列埠監控並斷電，只更換 A Slot，B Slot 參考模組保持不動；重新連接 UNO 即可，不需每次重新燒錄。只有修改 sketch 或腳位設定時才需要重新上傳。

流程：`斷電接線 → 燒錄/重置 → 115200 監控 → SPI OK → 3 輪雙向 → PAIR PASS → 關閉監控並斷電 → 更換 A Slot`

> CE 與 RX/TX 切換由 sketch 負責：`startListening()` 會將 CE 設為 HIGH 進入 RX；`sendPacket()` 會先將 CE 設為 LOW、設定 TX 並寫入 payload，再產生發送 pulse。使用時不要在測試進行中手動改變 CE/CSN，也不要同時燒錄其他 nRF24 sketch。

## 編譯、上傳與監控

在 repo 根目錄執行（連接埠可依實際情況替換）：

```sh
arduino-cli compile --fqbn arduino:avr:uno ./dual-soft-spi-test
arduino-cli upload --fqbn arduino:avr:uno --port /dev/cu.usbserial-10 ./dual-soft-spi-test
arduino-cli monitor --port /dev/cu.usbserial-10 --config 115200
```

也可使用 Arduino IDE 開啟 `dual-soft-spi-test/dual-soft-spi-test.ino`，選擇 Arduino UNO 與正確連接埠後燒錄，再以 **115200 baud** 開啟序列埠監控。

## 訊息判讀

正常輸出範例：

```text
SPI 檢查 -> 模組A(SOFT): OK | 模組B(SOFT): OK
第 1 輪 -> A->B: OK | B->A: OK
第 2 輪 -> A->B: OK | B->A: OK
第 3 輪 -> A->B: OK | B->A: OK
>>> PAIR PASS: dual software SPI OK <<<
```

- `SPI 檢查 ... FAIL`：對應模組的基本 SPI 讀寫未通過。檢查 CE、CSN、SCK、MOSI、MISO 接線、3.3V 供電與共地。
- `PAIR FAIL`：SPI 可能正常，但無線封包未收到或內容不符。檢查供電穩定度、電容、天線、模組與接線；程式會約每秒重試。
- `PAIR PASS`：該次配對已連續 3 輪雙向通過。更換 A Slot 模組前請先斷電。

## 8 片模組輪測流程

1. 將 8 片模組分別標記為 #1–#8。
2. 先將兩片模組接入 A、B Slot，並完成上述燒錄與監控。
3. 若第一組測試通過，可保留其中一片作為 B Slot 的已知正常參考模組。
4. 斷電後，只更換 A Slot 的下一片未知模組，B Slot 參考模組保持不動。
5. 重新連接 UNO、開啟監控，記錄 SPI 與 3 輪雙向結果。
6. 重複步驟 4–5，直到每片模組都完成一次與參考模組的配對測試。
7. 若第一組無法建立參考模組，可先檢查接線與供電，或嘗試另一組模組配對。

## 本次實測結果

以下結果適用於**本雙軟體 SPI sketch**；模組編號依測試時的標記記錄。

| 模組 | 配對對象 | SPI | 3 輪雙向測試 | 結論 |
| --- | --- | --- | --- | --- |
| #1 | #2 | OK | A→B、B→A 全數 OK | 通過 |
| #2 | 參考模組 | OK | 與 #1 及後續模組全數 OK | 通過 |
| #3 | #2 | OK | A→B、B→A 全數 OK | 通過 |
| #4 | #2 | OK | A→B、B→A 全數 OK | 通過 |
| #5 | #2 | OK | A→B、B→A 全數 OK | 通過 |
| #6 | #2 | OK | A→B、B→A 全數 OK | 通過 |
| #7 | #2 | OK | A→B、B→A 全數 OK | 通過 |
| #8 | #2 | OK | A→B、B→A 全數 OK | 通過 |

## 已知限制

根目錄原程式的 A Slot 硬體 SPI 接收在 #1、#2、#3 上曾出現亂碼，且使用 RF24 參考庫對照時仍重現。因此，本 sketch 的目的是提供可重複的雙軟體 SPI 配對測試，並協助判斷模組本身；它不能用來宣稱原硬體 SPI 路徑正常。
