# nRF24L01+ Soft SPI 開發 Guide（給 AGENT 參考）

這份文件可複製到其他 Arduino 或嵌入式專案，提供 nRF24L01+ **software SPI（bit-banged SPI）** 的開發、初始化與驗證流程。它不是某個開發板或腳位配置的專屬文件；實際腳位、電壓與晶片版本都必須先確認。

## 1. 使用範圍與前置條件

適用情境：

- 一個 MCU 需要驅動兩片或多片 nRF24L01+，但不希望依賴硬體 SPI。
- 需要先確認模組的 SPI 暫存器讀寫，再驗證無線雙向收發。
- 需要把驅動邏輯移植到其他專案，並讓 AGENT 依相同檢查流程工作。

開始前必須確認：

- MCU 的 I/O 電壓與 nRF24L01+ 的 **3.3V 電源／邏輯電平**相容；不要把 VCC 接到 5V。
- 模組是 nRF24L01+、nRF24L01，或其他相容晶片；不同晶片版本的暫存器與保留位元可能不同。
- SCK、MOSI、MISO、CSN、CE 的腳位與方向已定義。
- 兩片通信節點使用相同的頻道、資料速率、位址寬度、位址、payload 模式與 CRC 設定。

> 建議在每片模組靠近 VCC/GND 處加接 10–47 µF 電容，並確保所有 GND 共地。更換接線前先斷電。

## 2. Soft SPI 的腳位與初始狀態

每片模組都需要 CE 與 CSN。SCK、MOSI、MISO 可以共用，但必須透過各自的 CSN 依序存取；若要同時獨立驅動，才需要為每片模組準備獨立的 SPI 腳位。

典型初始狀態：

| 訊號 | 初始方向 | 初始位準 | 原因 |
| --- | --- | --- | --- |
| SCK | OUTPUT | LOW | SPI mode 0 的 idle clock |
| MOSI | OUTPUT | LOW | 避免不必要的資料變化 |
| MISO | INPUT | — | 由模組驅動 |
| CSN | OUTPUT | HIGH | 預設不選中模組 |
| CE | OUTPUT | LOW | 預設不在 RX 或 TX 模式 |

**不要假設腳位方向正確。** 在第一次存取前，應檢查 `pinMode()` 與實際埠方向；MISO 必須是 input，SCK、MOSI、CSN、CE 必須是 output。

## 3. Soft SPI 傳輸原語

nRF24L01+ 使用 **SPI mode 0、MSB first**。下面是可移植的基本實作範例；延遲只是起始值，實際時序應依 MCU、接線與示波器／邏輯分析儀驗證：

```cpp
uint8_t softTransfer(uint8_t data) {
  uint8_t rx = 0;

  for (uint8_t i = 0; i < 8; i++) {
    // SCK 低電平時先穩定 MOSI。
    digitalWrite(mosiPin, (data & 0x80) ? HIGH : LOW);
    data <<= 1;
    delayMicroseconds(2);

    digitalWrite(sckPin, HIGH);
    delayMicroseconds(2);

    rx <<= 1;
    if (digitalRead(misoPin)) rx |= 1;

    digitalWrite(sckPin, LOW);
  }
  return rx;
}
```

一次 SPI transaction 的順序必須是：

```text
CSN LOW → 傳送指令 → 傳送／讀取資料位元組 → CSN HIGH
```

CSN 必須在整個指令與資料期間保持 LOW。不要在指令與 payload 之間自行拉高 CSN，也不要省略最後的 CSN HIGH。

## 4. 常用指令與暫存器

| 項目 | 值／用途 |
| --- | --- |
| R_REGISTER | `0x00 \| (reg & 0x1F)` |
| W_REGISTER | `0x20 \| (reg & 0x1F)` |
| R_RX_PAYLOAD | `0x61` |
| W_TX_PAYLOAD | `0xA0` |
| FLUSH_TX | `0xE1` |
| FLUSH_RX | `0xE2` |
| CONFIG | `0x00` |
| EN_AA | `0x01` |
| EN_RXADDR | `0x02` |
| SETUP_AW | `0x03` |
| SETUP_RETR | `0x04` |
| RF_CH | `0x05` |
| RF_SETUP | `0x06` |
| STATUS | `0x07` |
| RX_ADDR_P0 | `0x0A` |
| TX_ADDR | `0x10` |
| RX_PW_P0 | `0x11` |
| FIFO_STATUS | `0x17` |

