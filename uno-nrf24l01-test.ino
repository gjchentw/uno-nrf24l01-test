/*
 * 單片 Arduino UNO 交叉測試兩片 nRF24L01+ (HW SPI vs SOFT SPI)
 * - 免安裝外部函式庫，直接燒錄即可使用
 * - 測試通過條件：連續 3 輪「A->B」與「B->A」雙向封包比對皆正確
 * - 通過後會釋放 D13 (SPI.end) 並讓內建 L 燈持續閃爍不停
 * - 可開啟序列埠監控視窗 (115200 baud) 查看詳細哪一片故障
 */

#include <SPI.h>

// ===== 模組 A (HW SPI) 腳位 =====
#define A_CE   9
#define A_CSN  10
// HW SPI 固定使用: MOSI=D11, MISO=D12, SCK=D13

// ===== 模組 B (SOFT SPI) 腳位 =====
#define B_CE   2
#define B_CSN  3
#define B_SCK  4
#define B_MOSI 5
#define B_MISO 6

// ===== nRF24L01+ 暫存器與指令定義 =====
#define REG_CONFIG      0x00
#define REG_EN_AA       0x01
#define REG_EN_RXADDR   0x02
#define REG_SETUP_AW    0x03
#define REG_SETUP_RETR  0x04
#define REG_RF_CH       0x05
#define REG_RF_SETUP    0x06
#define REG_STATUS      0x07
#define REG_RX_ADDR_P0  0x0A
#define REG_TX_ADDR     0x10
#define REG_RX_PW_P0    0x11
#define REG_FIFO_STATUS 0x17

#define CMD_R_REGISTER    0x00
#define CMD_W_REGISTER    0x20
#define CMD_R_RX_PAYLOAD  0x61
#define CMD_W_TX_PAYLOAD  0xA0
#define CMD_FLUSH_TX      0xE1
#define CMD_FLUSH_RX      0xE2

const uint8_t TEST_ADDR[5] = {'T', 'E', 'S', 'T', '1'};
const uint8_t PAYLOAD_LEN  = 4;
const uint8_t RF_CHANNEL   = 76; // 2476 MHz

// ===== 精簡版 nRF24L01+ 驅動類別（支援 HW / SOFT SPI） =====
class SimpleNRF24 {
public:
  bool useHwSpi;
  uint8_t cePin, csnPin, sckPin, mosiPin, misoPin;

  SimpleNRF24(uint8_t ce, uint8_t csn)
    : useHwSpi(true), cePin(ce), csnPin(csn), sckPin(13), mosiPin(11), misoPin(12) {}

  SimpleNRF24(uint8_t ce, uint8_t csn, uint8_t sck, uint8_t mosi, uint8_t miso)
    : useHwSpi(false), cePin(ce), csnPin(csn), sckPin(sck), mosiPin(mosi), misoPin(miso) {}

  void begin() {
    pinMode(cePin, OUTPUT);
    pinMode(csnPin, OUTPUT);
    digitalWrite(cePin, LOW);
    digitalWrite(csnPin, HIGH);

    if (useHwSpi) {
      SPI.begin();
    } else {
      pinMode(sckPin, OUTPUT);
      pinMode(mosiPin, OUTPUT);
      pinMode(misoPin, INPUT);
      digitalWrite(sckPin, LOW);
      digitalWrite(mosiPin, LOW);
    }
  }

