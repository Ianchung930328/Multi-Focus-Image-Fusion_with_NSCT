# ADIP 多焦影像融合｜MFIF X04

本專案將同一場景的近焦與遠焦影像融合成全焦圖。網頁可預覽前景與背景遮罩，調整光源、霧氣和相對深度效果，並下載結果。相對深度用於視覺展示。

## 在 Windows x64 執行

1. 下載或複製整個儲存庫，安裝 Node.js 或 Python 3。
2. 雙擊 [web.cmd](web.cmd)，在瀏覽器開啟 http://127.0.0.1:8765/ 。若連接埠已被占用，可執行 `web.cmd --port 8766`。
3. 從 [教師範例](img_final_多焦/) 選擇同一編號的 A（近焦）與 B（遠焦）PNG。兩張影像須同尺寸、8 位元。F 是可選的全焦參考圖，只用於品質評估。

完整操作見[使用說明](使用說明.txt)。網頁透過本機服務呼叫 `bin/mfif_studio.exe`，使用 [固定設定](config/) 與 [DCT 字典](resources/DCT256.payload)。交付檔案的雜湊列於 [SHA256SUMS.csv](SHA256SUMS.csv)。

## 研究與程式

- [課程報告](docs/ADIP2026_Final_Project_多焦重建.pdf)
- [研究總紀錄與重現指南](docs/ADIP_研究總紀錄與重現指南.md) 收錄歷史實驗、資料來源、選型與加速驗證。完整評測須另行取得外部資料及歷史依賴。
- [品質摘要](provenance/quality_summary.csv) 記錄 C_G_W111 的逐景平均結果，X04 經 312 景解碼像素一致性驗證後沿用。
- [原生程式](source/) 與 [標頭](include/) 來自同版 X04 工程包。若要重建，使用 MSVC x64、OpenCV 5.1 world 及 OpenMP，在開發命令提示字元設定 `OpenCV_DIR` 為 OpenCV 的 build 目錄，先建立本專案的 `build` 目錄，再執行 `build_studio.cmd`。

本儲存庫供課程組內研究使用。請遵循[第三方授權與散布限制](licenses/NOTICE.txt)及教師影像的使用條件。
