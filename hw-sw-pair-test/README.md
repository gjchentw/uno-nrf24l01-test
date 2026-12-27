# HW/SW角色交換配對測試

此sketch使用一張Arduino UNO驅動兩片nRF24L01+，**A Slot使用hardware SPI，B Slot使用software SPI**。程式包含兩個CE修復：

- `checkSpi()`在存取設定暫存器前將CE拉LOW。
- `readPacket()`在讀取RX payload前將CE拉LOW，避免RX殘留CE HIGH造成hardware SPI payload亂碼。

每次執行3輪A→B與B→A測試。通過後會輸出`PAIR PASS`並持續重複測試，**不會釋放D13或進入L燈無限閃爍**；D13仍是A Slot的hardware SPI SCK。

## 編譯、上傳與監控

在repo根目錄執行（連接埠可依實際情況替換）：

```sh
arduino-cli compile --fqbn arduino:avr:uno ./hw-sw-pair-test
arduino-cli upload --fqbn arduino:avr:uno --port /dev/cu.usbserial-10 ./hw-sw-pair-test
arduino-cli monitor --port /dev/cu.usbserial-10 --config 115200
```

也可使用Arduino IDE開啟`hw-sw-pair-test/hw-sw-pair-test.ino`燒錄，再以**115200 baud**開啟監控。

## 每組兩輪的角色交換流程

1. 第一輪保持目前的A/HW、B/SW接法，等待SPI與3輪雙向結果。
2. 結果出現`PAIR PASS`或`PAIR FAIL`後，先關閉序列埠監控並**斷開UNO USB電源**。
3. **只交換兩片模組本體，兩個Slot的線材留在原位**，讓兩片模組交換HW/SW角色。
4. 確認兩片都接3.3V與GND，重新連接UNO；不需重新燒錄，UNO會重跑同一個sketch。
5. 第二輪完成後，再依同一步驟更換下一組模組。

例如初始#1/#2配對：

- R1：`#1=A/HW、#2=B/SW`。
- 交換模組本體後R2：`#2=A/HW、#1=B/SW`。

若要以#2作為後續參考模組，可保留#2所在的Slot，只更換另一片模組作為R1，再交換兩片做R2。每組都必須完成兩個方向，不能只記錄單一接法。

## 訊息判讀

- `SPI 檢查 ... FAIL`：對應Slot的SPI讀寫未通過，先檢查腳位、接線、3.3V供電與共地。
- `PAIR FAIL`：SPI可能正常，但無線封包未收到或內容不符，檢查RF參數、供電、天線與模組。
- `PAIR PASS`：該次接法已連續3輪雙向通過；更換模組前仍須關閉監控並斷電。

## 實測結果

#1～#8的完整角色交換結果請見：[docs/nrf24-role-swap-results.md](../docs/nrf24-role-swap-results.md)。

其中#3在要求的A/HW與B/SW方向都失敗，已標為待檢修，不計入通過；其餘模組的兩個方向均通過。