實作時應使用命名常數，不要到處寫死數字。對於固定長度 payload，RX_PW_P0 必須與實際要讀取的 payload 長度一致；對於動態 payload，則必須正確設定 FEATURE/DYNPD 並讀取 payload width。

## 5. 正確的 nRF24 初始化順序

1. **斷電或確保 CE=LOW、CSN=HIGH**，確認腳位方向與電源。
2. 等待模組上電穩定時間；不要立即假設第一個寫入一定成功。
3. 以 CE=LOW 寫入配置暫存器。可先將 CONFIG 設為 power-down，再依需求開啟。
4. 設定兩個節點相同的參數，例如：
   - 頻道、資料速率、發射功率（PA level）。
   - 位址寬度與 RX/TX 位址。
   - 固定或動態 payload，以及 payload length。
   - CRC 長度。
   - Auto-Ack 與重傳是否啟用；兩邊必須相容。
5. 清除 STATUS flags，並執行 FLUSH_TX、FLUSH_RX。
6. **讀回關鍵暫存器驗證寫入**，例如 RF_CH、SETUP_AW、CONFIG、RX_PW_P0。不要只因為寫入函式沒有回傳錯誤就假設已成功。

下面是本 repo 測試使用的參數範例，**不是所有晶片的萬用值**：

```cpp
// Configuration example; verify against the exact module variant.
writeReg(REG_CONFIG,     0x0C); // 2-byte CRC，先保持 power down
writeReg(REG_EN_AA,      0x00); // Auto-Ack disabled
writeReg(REG_EN_RXADDR,  0x01); // RX pipe 0 enabled
writeReg(REG_SETUP_AW,   0x03); // 5-byte address
writeReg(REG_SETUP_RETR, 0x00); // retries disabled
writeReg(REG_RF_CH,      76);   // 2476 MHz
writeReg(REG_RF_SETUP,   0x04); // example: 1 Mbps, -6 dBm
writeRegBuf(REG_RX_ADDR_P0, address, 5);
writeRegBuf(REG_TX_ADDR,     address, 5);
writeReg(REG_RX_PW_P0,   4);
writeReg(REG_STATUS,     0x70);
sendCmd(CMD_FLUSH_TX);
sendCmd(CMD_FLUSH_RX);
```

> 特別注意 RF_SETUP 的保留位元與 LNA 位元。不要把其他相容晶片或客製模組的位元直接套用到 nRF24L01+；先確認 datasheet 與實測讀回值。

## 6. CE、RX 與 TX 的狀態規則

CE 是 nRF24 最容易被忽略的狀態控制：

- **設定或初始化配置暫存器前，CE 應為 LOW。** 前一輪 RX 可能留下 CE=HIGH，此時再寫配置可能造成假性的 SPI 或行為異常。
- **RX：**設定 PWR_UP=1、PRIM_RX=1，清除 flags／flush RX，等待 power-up／standby 所需時間，再將 CE 設為 HIGH。
- **TX：**先將 CE 設為 LOW，設定 PWR_UP=1、PRIM_RX=0，清除 flags／flush TX，寫入 TX payload，再依模式產生 CE pulse。
- **Auto-Ack 關閉的 single-packet 測試**可使用大於 10 µs 的 CE pulse；**Auto-Ack／ESB 開啟時**，必須依 datasheet 維持適當的 CE，並等待 TX_DS 或 MAX_RT，不能直接套用無 ACK 的 pulse 流程。
- 每次結束一輪測試後，不要假設 CE 仍為 LOW。下一輪設定暫存器前主動拉 LOW。