  uint8_t spiTransfer(uint8_t data) {
    if (useHwSpi) {
      return SPI.transfer(data);
    }
    uint8_t rx = 0;
    for (uint8_t i = 0; i < 8; i++) {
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

  void csnLow() {
    if (useHwSpi) SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(csnPin, LOW);
  }

  void csnHigh() {
    digitalWrite(csnPin, HIGH);
    if (useHwSpi) SPI.endTransaction();
  }

  uint8_t readReg(uint8_t reg) {
    csnLow();
    spiTransfer(CMD_R_REGISTER | (reg & 0x1F));
    uint8_t val = spiTransfer(0xFF);
    csnHigh();
    return val;
  }

  void writeReg(uint8_t reg, uint8_t val) {
    csnLow();
    spiTransfer(CMD_W_REGISTER | (reg & 0x1F));
    spiTransfer(val);
    csnHigh();
  }

  void writeRegBuf(uint8_t reg, const uint8_t* buf, uint8_t len) {
    csnLow();
    spiTransfer(CMD_W_REGISTER | (reg & 0x1F));
    for (uint8_t i = 0; i < len; i++) spiTransfer(buf[i]);
    csnHigh();
  }

  void sendCmd(uint8_t cmd) {
    csnLow();
    spiTransfer(cmd);
    csnHigh();
  }

  // 檢查 SPI 與晶片基本讀寫是否存活
  bool checkSpi() {
    // 前一輪 RX 模式可能留下 CE HIGH，先拉低再存取設定暫存器。
    digitalWrite(cePin, LOW);
    writeReg(REG_RF_CH, RF_CHANNEL);
    uint8_t ch = readReg(REG_RF_CH);
    writeReg(REG_SETUP_AW, 0x03);
    uint8_t aw = readReg(REG_SETUP_AW);
    return (ch == RF_CHANNEL) && (aw == 0x03);
  }

  // 初始化射頻參數（關閉 Auto-Ack 以相容各種副廠/正廠晶片，改由雙向回傳驗證）
  void initRadio() {
    digitalWrite(cePin, LOW);
    writeReg(REG_CONFIG, 0x0C);      // 2-byte CRC, Power Down
    writeReg(REG_EN_AA, 0x00);       // 關閉 Auto-Ack
    writeReg(REG_EN_RXADDR, 0x01);   // 開啟 Pipe 0
    writeReg(REG_SETUP_AW, 0x03);    // 5-byte 位址
    writeReg(REG_SETUP_RETR, 0x00);  // 關閉自動重傳
    writeReg(REG_RF_CH, RF_CHANNEL); // 頻道 76
    writeReg(REG_RF_SETUP, 0x04);    // 1Mbps, -6dBm (近距離防飽和且省電)
    writeRegBuf(REG_RX_ADDR_P0, TEST_ADDR, 5);
    writeRegBuf(REG_TX_ADDR, TEST_ADDR, 5);
    writeReg(REG_RX_PW_P0, PAYLOAD_LEN);
    writeReg(REG_STATUS, 0x70);      // 清除中斷旗標
    sendCmd(CMD_FLUSH_TX);
    sendCmd(CMD_FLUSH_RX);
  }

  void startListening() {
    digitalWrite(cePin, LOW);
    writeReg(REG_CONFIG, 0x0F); // PWR_UP=1, PRIM_RX=1, 2-byte CRC
    writeReg(REG_STATUS, 0x70);
    sendCmd(CMD_FLUSH_RX);
    delay(2);
    digitalWrite(cePin, HIGH);
    delayMicroseconds(150);
  }

  void sendPacket(const uint8_t* data, uint8_t len) {
    digitalWrite(cePin, LOW);
    writeReg(REG_CONFIG, 0x0E); // PWR_UP=1, PRIM_RX=0, 2-byte CRC
    writeReg(REG_STATUS, 0x70);
    sendCmd(CMD_FLUSH_TX);
    delay(2);

    csnLow();
    spiTransfer(CMD_W_TX_PAYLOAD);
    for (uint8_t i = 0; i < len; i++) spiTransfer(data[i]);
    csnHigh();

    // 觸發發射脈衝 (>10us)
    digitalWrite(cePin, HIGH);
    delayMicroseconds(20);
    digitalWrite(cePin, LOW);

    // 等待發射完成 (TX_DS)
    unsigned long t0 = millis();
    while (millis() - t0 < 20) {
      if (readReg(REG_STATUS) & 0x20) break;
    }
    writeReg(REG_STATUS, 0x70);
  }

  bool available() {
    uint8_t st = readReg(REG_STATUS);
    uint8_t fifo = readReg(REG_FIFO_STATUS);
    return (st & 0x40) || !(fifo & 0x01);
  }

  void readPacket(uint8_t* buf, uint8_t len) {
    // RX 模式可能留下 CE HIGH，讀取 payload 前先拉 LOW。
    digitalWrite(cePin, LOW);
    csnLow();
    spiTransfer(CMD_R_RX_PAYLOAD);
    for (uint8_t i = 0; i < len; i++) buf[i] = spiTransfer(0xFF);
    csnHigh();
    writeReg(REG_STATUS, 0x40); // 清除 RX_DR
  }
};

SimpleNRF24 radioA(A_CE, A_CSN);
SimpleNRF24 radioB(B_CE, B_CSN, B_SCK, B_MOSI, B_MISO);

// 單向發送與驗證函式
bool testOneWay(SimpleNRF24& tx, SimpleNRF24& rx, const uint8_t* payload) {
  rx.startListening();
  delay(5);

  tx.sendPacket(payload, PAYLOAD_LEN);

  unsigned long t0 = millis();
  while (millis() - t0 < 50) {
    if (rx.available()) {
      uint8_t recvBuf[PAYLOAD_LEN] = {0};
      rx.readPacket(recvBuf, PAYLOAD_LEN);
      bool match = true;
      for (uint8_t i = 0; i < PAYLOAD_LEN; i++) {
        if (recvBuf[i] != payload[i]) match = false;
      }
      return match;
    }
    delay(1);
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("\n=== UNO 單板雙 nRF24L01+ (HW SPI vs SOFT SPI) 測試 ==="));

  radioA.begin();
  radioB.begin();
}

void loop() {
  bool spiA = radioA.checkSpi();
  bool spiB = radioB.checkSpi();

  Serial.print(F("SPI 檢查 -> 模組A(HW): "));
  Serial.print(spiA ? F("OK") : F("FAIL"));
  Serial.print(F(" | 模組B(SOFT): "));
  Serial.println(spiB ? F("OK") : F("FAIL"));

  if (!spiA || !spiB) {
    Serial.println(F("=> SPI 異常，請檢查接線或更換故障模組，1 秒後重試...\n"));
    delay(1000);
    return;
  }

  radioA.initRadio();
  radioB.initRadio();

  // 連續測試 3 輪雙向收發，確保射頻收發都穩定
  int passRounds = 0;
  for (uint8_t r = 1; r <= 3; r++) {
    uint8_t pktAB[PAYLOAD_LEN] = {0xAA, 0x55, r, 0x11};
    uint8_t pktBA[PAYLOAD_LEN] = {0x55, 0xAA, r, 0x22};

    bool abOk = testOneWay(radioA, radioB, pktAB);
    bool baOk = testOneWay(radioB, radioA, pktBA);

    Serial.print(F("第 ")); Serial.print(r); Serial.print(F(" 輪 -> A->B: "));
    Serial.print(abOk ? F("OK") : F("FAIL"));
    Serial.print(F(" | B->A: "));
    Serial.println(baOk ? F("OK") : F("FAIL"));

    if (abOk && baOk) passRounds++;
    delay(20);
  }

  if (passRounds == 3) {
    Serial.println(F("\n>>> 測試完全通過！兩片 nRF24L01+ 雙向通訊正常！ <<<"));
    Serial.println(F(">>> 釋放 D13，內建 L 燈開始持續閃爍... <<<"));

    // 關鍵：關閉 HW SPI 才能讓 UNO 自由控制 D13 (LED_BUILTIN)
    SPI.end();
    pinMode(LED_BUILTIN, OUTPUT);

    while (true) {
      digitalWrite(LED_BUILTIN, HIGH);
      delay(200);
      digitalWrite(LED_BUILTIN, LOW);
      delay(200);
    }
  } else {
    Serial.println(F("=> 射頻收發失敗（SPI 正常但 RF 異常，常見於供電不穩或 PA/天線損壞），1 秒後重試...\n"));
    delay(1000);
  }
}
