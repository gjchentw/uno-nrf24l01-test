# #1–#8 HW/SW角色交換驗證結果

以下每個方向都執行 **3 輪測試**，且 A→B 與 B→A 的 payload 都必須比對正確才記為通過。本次實測使用臨時 pair tester；相同邏輯已納入 `hw-sw-pair-test/hw-sw-pair-test.ino`，其中包含 `checkSpi()` 與 `readPacket()` 的 CE-LOW 修復。

| 模組 | R1 | R2（交換模組本體後） | 結論 |
| --- | --- | --- | --- |
| #1 | A=#1/HW、B=#2/SW：通過 | A=#2/HW、B=#1/SW：通過 | 兩個方向通過 |
| #2 | 初始配對中B/SW：通過 | 初始配對中A/HW：通過 | 參考模組兩個角色通過；#3配對未通過（R1 B/SW、R2 A/HW均FAIL） |
| #3 | A=#2/HW、B=#3/SW：B SPI反覆FAIL | A=#3/HW、B=#2/SW：A HW SPI FAIL | **未通過／待檢修** |
| #4 | A=#4/HW、B=#2/SW：通過 | A=#2/HW、B=#4/SW：通過 | 兩個方向通過 |
| #5 | A=#2/HW、B=#5/SW：通過 | A=#5/HW、B=#2/SW：通過 | 兩個方向通過 |
| #6 | A=#6/HW、B=#2/SW：通過 | A=#2/HW、B=#6/SW：通過 | 兩個方向通過 |
| #7 | A=#2/HW、B=#7/SW：通過 | A=#7/HW、B=#2/SW：通過 | 兩個方向通過 |
| #8 | A=#8/HW、B=#2/SW：通過 | A=#2/HW、B=#8/SW：通過 | 兩個方向通過 |

## 注意事項

- #2 作為參考模組，在 #4～#8 的配對中兩個角色均正常；#3 配對在 R1 的 B/SW 與 R2 的 A/HW 都出現 SPI FAIL。
- #3曾在 **A/SOFT＋#2 B/SOFT** 的雙軟體 SPI 交叉檢查中通過，顯示其在該 soft SPI 接法下曾通過基本測試；但它在要求的 **A/HW與B/SW** 方向都失敗，因此不計入通過，並標為模組本身、腳位或焊接/介面需要進一步檢查。
- 最後一次測試的實體接線為 **A=#2/HW、B=#8/SW**。本次實測前的臨時 tester 已複製為 `hw-sw-pair-test/hw-sw-pair-test.ino`（測試邏輯相同，檔頭說明已調整），後續可直接使用 repo 路徑。
- 根目錄 `uno-nrf24l01-test.ino` 也保留了相同的 `readPacket()` CE-LOW 修復。
