# nRF24L01+ Hardware SPI 開發 Guide（給 AGENT 參考）

這份文件可複製到其他 Arduino 或嵌入式專案，提供 nRF24L01+ **hardware SPI** 的正確開發、初始化與驗證流程。它也適用於需要把本批 nRF24L01+ 模組移植到其他專案時的檢查依據。

本 Guide 的重點不是「hardware SPI 一定比較快」，而是：先確認 SPI 周邊與腳位，再管理 **CE／CSN狀態**、初始化與讀回，最後以已知正常參考模組驗證雙向 RF。

> 本 repo 的實測發現：RX 模式可能留下 `CE=HIGH`，若直接在這個狀態下讀 RX payload，hardware SPI 曾出現 payload 內容錯誤。因此，`checkSpi()` 與 `readPacket()` 都必須主動把 CE 拉 LOW。soft SPI 通過不能用來證明 hardware SPI 也正常。

## 1. 移植前必須確認的條件

開始修改前，AGENT應先確認：

- 目標 MCU、開發板與 nRF24L01+ 的確切晶片／模組版本。
- 電源為 **3.3V**，所有 GND 共地；不要把 nRF24L01+ 的 VCC 接到 5V。
- hardware SPI 的 SCK、MOSI、MISO 腳位，以及每片模組獨立的 CSN、CE 腳位。
- SPI 模式為 **mode 0、MSB first**，clock speed 與目標硬體相容。
- 兩個通信節點的頻道、資料速率、位址寬度、位址、payload 模式與 CRC 設定相容。
- 已讀現有驅動程式，且沒有覆蓋無關的修改。

建議在每片模組靠近 VCC/GND 處加接 **10–47 µF** 電容。更換模組、插拔接線或交換位置前，先關閉序列埠監控並斷開電源。

## 2. UNO 參考腳位（僅供參考，不是萬用映射）

本 repo 的 UNO 接法是：

| nRF24L01+ 腳位 | A Slot：hardware SPI | B Slot：software SPI |
| --- | --- | --- |
| VCC | UNO 3V3 | UNO 3V3 |
| GND | UNO GND | UNO GND |
| CE | D9 | D2 |
| CSN | D10 | D3 |
| SCK | D13 | D4 |
| MOSI | D11 | D5 |
| MISO | D12 | D6 |

UNO 的 hardware SPI 腳位固定為 D11–D13；其他 MCU 不可直接套用這個表。移植時應把腳位集中在 config 或 constructor，不要到處 hardcode。

## 3. CE 與 CSN 是不同的訊號

- **CSN**：SPI 的選片訊號，整個指令與資料 transaction 期間必須為 LOW。
- **CE**：nRF24 的 RF 模式控制訊號，影響 RX／TX 與 power state。

不要把兩者混為同一個「使能」腳位。 特別在以下情況，必須明確設定 CE：

1. 存取或修改配置暫存器前。
2. 進入 RX 前。
3. 進入 TX、寫入 TX payload 前。
4. **讀取 RX payload 前**。
5. 每次測試結束後，不要假設 CE 仍保持原狀態。

本 repo 的防禦性規則是：在 `checkSpi()`、`initRadio()`、`startListening()`、`sendPacket()` 與 `readPacket()` 的適當位置都主動寫入 CE LOW，再依 RX/TX 流程把 CE 拉 HIGH。

## 4. Hardware SPI transaction 正確寫法

Arduino UNO 的參考實作使用：

```cpp
void csnLow() {
  if (useHwSpi) {
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  }
  digitalWrite(csnPin, LOW);
}

void csnHigh() {
  digitalWrite(csnPin, HIGH);
  if (useHwSpi) {
    SPI.endTransaction();
  }
}
```

一次 transaction 的順序必須是：

```text
CSN HIGH（ idle ）
→ SPI.beginTransaction(mode 0, MSB first)
→ CSN LOW
→ 傳送指令
→ 傳送或讀取所有資料位元組
→ CSN HIGH
→ SPI.endTransaction()
```

注意：

- 不要在指令與 payload 之間拉高 CSN。
- 不要在一次多位元組 address／payload 傳輸中重複開啟 transaction。
- `SPI.begin()` 只需在初始化時呼叫一次；不要在每次讀寫之間呼叫 `SPI.end()`。
- 只有確定要釋放 D13 等硬體 SPI 腳位時，才呼叫 `SPI.end()`。本 repo 的 pair tester 不使用原程式的 LED 無限迴圈，也不在測試過程中釋放 D13。

## 5. 常用指令與暫存器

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

多位元組讀取必須在同一個 CSN LOW 期間完成，例如：

```cpp
csnLow();
spiTransfer(CMD_R_REGISTER | (reg & 0x1F));
for (uint8_t i = 0; i < len; i++) {
  buf[i] = spiTransfer(0xFF);
}
csnHigh();
```

