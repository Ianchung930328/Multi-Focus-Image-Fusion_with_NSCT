# 遠景加霧與網頁融合量化修正 — 2026-12-14

修改基準：MFIF_C_G_W111_X04_FarFog_UIClean.zip。原始檔未覆寫。

## 啟動

解壓完整資料夾，執行 web.cmd（需要 Python 3），在網站載入 A/B。
開啟大氣霧氣，勾選遠景加霧；起霧距離預設 3，霧濃度由 0 慢慢增加。
先關閉可調整光源以觀察大氣單獨效果。沒有恢復已移除的深度、霧權重分頁、角色交換或清晰度診斷區塊。

本次修改的是實際網頁入口 web/index.html，不是原生 bin/mfif_studio.exe。
包內 EXE/DLL、C++ 原始碼、DCT 字典、融合設定與原生 C++ 歷史成績均保留原樣；啟動舊 EXE 不會得到本次網頁修正。未建置 Windows EXE。

## 大氣修改

原上傳版本已含起霧距離公式，本次修正其純大氣路徑，避免額外 PSF 高斯混合、light wrap、Retinex 或曝光曲線改變指定結果。
純遠景加霧、光源關閉時：

- tf = exp(-beta * max(Df - d0, 0))
- tb = exp(-beta * max(Db - d0, 0))
- t = alpha * tf + (1-alpha) * tb
- I = J * t + A * (1-t)

J 和 A 均為 linear RGB，最後 sRGB 編碼。這保留既有前景/背景兩層與軟邊界混合；不是把平均深度代入指數，兩者不等價。
霧滑桿百分比 v 對應 beta = 0.1*v/100；d0 使用現有相對場景單位，不是公尺。
beta=0 還原融合圖；純前景且 Df<=d0 時不加霧。軟邊像素仍可能混入背景霧，取決於 alpha。
光源啟用時沿用原有照明及合成路徑，其表面透射率仍使用起霧距離公式；原本全景模式也保留。
MASK 與相對幾何推估未重寫，不保證所有新場景都能正確分近遠。

比較圖：validation/far_fog_comparison.png。使用老師 561 原圖，關閉虛擬光源，d0=3，霧濃度 0/25/50/100%。

## PSNR 檢查與實際調整

38.73 dB 不能單憑數字判定過低；應在同一組 A/B/F、同一 RGB 協定下比較。
實際頁面 MF.fuse 使用清晰度與軟權重融合，不是包內 C_G_W111 NSCT/SR 原生 C++ 演算法。不得把兩種結果或不同資料集平均直接視為同一基準。

發現網頁 MF.fuse 在寫入 Uint8ClampedArray 前額外加 0.5。此型別已自動四捨五入並限制範圍，額外偏移會造成偏亮。本次只移除這三個通道的額外 +0.5，保留來源權重與融合規則。不是根據 GT 選最佳亮度，也沒有調整 GT 或評分公式。

12 組使用包內原尺寸 625×433 A/B/F，alpha 與融合決策均只讀 A/B。兩版融合完成後才讀 F 評分，RGB 聯合 MSE / PSNR，MS-SSIM 每通道計算後平均。均為老師已知回歸資料，並非獨立測試，也未評估其他 710 組。

| 指標 | 修改前網頁 | 修正後網頁 |
|---|---:|---:|
| 逐景平均 RGB PSNR | 38.235325 dB | 39.097274 dB |
| 平均 RGB MSE（0–1） | 0.0001952357 | 0.0001736944 |
| 平均 RGB MS-SSIM | 0.996544113 | 0.996515261 |

12/12 組 PSNR 提高，平均 +0.861949 dB，平均 MSE 降低 11.033%。
MS-SSIM 為 2/12 組提高、10/12 組下降；平均差 -0.000028852，不能宣稱全部指標改善。保留修正前核心 validation/baseline_core.js 以供對照。
老師 561：38.729291 → 39.432457 dB。
逐組資料：validation/browser_quality_before_after.csv。完整紀錄：validation/browser_quality_reproduced.json。
只評估全焦融合圖與 F，不以加霧輸出對 F 的 PSNR 衡量大氣品質。UI 指標標題已明確標示與 GT 比較。

## 驗證

已執行：
- node validation/far_fog_math_test.js：通過既有近景保持、遠景霧與閾值測試。
- node validation/fog_render_check.js：通過 12 個非均勻 RGB / 混合 alpha 的解析公式案例、256 個灰階值零霧往返、3 個既有光照/全景模式逐位元回歸。
- 兩段 inline JavaScript 語法檢查與已移除分頁的靜態檢查通過。
- python validation/browser_quality_check.py：實際重跑老師 12 組修改前後核心，產生上表。重現需要 Pillow 和 Node.js；不影響網站一般使用依賴。
- 實際渲染並目視檢查老師 561 的四種霧濃度比較圖，人物維持清楚、背景隨濃度增加而淡化；不代表所有場景皆正確。

未完成／不宣稱：
- 此環境沒有可啟動的 Chromium 執行檔，因此未進行完整瀏覽器滑桿、拖曳、下載、localStorage 互動測試；現有控制器程式未更動。
- 沒有執行 Windows EXE 或做 Windows 原生建置。
- 未對新場景重訓／調參，不保證所有圖片 PSNR 都提高。

## 檔案

主要修改：web/index.html。
新增：本說明、回歸程式、修正前核心、逐景數值及比較圖。
README.md 附加新版啟動與結果說明；SHA256SUMS.csv 依交付內容更新。
