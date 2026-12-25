# 目前 Real-MFF180 最高分固定版本：C_G_W111

本包提供 Windows x64 的獨立 C++ 融合程式、DCT 字典、固定設定、原始碼及研究紀錄。只輸入同尺寸 A/B 彩色影像，不需高低頻 mask、GT、網路、資料集快取、Python 或 MATLAB。解壓整個資料夾，不要只複製 exe。

## 直接執行

在 PowerShell 進入解壓後的資料夾：

```powershell
.\fuse.cmd "D:\images\A.png" "D:\images\B.png" "D:\images\融合結果.png"
# 或直接呼叫
.\bin\best_fuse.exe "A.png" "B.png" "result.png"
.\bin\best_fuse.exe --help
```

輸入必須是同寬高、至少 8×8、8-bit 三通道影像。支援中文與空格路徑；輸出為原尺寸 RGB 8-bit PNG。相對路徑相對於目前工作目錄。不同尺寸、灰階、16-bit、額外參數會報錯，不會自動 resize。配置和字典依 exe 所在位置載入，SHA256 不符會拒絕執行；不要用編輯器改寫 JSON 的換行或編碼。

## 分數及「最好」的範圍

這是目前本地完整 Real-MFF180 榜的最高 **RGB mean-scene PSNR** 固定版本。它是實驗的固定尺度權重 supplementary control，依已見完整榜回顧選出的最高分；Dev 預先選定的 primary 是 W011/V02，兩者不可混稱。不是作者原法完整復現、不是未知測試證明，也不是已替換的正式部署。

| 群組 | N | RGB mean-scene PSNR (dB) | mean RGB MSE | PSNR(mean MSE) (dB) | RGB MS-SSIM |
|---|---:|---:|---:|---:|---:|
| Teacher Level1 | 6 | 43.035764 | 0.000060983889952877453 | 42.147849 | 0.998448484 |
| Teacher Level2 | 6 | 37.822206 | 0.00017753726547803435 | 37.507105 | 0.997247669 |
| Teacher All12 | 12 | **40.428985** | 0.00011926057771545592 | 39.235031 | 0.997848076 |
| Real-MFF180 | 180 | **40.134074** | **0.00012430071353894235** | 39.055264 | 0.997323634 |
| MFI-WHU | 120 | **35.234410** | 0.00034656999611041249 | 34.602090 | 0.998904074 (119 valid) |

Real180 相對 NSCT2 stride2 平均 PSNR +0.227191 dB、mean MSE 減少 3.998359%；相對 stride1 +0.186094 dB、mean MSE 減少 3.195785%。WHU 的平均 PSNR 比 stride2 低 0.065518 dB，且有嚴重逐景退步，不能稱每個資料域最強。正式公平 runtime 尚未完成，不用打包測試的 elapsed 當方法速度。

全精度資料見 `provenance/scores_by_cohort.csv`、`scores_per_scene.csv`、`paired_risk.csv`。實際 180 景 ID 與既有 Dev/Reserved 分組在 `provenance/realmff180_scene_ids.csv`，完整 312 身分與 hash 在 `benchmark312_identity.csv`。Teacher 與 Real 同來源，Dev/Reserved 都已見；不能改稱獨立未知測試。資料影像與 Final Test 均不包含在本包，打包過程未讀 Final Test payload。

## 固定方法

1. 對 A/B 每個色彩通道分別執行 NSCT 二層、四層分解及原生高頻融合。
2. 低頻採 8×8 patch、stride2、demean、原 OMP 停止規則（byte units epsilon=0.1）、max-L1 tieA、還原獲選 patch mean、overlap 平均；未覆蓋位置平均。
3. **字典是 DCT256_constructed**，不是原作者訓練字典。已附 `resources/DCT256.payload`，不需要 `D_100000_256_8.mat`。也未證實與組員 DCT 同版。
4. 各 depth 用 raw 四格 AA/SA/AH/SH 計算 dL=SA−AA、dH=AH−AA，c=box9(meanRGB(dL*dH))，REFLECT101。
5. alpha=1−0.25*clip((tau−c)/span,0,1)，V=AH+alpha*(SH−AH)，RGB 共用 alpha。depth2 tau=1.5915747568547235e−8、span=1.3407877622576168e−5；depth4 tau=−3.9477612944614314e−7、span=8.7798436726594975e−7。
6. 最終 Y=0.75*V2+0.25*V4。這是固定比例混合兩個完整尺度輸出；不需要外部尺度 mask。只在最後 clip[0,1]、floor(255Y+0.5)，寫入 PNG。沿用 r2 精確端點混合規則。