本 repo 曾用 5-byte 地址 `TEST1` 做讀回檢查，讀到的位元組為 `54 45 53 54 31`（ASCII `TEST1`），可作為多位元組 hardware SPI transaction 的參考案例；移植後仍須重新驗證目標硬體。

## 6. 正確的初始化順序

1. 確認 CE=LOW、CSN=HIGH，並檢查腳位方向與 3.3V 供電。
2. hardware SPI 呼叫 `SPI.begin()`；不要自行假設其他 MCU 的 SPI 腳位。
3. 在 CE=LOW 時寫入配置，先保持 power-down，再依需求開啟。
4. 設定兩個節點相同的 RF 參數：頻道、速率、發射功率、位址、payload 與 CRC。
5. 清除 STATUS flags，並執行 FLUSH_TX、FLUSH_RX。
6. **讀回關鍵暫存器**，不要只因為寫入函式沒有錯誤就假設成功。

本 repo 的測試參數範例如下；這是本次實測配置，不是所有晶片的萬用值：

```cpp
digitalWrite(cePin, LOW);
writeReg(REG_CONFIG,     0x0C); // 2-byte CRC，先保持 power down
writeReg(REG_EN_AA,      0x00); // Auto-Ack disabled
writeReg(REG_EN_RXADDR,  0x01); // RX pipe 0 enabled
writeReg(REG_SETUP_AW,   0x03); // 5-byte address
writeReg(REG_SETUP_RETR, 0x00); // retries disabled
writeReg(REG_RF_CH,      76);   // 2476 MHz
writeReg(REG_RF_SETUP,   0x04); // repo test setting; verify for the exact variant
writeRegBuf(REG_RX_ADDR_P0, TEST_ADDR, 5);
writeRegBuf(REG_TX_ADDR,     TEST_ADDR, 5);
writeReg(REG_RX_PW_P0,   4);
writeReg(REG_STATUS,     0x70);
sendCmd(CMD_FLUSH_TX);
sendCmd(CMD_FLUSH_RX);
```

固定長度 payload 時，`RX_PW_P0` 必須與實際讀取長度一致。動態 payload 需要另外正確設定 FEATURE/DYNPD，不可直接套用固定 payload 流程。

## 7. CE、RX 與 TX 的狀態規則

### checkSpi()

```cpp
bool checkSpi() {
  digitalWrite(cePin, LOW); // 前一輪 RX 可能留下 CE HIGH
  writeReg(REG_RF_CH, RF_CHANNEL);
  uint8_t ch = readReg(REG_RF_CH);
  writeReg(REG_SETUP_AW, 0x03);
  uint8_t aw = readReg(REG_SETUP_AW);
  return (ch == RF_CHANNEL) && (aw == 0x03);
}
```

### startListening()

先 CE=LOW，設定 `PWR_UP=1、PRIM_RX=1`，清除 flags 並 flush RX；等待 power-up／RX 啟動所需時間後，再把 CE 設為 HIGH。repo 的 2 ms 與 150 µs 延遲是本次測試範例，移植時應依 datasheet 與目標硬體確認。

### sendPacket()

先 CE=LOW，設定 `PWR_UP=1、PRIM_RX=0`，清除 flags、flush TX，再寫入 TX payload。Auto-Ack 關閉的 single-packet 測試可使用大於 10 µs 的 CE pulse；Auto-Ack／ESB 開啟時，必須依 datasheet 維持 CE 並處理 TX_DS／MAX_RT，不能直接套用無 ACK 的 pulse 流程。

### readPacket()

**關鍵修復：在 CSN LOW 前先把 CE 拉 LOW。**

```cpp
void readPacket(uint8_t* buf, uint8_t len) {
  digitalWrite(cePin, LOW); // RX 模式可能留下 CE HIGH
  csnLow();
  spiTransfer(CMD_R_RX_PAYLOAD);
  for (uint8_t i = 0; i < len; i++) {
    buf[i] = spiTransfer(0xFF);
  }
  csnHigh();
  writeReg(REG_STATUS, 0x40); // 清除 RX_DR
}
```

這個修復是針對本 repo 實測的 RX 殘留狀態而加入；其他專案移植時也應保留明確的 CE 狀態管理，並用 loopback／known-good reference驗證，不要只依賴「soft SPI 通過」的結果。

## 8. 先驗證 SPI，再驗證 RF

### 步驟 A：單一模組 SPI 檢查

對每片模組分別執行：

1. CE=LOW、CSN=HIGH。
2. 寫入已知值到 RF_CH，讀回並比對。
3. 寫入 SETUP_AW，讀回並比對。
4. 進一步讀回 CONFIG、RX_PW_P0 與多位元組地址，確認 transaction 沒有位元或位元組錯位。
5. 只有讀回正確，才進入 RF 測試。