建議將狀態寫成明確的函式，不要在多個地方散落 `digitalWrite(cePin, ...)`：

```text
checkSpi()       → CE LOW → 暫存器讀寫驗證
startListening() → 設定 RX → CE HIGH
sendPacket()     → CE LOW → 設定 TX → payload → CE pulse → 等待狀態
```

## 7. 先驗證 SPI，再驗證 RF

### 步驟 A：單一模組 SPI 檢查

對每片模組分別執行：

1. CE=LOW、CSN=HIGH。
2. 寫入一個已知值到 RF_CH。
3. 讀回並比對。
4. 寫入 SETUP_AW，讀回並比對。
5. 只有兩個讀回都正確，才進入 RF 測試。

### 步驟 B：已知正常參考模組的雙向測試

1. 選一片已驗證正常的模組作為 B Slot 參考。
2. 將待測模組接到 A Slot，兩邊使用相同的 RF 參數。
3. 傳送兩組不同的 payload：A→B 與 B→A。
4. 連續進行 3 輪，每輪都比對 payload 內容。
5. 只要任一方向或任一輪失敗，就不能宣告配對完全通過。

### 步驟 C：失敗時隔離問題

- **SPI FAIL**：檢查 CE、CSN、SCK、MOSI、MISO 接線、腳位方向、3.3V 供電與共地。
- **SPI OK 但沒收到封包**：檢查 CE/RX 狀態、頻道、位址、payload 模式、CRC、供電與天線。
- **收到亂碼 payload**：檢查 soft SPI 的 MISO 取樣時序、CSN transaction、固定／動態 payload 設定，以及供電與訊號完整性；不要只看 PASS/FAIL。
- **只有單一方向失敗**：交換模組或改用已知正常參考模組，區分是模組、Slot 還是發送／接收路徑的問題。
- **soft SPI 正常但 hardware SPI 失敗**：soft SPI 的通過不能證明 hardware SPI 正常；應檢查 hardware pin mapping、SPI mode/clock、開發板的 SPI 周邊與訊號完整性。

## 8. AGENT 執行檢查清單

在修改或除錯 nRF24 驅動時，AGENT 應依序確認：

- [ ] 已確認 MCU、腳位、電壓與 nRF24 晶片版本。
- [ ] 已讀現有驅動，且沒有覆蓋無關的修改。
- [ ] CE、CSN、SCK、MOSI、MISO 的初始方向與位準正確。
- [ ] Soft SPI 是 mode 0、MSB first，且 CSN 覆蓋整個 transaction。
- [ ] 初始化後有讀回驗證，不只假設寫入成功。
- [ ] CE 在配置前為 LOW，RX/TX 切換符合 datasheet。
- [ ] 兩個節點的頻道、速率、位址、payload 與 CRC 相容。
- [ ] 先完成單一模組 SPI 測試，再做雙向 RF 測試。
- [ ] 使用已知正常參考模組，並記錄每輪兩個方向的結果。
- [ ] 失敗時記錄原始 payload、STATUS/FIFO_STATUS 與實際接線，不只寫「模組壞了」。
- [ ] 最終報告明確區分 soft SPI 驗證結果與 hardware SPI 驗證結果。

## 9. 移植到其他專案時的注意事項

- 將腳位集中在 config／constructor，不要到處 hardcode UNO 的 D2–D13。
- 若 MCU 沒有 Arduino `digitalWrite()`，可將同一個 bit-bang 原語對應到 GPIO register 操作，但必須保持 mode 0 的邊沿與取樣順序。
- 不要假設其他開發板的硬體 SPI 腳位或電氣特性與 UNO 相同。
- 若需要同時使用硬體 SPI 與 soft SPI，要明確規劃共用匯流排、CSN 與腳位方向，避免兩個驅動互相干擾。
- 本 repo 的參考實作：`dual-soft-spi-test/dual-soft-spi-test.ino`；使用與接線說明：`dual-soft-spi-test/README.md`。這些是範例，移植時仍須重新驗證目標硬體。