`config/frozen_config.json` 為封存研究原配置；gate_feature 等其他欄位保留作來源證據，本方法的尺度權重 g 固定為 0.25，不使用這些額外 gate 欄位。`source/best_fuse.cpp` 是唯一部署入口，只接受 A B OUTPUT；共用 header 中的研究評估/helper 沒有被此入口呼叫，不會讀 GT 或歷史結果。

DCT256 定義：C[n,k]=cos(pi*(n+0.5)*k/16)，n=0..7、k=0..15；k>0 先去均值，每欄 L2 normalize。D[x*8+y,u*16+v]=C[x,u]*C[y,v]，再 normalize；64×256 float64。SHA256：`ec0ebd59adb5384544e6dcdd8039041895b2ecd40534fae1962c5a5d1d000477`。

## PSNR 與 MS-SSIM 的算法

同一輸出 PNG 與固定 GT 解碼為 RGB double /255：

```
m_i = sum((output-GT)^2) / (H*W*3)
PSNR_i = -10*log10(m_i)
主分數 = mean_i(PSNR_i)
mean_scene_MSE = mean_i(m_i)
PSNR(mean MSE) = -10*log10(mean_scene_MSE)
```

零 MSE 為 +Inf，不加 epsilon。先平均 dB 與先平均 MSE 再換 dB 不同；與組員比較時必須使用相同欄位。Gray 由同一 RGB PNG/GT 做非量化 luma：Y=0.298936021293775R+0.587043074451121G+0.114020904255103B，不代表原生灰階融合。RGB MS-SSIM 是各通道 MS-SSIM 的平均，Gray 另列；WHU054 原尺寸不支援五尺度，保留 N/A，因此 WHU MS valid N=119。

## 原始碼與重建

已附編譯好的 exe 與 app-local DLL，一般 Windows x64 使用不需安裝 OpenCV 或 Visual Studio。重建需 MSVC C++17、OpenCV 5.1 SDK，於 x64 Native Tools Command Prompt：

```bat
set OpenCV_DIR=C:\opencv\build
build.cmd
```

本機原始 build 命令與編譯紀錄在 `build/build_this_machine.cmd`、`build/compile.log`；前者含本機 SDK 絕對位置，供來源追溯，其他電腦用根目錄 build.cmd（另附 CMakeLists.txt 供有 CMake 的環境使用，未在本機測試 CMake 路徑）。Release /O2 /MD，OpenCV threads=1。編譯器或 OpenCV 不同版本可能有浮點/PNG 差異，需重跑 `compare_png` 驗證，不承諾跨平台位元相同。

## 驗證與使用範圍

實際打包驗證見 `validation/package_validation.json`、`parity.csv`、`cli_checks.csv`，包括既有 Teacher264/431、Real002、WHU016 輸出逐像素比對、奇數尺寸、中文空格路徑、無效參數及解壓後執行。只宣稱這些實測範圍，不宣稱作者 MATLAB parity、所有尺寸/平台一致，亦未重跑完整312融合。

NSCT/SR 是 source-based independent C++ port；作者輸出完整 parity 與部分第三方再散布條款仍未確認。原工具箱標示研究用途限定；此包供組內研究復現，保留引文與 notices，不公開發布，不宣稱原字典/作者程式已取得任意再授權。建構 DCT 不訓練資料、不含原訓練字典。OpenCV 授權及 Microsoft runtime 說明見 `licenses/`。此包不替換 P03，不讀取封存 Final Test，不自動開始下一輪實驗。