### 步驟 B：loopback／已知正常參考模組

- 若有 loopback 測試，必須記錄實際連接方式、SPI clock 與測試範圍。本 repo 在 1 MHz 與 125 kHz 的 loopback 均通過，但這不能取代後續 RF 雙向測試。
- 選一片已知正常的模組作為參考。本批次以 **#2** 作為參考模組。
- 先完成 A/HW、B/SW 的配對，再實體交換兩片模組本體，完成 A=#2/HW、B=待測/SW 等另一個角色方向。
- 每個方向都執行 **3輪**，每輪都必須比對 A→B 與 B→A 的 payload 內容。

### 步驟 C：失敗時隔離問題

| 現象 | 優先檢查 |
| --- | --- |
| SPI FAIL | CE、CSN、SCK、MOSI、MISO 接線與方向、3.3V 供電、共地、SPI mode/clock、CSN transaction |
| SPI OK 但沒收到封包 | CE/RX/TX狀態、頻道、位址、payload 模式、CRC、供電穩定度、天線 |
| 收到亂碼 payload | 先檢查 `readPacket()` 前 CE 是否為 LOW、CSN 是否覆蓋整個 transaction、固定／動態 payload 長度、原始位元組與 STATUS/FIFO_STATUS |
| 只有單一方向失敗 | 實體交換模組或改用已知正常參考模組，區分模組、Slot 與發送／接收路徑 |
| soft SPI 正常但 hardware SPI 失敗 | 檢查 hardware pin mapping、SPI 周邊、mode/clock 與 CE狀態；soft SPI 成功不能證明 hardware SPI 正常 |

不要只寫「模組壞了」。應記錄實際接線、模組編號、角色方向、SPI 結果、每輪兩個方向的結果，以及原始 payload／狀態暫存器。

## 9. 本批 #1–#8 的驗證結論

完整表格請見 [nrf24-role-swap-results.md](nrf24-role-swap-results.md)。

- #1、#2、#4、#5、#6、#7、#8 均完成兩個角色方向，且 SPI 與 3輪雙向測試通過。
- #3 在要求的 **A/HW** 與 **B/SW** 方向均失敗，標為待檢修，不計入通過。
- #3 曾在 **A/SOFT＋#2 B/SOFT** 的雙軟體 SPI 交叉檢查中通過，這只能作為進一步檢查模組介面的線索，不能取代角色交換矩陣。
- 最後一次實體接線為 **A=#2/HW、B=#8/SW**。

## 10. AGENT 執行檢查清單

在修改或除錯 nRF24 hardware SPI 驅動時，AGENT應依序確認：

- [ ] 已確認 MCU、腳位、電壓與 nRF24 晶片版本。
- [ ] 已讀現有驅動，且沒有覆蓋無關的修改。
- [ ] CE、CSN、SCK、MOSI、MISO 的初始方向與位準正確。
- [ ] Hardware SPI 是 mode 0、MSB first，且 CSN 覆蓋整個 transaction。
- [ ] 初始化後有讀回驗證，不只假設寫入成功。
- [ ] CE 在配置暫存器存取前為 LOW。
- [ ] `readPacket()` 在讀取 payload 前主動將 CE 拉 LOW。
- [ ] RX/TX 切換符合 datasheet，Auto-Ack 與重傳流程沒有混用。
- [ ] 兩個節點的頻道、速率、位址、payload 與 CRC 相容。
- [ ] 先完成單一模組 SPI 測試，再做 loopback／known-good reference與雙向 RF 測試。
- [ ] 每個角色方向都記錄 3輪 A→B／B→A 結果，不只記錄單一接法。
- [ ] 失敗時記錄原始 payload、STATUS/FIFO_STATUS 與實際接線。
- [ ] 最終報告明確區分 hardware SPI、software SPI 與 RF驗證結果。
- [ ] 編譯與實際測試結果已回報；沒有執行的項目不宣稱為通過。

## 11. 本 repo 的參考實作

- 根目錄原始測試：`uno-nrf24l01-test.ino`（包含 `checkSpi()` 與 `readPacket()` 的 CE-LOW修復）。
- 角色交換 pair tester：`hw-sw-pair-test/hw-sw-pair-test.ino`。
- pair tester 使用說明：`hw-sw-pair-test/README.md`。
- 本批實測結果：`docs/nrf24-role-swap-results.md`。
- software SPI 對照 Guide：`docs/nrf24-soft-spi-agent-guide.md`。
- 雙軟體 SPI 測試：`dual-soft-spi-test/dual-soft-spi-test.ino` 與其 README。

這些是本 repo 的參考實作；移植到其他專案時，仍須重新確認目標硬體並執行驗證。
