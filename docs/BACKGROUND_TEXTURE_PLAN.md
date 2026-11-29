# 背景改「圖檔載入」計畫報告
### Grand Taipei Auto（台大交通大亂鬥）M4 → M5 提案

| 項目 | 內容 |
|---|---|
| 文件 | `docs/BACKGROUND_TEXTURE_PLAN.md` |
| 關聯文件 | `docs/BACKGROUND_RENDERING.md`（現況分析 + 截圖逐像素驗證） |
| 目標 | 將目前**純程式繪製**的背景區塊，改為可由 `assets/` 載入圖檔，同時保留程式繪製作為 fallback |
| 原則 | **不破壞現有遊戲性**、**缺檔必能降級**、**可單開關回滾**、**維持純 C++17 無頭可測** |
| 修訂 | 2026-11-29 對照原始碼審查後修訂：修正 Phase 3 三角形繞向與 `rlColor4ub`、天空取樣數學（等比縮放 + `REPEAT`）、卡片尺寸（250×140）、設定檔/Debug 開關語意、`AssetManager` wrap 支援、測試數量（現有 11 個）、POST_BUILD 同步與熱重載工作目錄、缺檔測項與效益宣稱 |

---

## 1. 動機（Why）

### 1.1 現況的實際問題（已由截圖佐證）

| # | 問題 | 證據 |
|---|---|---|
| 1 | **四關卡視覺辨識度太低**。四關卡只有天空漸層的 2 個色值不同，地面、路緣、柏油、椰子樹完全一樣。玩家在 `menu0002.png` 需要靠**文字**才分得出 Stage 1 跟 Stage 3。 | `game_config.json` 四關卡僅 `sky_top`/`sky_bot`/`side_theme` 不同；`roadside_props` 四個主題**全部指向同一張** `prop_palm.png` |
| 2 | **地面完全沒有速度感**。地平線以下 505 px（佔畫面 70%）是一整塊**靜止純色** `(28,38,46)`，只有道路 56 條帶有閃爍。路旁沒有任何隨前進距離移動的參考（注意：本引擎道路中心固定在畫面中央，換道時世界不會橫向位移，見 §1.2 備註）。 | `main.cpp:156-159` 單一 `DrawRectangle`；截圖青色橢圓區實測全程 `(28,38,46)` |
| 3 | **天空沒有深度線索**。天空是線性漸層，無雲、無遠山、無夕陽，`stage_4` 沙塵暴只靠最後疊一層半透明橘色矩形（`main.cpp:1343-1349`）模擬，效果生硬。 | `main.cpp:152-154` + `1343-1349` |
| 4 | **美術無法獨立迭代**。改背景 = 改 C++ 常數 + 重編譯。`AssetManager::reloadAllTextures()`（`AssetManager.cpp:33`）與 Debug 面板的 **Reload Textures** 按鈕（`DebugPanel.cpp:67`）目前**只能重載 sprite，背景完全吃不到**這個熱重載流程。 | `reloadAllTextures()` 的呼叫點只有 `DebugPanel.cpp:68` |
| 5 | **選單背景與遊戲內世界完全脫節**。選單是抽象網格，關卡卡片用 `sky_top/sky_bot` 當色塊（`main.cpp:1162-1165`），玩家選關時看不到關卡實際長什麼樣。 | 截圖 `menu0002.png` 四張卡片色塊 |

### 1.2 預期效益

- 四關卡一眼可辨（椰林大道 / 霓虹公館 / 陽明山霧林 / 沙塵暴公路）
- 地面有紋理滾動（**僅方案 D′ / Phase 3 才有**；方案 D 平面貼圖只改善「四關辨識度」，不改善速度感）→ 前進速度感更明確
- 美術改圖 → 按 `F1` 點 Reload → 立即看到，不需重編譯
- 期末報告可展示「資源管線 + 熱重載」的工程完整性

> **備註（不要高估「換道回饋」）**：`RoadGeometry::projectWithLUT`（`Projection.hpp:83-90`）的
> `cx = viewportW*0.5 + lut.offsetAtP(p)` **不含玩家橫向位置**，玩家換道時只有車子本身與障礙物
> 的 `laneX` 改變，道路與地面不會橫向位移。因此地面紋理只能提供「**前進**」的速度感，
> 無法提供「換道」的位移參考；本計畫不改變這個行為（見 §1.3 非目標）。

### 1.3 非目標（明確不做）

- 不做 3D、不做光影、不做 normal map
- 不替換任何 **sprite**（車輛/行人/道具已是圖檔，維持現況）
- 不替換 **UI 面板**（HP/GPS/SCORE/速度表維持程式繪製，避免中文字型問題）
- 不改變 `Projection.hpp` 的透視參數（會連動碰撞、追捕、GPS 小地圖，風險過高）

---

## 2. 現況評估（Assessment）

### 2.1 可替換區塊的難度分級

| 區塊 | 目前實作 | 替換難度 | 建議 |
|---|---|---|---|
| **A. 選單背景** | `main.cpp:123-138` 漸層 + 網格 | ★☆☆☆☆ 極低 | **Phase 1** |
| **B. 遊戲內天空** | `main.cpp:152-154` 漸層 | ★☆☆☆☆ 極低 | **Phase 1** |
| **C. 關卡卡片預覽** | `main.cpp:1162-1165` 漸層 | ★☆☆☆☆ 極低 | **Phase 1** |
| **D. 地面 / 路旁** | `main.cpp:156-159` 純色矩形 | ★★★☆☆ 中 | **Phase 2** |
| **E. 道路柏油面** | `main.cpp:163-195` 56 條梯形帶 | ★★★★★ 高 | **Phase 3（可選）** |
| **F. 路緣紅白帶** | 同上，`rw*0.54` | ★★★★★ 高 | 併入 Phase 3 |
| **G. 終點線棋盤格** | `main.cpp:197-212` | ★★☆☆☆ 低 | 建議**維持程式繪製**（要隨距離縮放，圖檔反而更糊） |

### 2.2 關鍵技術限制（必須在設計階段就處理）

#### 限制 1：道路會**動態彎曲**，單張靜圖無法彎
`main.cpp:1049` 每幀呼叫 `roadGeo.buildCurveLUT(track, car.distanceM, manualCurveBias)` 產生 64 切片 LUT，
道路每條帶的中心 x 為 `640 + lut.offsetAtP(p)`（`main.cpp:172-173`）。

由 `buildCurveLUT`（`Projection.hpp:64-80`）可推得**地平線處最大水平位移**：

```
offset(p=0) = c · curveScaleX · 2 · dp² · n(n+1)/2
            = c · 320 · 2 · (1/63)² · (63·64/2)
            ≈ 325 px × |curvature|
```

`game_config.json` 實際曲率範圍 **−1.15 ~ +1.10**（僅設定檔，不含 bias）→ 地平線最大位移約 **±374 px**
（`1.15 × 325`）。Debug 面板 `Manual Curve Bias`（`-1.0 ~ 1.0`）是**加在曲率上**
（`Projection.hpp:74` `curvature + manualBias`），開到極限時有效曲率達 ±2.15，
地平線最大位移約 **±699 px**（`2.15 × 325`）。以上數字已用 `Projection.hpp` 公式重新計算驗證。

> **結論**：道路**不能**用一張圖貼上去。若要紋理化，只能「沿深度軸切條 + 逐條紋理映射」。
> 相對地，**天空圖必須預留水平餘量**，或把視差係數壓到 ≤0.25（正常遊玩 ±94 px；
> 開 Debug bias 極限時約 ±175 px，仍在 2048 寬 tile 容許範圍內）。

#### 限制 2：raylib `DrawTexturePro` **無法畫任意四邊形**
現有 `drawTrap()`（`main.cpp:180-183`）用兩個 `DrawTriangle` 湊出梯形。
`DrawTexturePro` 只能畫「軸對齊 + 可旋轉」的矩形，無法把紋理拉成梯形。

**唯一可行解**：直接用 rlgl 手繪帶紋理的三角形
（`rlSetTexture()` → `rlBegin(RL_TRIANGLES)` → `rlVertex()`/`rlTexCoord()`/`rlColor()` → `rlEnd()`）。
約 30 行，是 OutRun 型賽道的標準做法。**這是 Phase 3 的全部工作量所在。**

#### 限制 3：`gta_core` 不連結 raylib → 圖檔相關程式碼**無法寫無頭測試**
`CMakeLists.txt:48-53`：`gta_core` 只有 `ConfigLoader.cpp` + `LeaderboardIO.cpp`，
只 link `nlohmann_json` + `EnTT`。`AssetManager.cpp` 在 `add_executable`（`CMakeLists.txt:56-61`）裡。
現有 **11 個** doctest `TEST_CASE`（`tests/test_core_sim.cpp:188-198`；README 寫的「12 項」與實際不符）全部測 **header-only 純函式**。

> **對策**：把所有「矩形/UV/視差」的算式抽成**新的 header-only 純函式模組**
> `src/render/BackgroundLayout.hpp`（不含 raylib 型別，用自訂 `struct RectF {float x,y,w,h;}`），
> 放進 `gta_core` 可測範圍，再讓 raylib 繪圖層只做「取 RectF → 呼叫 DrawTexturePro」。
> `Projection.hpp` 本身也是無 raylib 的 header-only，所以新 header 可以**直接 include 並讀取 `RoadGeometry`**，
> 不必另外寫死一份 `1280/720/215`（避免常數重複，見 Phase 0.1）。

#### 限制 4：視窗可縮放，但渲染座標**寫死 1280×720**
`main.cpp:412` 開了 `FLAG_WINDOW_RESIZABLE`，但全專案**從不呼叫** `GetScreenWidth()`，
所有繪圖都用 `cfg.viewport.width/height`（`main.cpp:620, 1347, 1350`）。
`roadGeo.viewportW/H` 也維持 `Projection.hpp:35-36` 的預設 1280/720。

> 這是**既有行為，非本次改造引入**。代表圖檔**以 1280×720 邏輯解析度為基準製作即可**（1x 像素對像素）。
> 但必須在驗證項目中加入「縮放視窗」測試，確認圖檔不會比現有純色更糟。

#### 限制 5：背景目前**在震動相機內**
`main.cpp:1220` `BeginMode2D(shakeCam)` → `1223` 畫背景 → `1341` `EndMode2D()`。
撞車時天空也會跟著抖。改用圖檔後，**建議把天空移到 `BeginMode2D` 之外**（真實遊戲天空不應隨撞車位移），
但這會改變現有手感，需列為可開關項目。

### 2.3 可直接複用的基礎設施（不用重新發明的部分）

| 能力 | 現成位置 | 用途 |
|---|---|---|
| 紋理快取（依 path，缺檔回 `nullptr`） | `AssetManager.cpp:10-30` | 天然 fallback：`if (tex) 畫圖 else 畫漸層` |
| 全部紋理熱重載 | `AssetManager.cpp:33-50` | 美術改圖即時生效 |
| 已快取的紋理數量 | `AssetManager.hpp:31` `loadedTextureCount()`（Debug 面板 `DebugPanel.cpp:25` 已顯示） | 驗證記憶體/載入次數（`assets/sprites/` 有 12 個 PNG，**基準值以實測為準**） |
| Debug 面板 Reload 按鈕 | `DebugPanel.cpp:67-70` | 不用新寫 UI |
| JSON 熱重載（poll mtime） | `ConfigLoader.hpp:16` `pollHotReload()`，`main.cpp:630` 已接 | 改設定即時生效 |
| 存 JSON 不丟欄位 | `ConfigLoader.cpp:206-249` 讀整個 root、只改 `physics`、`dump(2)` 回寫 | **新增欄位不會被存檔洗掉** ✅ |
| HEX → Color | `AssetManager.cpp:110` `parseHexColor()` | 保留做 tint 疊色 |
| assets 同步到 build 輸出 | `CMakeLists.txt:77-81` `copy_directory`（**POST_BUILD**） | 新圖檔不用改 CMake；**但只有執行檔重新連結時才會複製**——只改圖不改程式時要 touch 一個 `.cpp` 或手動重跑 `cmake --build`，否則 build 目錄裡仍是舊圖（見 §5.5） |
| doctest + ctest | `CMakeLists.txt:85-89` | 新增測試零成本 |

### 2.4 風險矩陣

| 風險 | 機率 | 衝擊 | 緩解 |
|---|---|---|---|
| 圖檔遺失 → 遊戲崩潰 | 中 | 高 | `getTexture()` 回 `nullptr` 時走原漸層路徑；每個新區塊都要有 `else` 分支 |
| 道路紋理在彎道出現縫隙 | 高 | 中 | 沿用現有 `y1 + 1.0f` 重疊技巧（`main.cpp:169`）；條帶數 56 不變 |
| 天空圖被椰子樹蓋住看起來怪 | 中 | 低 | 樹是 sprite，本來就疊在天空上；只要天空圖**下緣不要有樹/雲的低空細節** |
| 圖檔太大 → 載入卡頓 | 中 | 中 | 設定大小上限（見 §3.5）；啟動時預載，不在遊戲迴圈中載入 |
| 關卡間切換時紋理反覆載入 | 低 | 中 | `AssetManager` 已依 path 快取，同一張圖只載入一次 |
| 與 `rlImGui` 疊層順序錯亂 | 低 | 中 | 背景一律在 `BeginDrawing()` 後、`BeginMode2D()` 前/內最早繪製 |
| 中文檔名路徑跨平台問題 | 中 | 中 | **圖檔路徑一律 ASCII**，避免影響 `main.cpp:419` 的 CJK 字元掃描 |
| 視窗縮放後圖檔變形 | 中 | 低 | 與現有純色行為一致（既有限制），列為已知不修 |
| Phase 3 紋理三角形繞向錯誤 → 整條道路消失 | 中 | 高 | raylib 預設開背面剔除、要求**逆時針**；必須沿用現有 `drawTrap`（`main.cpp:181-182`）的頂點順序「左上→左下→右下 / 左上→右下→右上」，見 Phase 3.2 |
| 紋理未設 `REPEAT` → 天空/地面 tile 在邊界出現接縫或拉伸 | 高 | 中 | `AssetManager` 目前只有過濾模式（`AssetManager.cpp:26`），Phase 0.6 一併加 wrap 模式 |
| 天空取樣窗口寬高比不一致 → 圖被壓扁 | 中 | 中 | 一律用「高度對齊地平線、寬度依比例」的 `skyWindow()`（Phase 0.1），不再把整張圖硬塞進 1280×215 |
| 設定檔開關與 Debug 開關衝突 | 中 | 低 | 規定「**有效開關 = 設定檔 enable_* AND Debug 勾選**」（Phase 0.5），Debug 勾選只能關、不能強開被設定檔關閉的項目 |
| 重構道路幾何（改用 `roadStrip()`）改變像素 | 低 | 高 | 重構只允許搬運算式；以 §5.3 的 MAE=0 與 §5.1 的 `roadStrip` 數值測試雙重把關 |

---

## 3. 圖片規格與畫面對應（Image Spec ↔ Screen Mapping）

### 3.1 座標基準（所有規格皆以此為準）

| 參數 | 值 | 來源 |
|---|---|---|
| 邏輯解析度 | **1280 × 720** | `game_config.json` `viewport`；`Projection.hpp:35-36` |
| 地平線 `horizonY` | **215** | `Projection.hpp:37` |
| 近端路寬 `roadNearW` | **1080** | `Projection.hpp:38` |
| 遠端路寬 `roadFarW` | **210** | `Projection.hpp:39` |
| 深度窗 `zMin ~ zMax` | **0.95 m ~ 65 m** | `Projection.hpp:40-41` |
| 透視指數 | **0.78** | `Projection.hpp:42` |
| 曲率放大 `curveScaleX` | **320** | `Projection.hpp:43` |
| 條帶數 | **56** | `main.cpp:162` `kStrips` |
| 選單網格地平線 | **y = 340** | `main.cpp:129` |
| 關卡卡片 | `cardW=278`、`cardH=440`，第 i 張 `r = {56 + i*296, 214, 278, 440}` | `main.cpp:1151-1156` |
| 關卡卡片色塊 | **250 × 140**，位置 `(r.x+14, r.y+84)`（`(int)` 截斷後；第 0 張 = `(70, 298, 250, 140)`） | `main.cpp:1162-1165`；截圖量到的 251 px 含 1 px 邊緣抗鋸齒，**以程式碼為準** |

### 3.2 各區塊 → 畫面矩形 → 圖檔規格總表

> 繪製目標矩形一律為 `(dstX, dstY, dstW, dstH)`；`src` 為整張圖 `0,0,texW,texH`。

| ID | 區塊 | 畫面矩形 (dst) | 邏輯尺寸 | 建議圖檔尺寸 | 比例 | 格式 | 無縫需求 |
|---|---|---|---|---|---|---|---|
| **A** | 選單/結算背景 | `(0, 0, 1280, 720)` | 1280×720 | **1280×720**（1x，像素對像素）<br>或 2560×1440（2x 未來保險） | 16:9 | PNG（可含 alpha） | 不需要 |
| **B** | 遊戲內天空 | `(0, 0, 1280, 215)` | 1280×215 | **1280×215**（不滾動，1x）；若做視差滾動 → **2048×256** 水平無縫 tile（顯示時等比縮放 `215/256=0.84`，畫面對應來源寬約 1524 px，見 Phase 0.1 `skyWindow()`） | 5.95:1 / 8:1 | PNG（本計畫統一 `.png`；若改 JPG，檔名與設定檔副檔名須一致） | **水平無縫**（若滾動） |
| **C** | 關卡卡片預覽 | `(r.x+14, r.y+84, r.width-28, 140)` | **250×140** | **500×280**（2x）或 250×140（1x） | 1.79:1 | PNG | 不需要 |
| **D** | 地面/路旁（平面版） | `(0, 215, 1280, 505)` | 1280×505 | **1280×505** | 2.535:1 | JPG/PNG | 不需要 |
| **D′** | 地面/路旁（滾動版） | 同上，但用透視條帶映射 | — | **1024×1024** 四方無縫地面 tile | 1:1 | PNG | **四向無縫** |
| **E** | 道路柏油面（Phase 3） | 梯形，見 §3.3 | — | **1024×1024** 垂直無縫 tile | 1:1 | PNG | **垂直無縫** |
| **F** | 路緣紅白（Phase 3） | 併入 E 的 tile | — | 同上（紅白邊框畫在 tile 左右） | — | — | 垂直無縫 |

### 3.3 道路梯形幾何（Phase 3 紋理映射必須照此對齊）

`y(p) = 215 + 505·p`，`rw(p) = 210 + 870·p`，`centerX = 640 + lut.offsetAtP(p)`

| p | 畫面 y | 路寬 rw | 柏油半寬<br>`rw×0.50` | 路緣外緣半寬<br>`rw×0.54` | 車道白線<br>`rw×0.25` | 椰子樹 x 偏移<br>`2.45×rw×0.25` | 對應世界深度 zRel |
|---|---|---|---|---|---|---|---|
| 0.00 | 215 | 210 | 105 | 113.4 | ±52.5 | ±128.6 | **65.0 m** |
| 0.25 | 341 | 427.5 | 213.8 | 230.9 | ±106.9 | ±262.0 | **4.91 m** |
| 0.50 | 468 | 645 | 322.5 | 348.3 | ±161.3 | ±395.4 | **2.21 m** |
| 0.75 | 594 | 862.5 | 431.3 | 465.8 | ±215.6 | ±528.9 | **1.35 m** |
| 1.00 | 720 | 1080 | 540 | 583.2 | ±270 | ±661.5 | **0.95 m** |

**兩個必須注意的點：**

1. **深度高度非線性**：畫面**上半部**（y 215→468，佔 50%）涵蓋 **2.2 m ~ 65 m** 的路；
   畫面**下半部**（y 468→720）只有 **0.95 m ~ 2.2 m**。
   → 道路 tile 的 V 軸**不能線性對應畫面 y**，必須用 `zRelFromP(p)`（`Projection.hpp:55`）換算。
2. **現有紅白閃爍節奏 = 每 3.571 m 變色一次**（`band = floor(worldZ × 0.28) & 1`，`main.cpp:176`），
   一個完整紅→白循環 = **7.143 m**。
   → 若要保留現有節奏，道路 tile 的 V 方向長度應對應 **7.143 m** 的世界距離。

### 3.4 檔案命名與目錄結構（新增）

```
assets/
  backgrounds/                          ← 新增目錄
    menu_bg.png                         ← A
    sky_stage_1.png                     ← B（每關一張）
    sky_stage_2.png
    sky_stage_3.png
    sky_stage_4.png
    ground_stage_1.png                  ← D（每關一張）
    ground_stage_2.png
    ground_stage_3.png
    ground_stage_4.png
    thumb_stage_1.png                   ← C（卡片預覽）
    thumb_stage_2.png
    thumb_stage_3.png
    thumb_stage_4.png
    road_tile.png                       ← E/F（Phase 3，全關共用或每關一張）
```

**命名規則**：全小寫、底線分詞、**純 ASCII**（避免影響 `main.cpp:419-421` 的 CJK codepoint 掃描）。
副檔名統一 `.png`（§3.2 的 JPG 選項僅在容量吃緊時使用，且 `game_config.json` 路徑須同步改）。
`CMakeLists.txt:77-81` 的 `copy_directory` 是 **POST_BUILD**：**不需改 CMake**，但只有執行檔重新連結時才會把
`assets/` 複製到 build 輸出；只改圖檔時請重新 build（或直接從專案根目錄啟動，讓執行檔讀原始 `assets/`，見 §5.5）。

### 3.5 製作規範（給美術的 checklist）

| 項目 | 規定 | 理由 |
|---|---|---|
| 色彩空間 | sRGB，**不嵌入 ICC profile** | raylib 不做色彩管理，嵌入 profile 會導致跨平台色差 |
| 天空圖下緣 | **最後 8 px 漸變到該關卡地面色**（stage_1/2/3 = `#1C262E`，stage_4 = `#5C4028`） | 避免天空與地面接縫出現硬邊 |
| 天空圖**不可**有低空細節 | 雲、鳥、遠山最高只到圖高 60% | 椰子樹 sprite 會疊在天空下緣（`main.cpp:1240-1265`），會打架 |
| 不可含文字/Logo | 一律由 `DrawTextEx` 疊 | 中文字由 `NotoSansTC-Bold.otf` 渲染，圖內文字會糊 |
| Alpha | 天空/地面/道路 = **全不透明**；選單背景可含 alpha | 不透明才能用 JPG 省容量 |
| 檔案大小上限 | 天空 ≤ 400 KB、地面 ≤ 600 KB、選單 ≤ 800 KB、卡片 ≤ 80 KB | 磁碟：4×400 + 4×600 + 800 + 4×80 ≈ **5.1 MB**（Phase 3 再加 road_tile）。GPU 解壓後：天空 2048×256×4B≈2 MB/張、地面 1024²×4B≈4 MB/張，全載約 25~30 MB，可接受 |
| 無縫 tile 檢查 | 用 Photoshop「其他 → 位移」檢查 50% 位移後無接縫 | 滾動時接縫會很明顯 |
| 道路 tile 對齊 | 左右邊緣各留 8 px 純色邊，紅白路緣畫在 tile 內側 | 避免紋理採樣溢出（clamp/wrap 邊界） |
| 紋理過濾 | 天空/選單用 `BILINEAR`（現況預設，`AssetManager.cpp:26`）；道路 tile 若走像素風需 `POINT` | 需在 `AssetManager` 增加過濾模式參數 |
| 紋理包裹（wrap） | 天空 tile、地面 tile、道路 tile 一律 **`REPEAT`**；選單/卡片維持 `CLAMP`（raylib 預設） | 目前 `AssetManager` **沒有** wrap 設定；沒有 `REPEAT` 就無法靠 UV 超出 [0,1] 來無縫重複（Phase 0.6 補上） |

### 3.6 視差對應公式（天空圖）

```
s        = horizonY / texH                      // 等比縮放，高度剛好貼滿地平線以上區域
srcW     = viewportW / s                        // 畫面 1280 px 對應的來源寬度（2048×256 → ≈1524 px）
srcX     = wrap( (car.distanceM × skyScrollRate + lut.offsetAtP(0.0f) × skyParallaxFactor) / s , texW )
src rect = { srcX, 0, srcW, texH }  →  dst rect = { 0, 0, viewportW, horizonY }
```

> `skyScrollRate`、`skyParallaxFactor` 的單位都是**螢幕像素**，除以 `s` 才換算成來源像素，
> 這樣水平與垂直縮放比一致、不會壓扁。`srcX + srcW` 可能超過 `texW`：搭配 `REPEAT` 一次
> `DrawTexturePro` 即可（UV 超出 1.0 由硬體環繞），**不需要拆成兩次繪製，也不會有拆縫**。
> 若 `texW < srcW`（圖太窄、無法覆蓋整個畫面），`skyWindow()` 回報 `tiled=false`，
> 改為整張拉伸到 `skyRect`（降級行為，僅供 1280×215 非捲動圖使用）。

| 參數 | 建議預設 | 說明 |
|---|---|---|
| `skyScrollRate` | `0.02` | 每公尺滾動 0.02 螢幕 px，遠景緩慢移動 |
| `skyParallaxFactor` | `0.25` | 把 ±374 px 的最大曲率位移壓到 **±94 px**（Debug bias 極限 ±699 px → ±175 px），2048 寬 tile 綽綽有餘 |

---

## 4. 預計執行方式（Implementation Plan）

### 4.0 總原則

1. **每個區塊都有 `if (tex) 畫圖 else 畫原本程式`**，缺檔 = 自動降級，絕不崩潰。
2. **每個區塊都有 Debug 開關**（`F1` 面板），可即時切換圖檔/程式繪製做 A/B 比對。
3. **幾何算式一律抽成 header-only 純函式**，放 `gta_core` 可測範圍。
4. 每個 Phase 結束都要 `ctest` 全綠 + 手動跑四關卡。

---

### Phase 0：基礎建設（1 天，無視覺變更）

#### 0.1 新增 `src/render/BackgroundLayout.hpp`（header-only，純 C++17，無 raylib）

設計原則：**常數只有一個來源**。`RoadGeometry`（`Projection.hpp:34-43`）本身是無 raylib 的 header-only，
新 header 直接 include 它，`horizonY / viewportW / viewportH / roadNearW / roadFarW` 全部從它取值，
不再另寫一份 `1280/720/215`；道路條帶幾何也改由 `roadStrip()` 提供，並在 Phase 0.7 讓
`drawOutRunRoadLUT` 實際呼叫它，這樣**單元測試測到的就是遊戲實際使用的算式**。

```cpp
#pragma once
#include <algorithm>
#include <cmath>
#include "sim/Projection.hpp"   // RoadGeometry / RoadCurveLUT（無 raylib 依賴，gta_tests 已在使用）

namespace gta::render {

struct RectF { float x = 0, y = 0, w = 0, h = 0; };

/// 天空繪製視窗：src 給 DrawTexturePro 的來源矩形，dst 為目標矩形。
/// tiled=true 時 src.x + src.w 可能超過 texW，繪製端需讓該紋理設為 REPEAT（見 Phase 0.6），一次繪製即可。
struct SkyWindow {
    RectF src;
    RectF dst;
    bool  tiled = false;   // false = 圖太窄不能捲動，整張貼滿 dst（降級行為）
};

struct BackgroundLayout {
    float viewportW = 1280.0f, viewportH = 720.0f, horizonY = 215.0f;

    /// 唯一建構入口：直接取 RoadGeometry，避免與 Projection.hpp 常數脫鉤。
    static BackgroundLayout from(const sim::RoadGeometry& g) {
        BackgroundLayout L;
        L.viewportW = g.viewportW; L.viewportH = g.viewportH; L.horizonY = g.horizonY;
        return L;
    }

    RectF skyRect()    const { return {0.0f, 0.0f, viewportW, horizonY}; }
    RectF groundRect() const { return {0.0f, horizonY, viewportW, viewportH - horizonY}; }
    RectF menuRect()   const { return {0.0f, 0.0f, viewportW, viewportH}; }

    /// 關卡卡片預覽矩形。對齊 main.cpp:1162-1165（r.x+14 / r.y+84 / r.width-28 / 140）。
    /// 真實卡片 r = {56 + i*296, 214, 278, 440} → 第 0 張 thumb = {70, 298, 250, 140}。
    RectF cardThumbRect(RectF card) const {
        return {card.x + 14.0f, card.y + 84.0f,
                std::max(0.0f, card.w - 28.0f), 140.0f};
    }

    /// 天空視差視窗。等比縮放 s = horizonY / texH，畫面寬對應來源寬 srcW = viewportW / s。
    /// scrollRate / parallaxFactor 的單位是「螢幕像素」，除以 s 換成來源像素（水平垂直縮放比一致，不壓扁）。
    /// 紋理寬度 < 1.05 × srcW 視為「不可捲動的整張圖」（如 1280×215）：整張貼滿，不做捲動。
    SkyWindow skyWindow(float texW, float texH, float distanceM, float horizonCurveOffset,
                        float scrollRate, float parallaxFactor) const {
        SkyWindow w;
        w.dst = skyRect();
        w.src = {0.0f, 0.0f, texW, texH};
        if (texW <= 0.0f || texH <= 0.0f) return w;
        const float s    = horizonY / texH;
        const float srcW = viewportW / s;
        if (texW < srcW * 1.05f) return w;                 // 降級：整張貼滿
        float x = std::fmod((distanceM * scrollRate + horizonCurveOffset * parallaxFactor) / s, texW);
        if (x < 0.0f) x += texW;
        w.src = {x, 0.0f, srcW, texH};
        w.tiled = true;
        return w;
    }
};

/// 單一道路條帶（梯形）的幾何；算式一字不差搬自 main.cpp:166-173。
struct RoadStripGeom {
    float yTop, yBot, cxTop, cxBot, rwTop, rwBot;
};

inline RoadStripGeom roadStrip(const sim::RoadGeometry& g, const sim::RoadCurveLUT& lut,
                               int strip, int strips) {
    const float p0 = static_cast<float>(strip)     / static_cast<float>(strips);
    const float p1 = static_cast<float>(strip + 1) / static_cast<float>(strips);
    RoadStripGeom r{};
    r.yTop  = g.horizonY + p0 * (g.viewportH - g.horizonY);
    r.yBot  = g.horizonY + p1 * (g.viewportH - g.horizonY) + 1.0f;   // +1.0f 防縫隙（main.cpp:169）
    r.rwTop = g.roadFarW + p0 * (g.roadNearW - g.roadFarW);
    r.rwBot = g.roadFarW + p1 * (g.roadNearW - g.roadFarW);
    r.cxTop = g.viewportW * 0.5f + lut.offsetAtP(p0);
    r.cxBot = g.viewportW * 0.5f + lut.offsetAtP(p1);
    return r;
}
// 柏油半寬 = rw*0.50、路緣外緣半寬 = rw*0.54、車道線 = rw*0.25，維持在 drawOutRunRoadLUT 內用 rwTop/rwBot 計算。
// 注意：不要把 manualCurveBias 當 x 位移加進 cx —— 它是加在「曲率」上（Projection.hpp:74），已包含在 lut 內。

} // namespace gta::render
```

> `BackgroundLayout.hpp` 放 `src/render/` 時，`gta_tests` 的 include path 抓得到
> （`CMakeLists.txt:52` 已 `target_include_directories(gta_core PUBLIC .../src)`，✅ 可直接 include）。

#### 0.2 擴充 `StageDef` 與 `GameConfig`（`src/config/GameConfig.hpp:90-123`）

```cpp
// StageDef 內，接在 sideTheme 之後：
    std::string skyImage;                  // "assets/backgrounds/sky_stage_1.png"（空字串 = 走原程式繪製路徑）
    std::string groundImage;               // "assets/backgrounds/ground_stage_1.png"
    std::string cardThumbImage;            // "assets/backgrounds/thumb_stage_1.png"
    float       skyScrollRate     = 0.02f; // 螢幕 px / 公尺
    float       skyParallaxFactor = 0.25f;

// 新增（StageDef 之前）：
struct BackgroundConfig {
    std::string menuImage;                 // "assets/backgrounds/menu_bg.png"（空字串 = 不用）
    bool enableSkyImage    = true;
    bool enableGroundImage = true;
    bool enableMenuImage   = true;
};

// GameConfig 內加一個成員：
    BackgroundConfig background;
```

#### 0.3 擴充 `ConfigLoader`（`src/config/ConfigLoader.cpp:159-162` 之後；頂層 `background` 解析加在 `stages` 解析旁）

```cpp
// stage 內：
    s.skyImage          = st.value("sky_image", "");
    s.groundImage       = st.value("ground_image", "");
    s.cardThumbImage    = st.value("card_thumb_image", "");
    s.skyScrollRate     = st.value("sky_scroll_rate", 0.02f);
    s.skyParallaxFactor = st.value("sky_parallax_factor", 0.25f);

// root 層：
    if (root.contains("background")) {
        const auto& b = root["background"];
        cfg.background.menuImage         = b.value("menu_image", "");
        cfg.background.enableSkyImage    = b.value("enable_sky_image", true);
        cfg.background.enableGroundImage = b.value("enable_ground_image", true);
        cfg.background.enableMenuImage   = b.value("enable_menu_image", true);
    }
```

> ✅ 已確認 `savePhysicsToDisk`（`ConfigLoader.cpp:206-249`）是「讀整個 root → 只改 `physics` → `dump(2)` 回寫」，
> **新增欄位不會被 Debug 面板存檔洗掉**。（附帶行為：`dump(2)` 會把整份 JSON 的鍵重排為字母序，這是既有行為。）

#### 0.4 擴充 `game_config.json`（每個 stage 物件內）

```json
      "sky_image": "assets/backgrounds/sky_stage_1.png",
      "ground_image": "assets/backgrounds/ground_stage_1.png",
      "card_thumb_image": "assets/backgrounds/thumb_stage_1.png",
      "sky_scroll_rate": 0.02,
      "sky_parallax_factor": 0.25
```

頂層新增：
```json
  "background": {
    "menu_image": "assets/backgrounds/menu_bg.png",
    "enable_sky_image": true,
    "enable_ground_image": true,
    "enable_menu_image": true
  }
```

路徑慣例與現有 sprite 相同（`assets/...`，相對於執行時的工作目錄）。圖檔尚未產出前這些路徑指向不存在的檔案，
`getTexture()` 回 `nullptr` → 自動走原路徑，不影響遊戲。

#### 0.5 擴充 `M1DebugState`（`src/ui/DebugPanel.hpp:12-22`）與「有效開關」規則

```cpp
    bool useSkyImage    = true;
    bool useGroundImage = true;
    bool useMenuImage   = true;
    bool skyOutsideShakeCam = false;   // §2.2 限制 5 的實驗開關（需配合 Phase 1.6 拆函式才有效）
```

並在 `DebugPanel.cpp` 加三個 `ImGui::Checkbox`（設定檔已停用的項目顯示為 disabled）+ 顯示 `assets.loadedTextureCount()`。

**有效開關規則（兩種開關同時存在時的唯一定義）**：

```cpp
struct BackgroundParams {            // 每幀在 main.cpp 組一次，傳給繪圖函式
    bool sky, ground, menu, skyOutsideShake;
};
// sky    = cfg.background.enableSkyImage    && debugUi.useSkyImage;
// ground = cfg.background.enableGroundImage && debugUi.useGroundImage;
// menu   = cfg.background.enableMenuImage   && debugUi.useMenuImage;
```

即 **設定檔 AND Debug 勾選**：Debug 面板只能「關」，不能強制開啟被設定檔停用的項目；
設定檔熱重載（`pollHotReload`）後下一幀自動生效，不需額外狀態同步。
`BackgroundParams`、`BackgroundLayout`、`AssetManager&` 三者皆作為參數傳入
`drawMenuParallaxBg` / `drawOutRunRoadLUT`（簽名變更見 Phase 1.1）。

#### 0.6 `AssetManager` 支援過濾與包裹模式（天空/地面 tile 必要，不再是選用）

`AssetManager.hpp:19` 加：

```cpp
enum class TexFilter { Bilinear, Point };
enum class TexWrap   { Clamp, Repeat };
const Texture2D* getTexture(const std::string& path, bool generateMipmaps = false,
                            TexFilter filter = TexFilter::Bilinear, TexWrap wrap = TexWrap::Clamp);
```

- 預設參數維持現行行為（Bilinear + Clamp），**不影響現有 sprite**。
- raylib 的 `LoadTexture` 預設是 `CLAMP`；`REPEAT` 要在載入後 `SetTextureWrap(tex, TEXTURE_WRAP_REPEAT)`。
- **快取以 path 為鍵，第一次載入的參數就是最終參數**：同一個路徑必須永遠用相同的 `filter/wrap` 呼叫。
- ⚠️ `reloadAllTextures()`（`AssetManager.cpp:33-48`）重載後只重設 mipmap/filter（`textureMipFlags_`），
  **不會恢復 wrap**。必須把 `textureMipFlags_` 擴充為 `struct TexParams { bool mip; TexFilter filter; TexWrap wrap; }`
  並在重載後三者全部重新套用，否則按下 Reload Textures 後 tile 會從 REPEAT 變回 CLAMP（天空/地面拉伸、出現接縫）。

#### 0.7 讓 `drawOutRunRoadLUT` 實際使用 `roadStrip()`（純搬運，無視覺變更）

把 `main.cpp:166-173` 的 `p0/p1/y0/y1/rw0/rw1/cx0/cx1` 算式替換為 `roadStrip(geo, lut, i, kStrips)` 的回傳值；
其餘（`band`、顏色、`drawTrap` 四種梯形）一字不改（`band` 仍需 `p0` 來呼叫 `geo.zRelFromP(p0)`，該行保留）。驗收：§5.3 道路區域 MAE = 0。
這一步是 Phase 1 之前的「重構護欄」，也是 §5.1 `roadStrip` 測試能代表遊戲實際行為的前提。

---

### Phase 1：天空 + 選單 + 卡片（1 天，低風險）

#### 1.1 改動清單

| 檔案 | 位置 | 動作 |
|---|---|---|
| `src/main.cpp` | `140` `drawOutRunRoadLUT` 簽名 | 新增參數 `assets::AssetManager& assets, const render::BackgroundLayout& layout, const BackgroundParams& bg`（`BackgroundParams` 見 Phase 0.5） |
| `src/main.cpp` | `152-154` 天空 | 插入圖檔分支（§1.2） |
| `src/main.cpp` | `1223` 呼叫點 | 補上述三個參數；`layout` 由 `BackgroundLayout::from(roadGeo)` 建立一次 |
| `src/main.cpp` | `123` `drawMenuParallaxBg` 簽名 | 新增 `assets::AssetManager& assets, const config::BackgroundConfig& bgCfg, bool useMenuImage` |
| `src/main.cpp` | `1060, 1090, 1095, 1128, 1185, 1463` 六個呼叫點 | 補參數（`useMenuImage = bg.menu`） |
| `src/main.cpp` | `124` 漸層 | 插入圖檔分支（§1.3） |
| `src/main.cpp` | `1162-1165` 卡片色塊 | 插入圖檔分支（§1.4） |

#### 1.2 天空程式碼草圖（取代 `main.cpp:152-154`）

```cpp
// 原本：
//   DrawRectangleGradientV(0, 0, W, horizonY,
//                          parseHexColor(stage.skyTopHex),
//                          parseHexColor(stage.skyBotHex));

const Texture2D* sky = (bg.sky && !stage.skyImage.empty())
    ? assets.getTexture(stage.skyImage, false, TexFilter::Bilinear, TexWrap::Repeat)   // 路徑固定用同一組參數
    : nullptr;
if (sky) {
    const auto win = layout.skyWindow(static_cast<float>(sky->width), static_cast<float>(sky->height),
                                      distanceM, lut.offsetAtP(0.0f),
                                      stage.skyScrollRate, stage.skyParallaxFactor);
    // tiled 時 src.x + src.w 可能 > texW：紋理為 REPEAT，一次繪製即可，無拆縫
    DrawTexturePro(*sky,
                   Rectangle{win.src.x, win.src.y, win.src.w, win.src.h},
                   Rectangle{win.dst.x, win.dst.y, win.dst.w, win.dst.h},
                   Vector2{0, 0}, 0.0f, WHITE);
} else {
    DrawRectangleGradientV(0, 0, W, horizonY,
                           gta::assets::parseHexColor(stage.skyTopHex),
                           gta::assets::parseHexColor(stage.skyBotHex));   // 原路徑，一字不改
}
```

> 取樣邏輯（等比縮放、`srcW = viewportW / s`、`REPEAT`）集中在 `BackgroundLayout::skyWindow()`（Phase 0.1），
> 由單元測試保護；繪圖端只做「取 `SkyWindow` → `DrawTexturePro`」。
> ⚠️ 「`src.x + src.w` 超出紋理寬度時由 `REPEAT` 環繞」是依 raylib 5.5 `DrawTexturePro` 的 UV 計算
> 推得的行為，**需在 Phase 1 驗收時以實機確認無接縫**（§5.7 清單）；若實測異常，退路是拆成兩次
> `DrawTexturePro`（主段 + 補頭段），算式由 `skyWindow()` 一併提供。

#### 1.3 選單背景草圖（`main.cpp:124`）

```cpp
const Texture2D* bgTex = (useMenuImage && !bgCfg.menuImage.empty())
    ? assets.getTexture(bgCfg.menuImage, false) : nullptr;
Color gridCol{56, 189, 248, 48};
if (bgTex) {
    DrawTexturePro(*bgTex, Rectangle{0, 0, (float)bgTex->width, (float)bgTex->height},
                   Rectangle{0, 0, W, H}, Vector2{0, 0}, 0.0f, WHITE);
    gridCol.a = 28;   // 網格保留當疊層但調淡，讓畫面仍有「流動感」
} else {
    DrawRectangleGradientV(0, 0, (int)W, (int)H, Color{9,13,22,255}, Color{30,41,59,255});   // 原路徑
}
// 之後沿用原本 main.cpp:125-137 的視差與網格迴圈（gridCol 改為上面的變數）
```

#### 1.4 卡片預覽草圖（`main.cpp:1162-1165`）

```cpp
// 真實卡片 r = {56 + i*(278+18), 214, 278, 440}（main.cpp:1151-1156）→ thumb 第 0 張 = {70, 298, 250, 140}
const gta::render::RectF thumb = layout.cardThumbRect({r.x, r.y, r.width, r.height});
const Texture2D* th = !st.cardThumbImage.empty() ? assets.getTexture(st.cardThumbImage, false) : nullptr;
if (th) {
    DrawTexturePro(*th, Rectangle{0, 0, (float)th->width, (float)th->height},
                   Rectangle{thumb.x, thumb.y, thumb.w, thumb.h},
                   Vector2{0, 0}, 0.0f, unlocked ? WHITE : Fade(GRAY, 0.5f));
} else {
    DrawRectangleGradientV(static_cast<int>(r.x + 14), static_cast<int>(r.y + 84),
                           static_cast<int>(r.width - 28), 140,
                           parseHexColor(st.skyTopHex), parseHexColor(st.skyBotHex));   // 原路徑，一字不改
}
```

> 註：圖檔分支對**未解鎖**卡片加了半透明灰（新行為，刻意）；原漸層分支不變、不分解鎖狀態。
> **額外好處**：卡片預覽改用真實關卡縮圖後，`menu0002.png` 的「四張卡片長得一樣」問題直接解決。

#### 1.5 交付物
- 4 張天空圖 + 1 張選單圖 + 4 張卡片圖（可先用 `tools/` 寫腳本把現有漸層**匯出成 PNG** 當佔位圖，確保管線先通）

#### 1.6（選用）天空移出震動相機

目前天空畫在 `drawOutRunRoadLUT` 內、位於 `BeginMode2D(shakeCam)`（`main.cpp:1220-1341`）之中。
要讓 `skyOutsideShakeCam` 真正有效，必須**先把天空拆成獨立函式 `drawSky(...)`**：

1. `drawOutRunRoadLUT` 接受 `bool drawSkyInside`；`bg.skyOutsideShake == true` 時傳 `false`。
2. 主迴圈在 `BeginMode2D` 之前呼叫 `drawSky(...)`。
3. 地面/道路仍在震動相機內，會相對天空位移：天空矩形下緣需多畫 ≥ 最大震動位移的像素（上限以
   `shakeCam.offset` 實際範圍為準），避免地平線處露出清屏色 `(9,13,22)`。

預設關閉；開啟會改變撞車手感，需在 §5.7 人工驗收。

---

### Phase 2：地面/路旁（1.5 天，中風險）

#### 2.1 兩個方案，先做 D 再評估 D′

**方案 D（平面貼圖，0.5 天）** — 只把 `main.cpp:156-159` 換掉：
```cpp
const Texture2D* g = (bg.ground && !stage.groundImage.empty())
    ? assets.getTexture(stage.groundImage, false) : nullptr;
if (g) {
    const auto gr = layout.groundRect();
    DrawTexturePro(*g, Rectangle{0, 0, (float)g->width, (float)g->height},
                   Rectangle{gr.x, gr.y, gr.w, gr.h}, Vector2{0, 0}, 0.0f, WHITE);
} else {
    DrawRectangle(0, horizonY, W, H - horizonY, groundCol);   // 原路徑
}
```
- ✅ 極簡單、零風險；能解決「四關辨識度」（§1.1 問題 1）
- ❌ **沒有透視、沒有滾動**，**不能**解決「速度感」（§1.1 問題 2）→ 只當過渡

**方案 D′（透視滾動條帶，1 天）** — 複用現有 56 條帶迴圈：
- 地面圖做成 **1024×1024 四向無縫 tile**，載入時 `TexWrap::Repeat`，且建議 **`generateMipmaps = true`**
  （地平線附近一條帶涵蓋的世界深度很長，沒有 mipmap 會嚴重閃爍/摩爾紋）
- V 軸 = 世界深度（**未 wrap 的連續值**，交給 `REPEAT`）：
  `v0 = (distanceM + zRelFromP(p0)) / tileWorldM`、`v1 = (distanceM + zRelFromP(p1)) / tileWorldM`；
  為避免浮點精度流失，同一條帶內先扣掉 `vBase = floor(v0)`（`v0 -= vBase; v1 -= vBase`）。
  （`zRelFromP` 見 `Projection.hpp:55`，**必須用它，不能用 p 線性對應**，理由見 §3.3）
- U 軸 = 相對路寬的橫向座標：`u = (x - cx) / (rw * tileRoadWidths)`，使紋理橫向縮放隨透視（`rw`）變化，
  `tileRoadWidths` 為一個 tile 橫跨幾倍路寬（建議 1.5~2，可調）
- 繪製方式同 Phase 3 的 rlgl 帶紋理三角形（見 Phase 3.2），範圍是「道路兩側」：
  左 `0 → cx - curbHalf`、右 `cx + curbHalf → W`，中間留給道路，避免遮到後面的柏油帶
- ⚠️ 同一條帶在遠處涵蓋的世界深度很長，UV 在條帶內是**仿射內插**（非透視正確）；
  56 條帶下近處誤差可忽略，遠處需實機檢查是否有「條帶感」

#### 2.2 建議
先上 **D** 取得「四關辨識度」的立即改善，再視時程決定是否投入 **D′** 取得「速度感」。

---

### Phase 3：道路柏油/路緣紋理化（2–3 天，高風險，**可選**）

#### 3.1 為什麼最難
見 §2.2 限制 1（動態彎曲）與限制 2（`DrawTexturePro` 不能畫任意四邊形）。

#### 3.2 實作方式：rlgl 帶紋理三角形

新增 `src/render/TexturedQuad.hpp`：
```cpp
#pragma once
#include <raylib.h>
#include <rlgl.h>

namespace gta::render {
/// 以兩個三角形畫出「梯形 + 紋理座標」。用於 OutRun 型道路帶，DrawTexturePro 無法勝任。
/// ⚠️ 頂點順序必須與現有 drawTrap（main.cpp:180-183）相同：
///    三角形 1 = 左上 → 左下 → 右下；三角形 2 = 左上 → 右下 → 右上。
///    raylib 預設開背面剔除、要求「逆時針」，順序反了整條道路會消失。
inline void drawTexturedTrap(
    const Texture2D& tex,
    float x0L, float x0R, float yTop,
    float x1L, float x1R, float yBot,
    float u0L, float u0R, float u1L, float u1R,   // 上/下邊各自的 U（地面條帶需要；道路可傳 0,1,0,1）
    float v0, float v1,
    Color tint = WHITE)
{
    if (rlCheckRenderBatchLimit(6)) rlDrawRenderBatchActive();
    rlSetTexture(tex.id);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    // 三角形 1：左上 → 左下 → 右下
    rlTexCoord2f(u0L, v0); rlVertex2f(x0L, yTop);
    rlTexCoord2f(u1L, v1); rlVertex2f(x1L, yBot);
    rlTexCoord2f(u1R, v1); rlVertex2f(x1R, yBot);
    // 三角形 2：左上 → 右下 → 右上
    rlTexCoord2f(u0L, v0); rlVertex2f(x0L, yTop);
    rlTexCoord2f(u1R, v1); rlVertex2f(x1R, yBot);
    rlTexCoord2f(u0R, v0); rlVertex2f(x0R, yTop);
    rlEnd();
    rlSetTexture(0);
}
}
```

> 顏色呼叫是 `rlColor4ub`（rlgl 沒有 `rlColori`）。實作時以 raylib 5.5 的 `rlgl.h` 為準核對函式名稱。
> 驗收第一步：先用 `Color{255,0,255,255}` 的純色紋理畫一條道路，確認梯形**可見**（排除剔除問題）再換上正式圖。

`main.cpp:180-183` 的 `drawTrap` lambda 改為雙軌：
```cpp
auto drawTrapTextured = [&](float x0L,float x0R,float yT,float x1L,float x1R,float yB,
                            float v0,float v1, Color tint) {
    drawTexturedTrap(*roadTex, x0L,x0R,yT, x1L,x1R,yB, 0.0f,1.0f,0.0f,1.0f, v0,v1, tint);
};
```

#### 3.3 V 座標計算（對齊 §3.3 的深度非線性）
```cpp
constexpr float kTileWorldM = 2.0f / 0.28f;   // 一個完整紅白循環 = 7.1428…m，與 main.cpp:176 的 0.28 同源（不要寫死 7.143）
const float worldZ0 = distanceM + geo.zRelFromP(p0);
const float worldZ1 = distanceM + geo.zRelFromP(p1);
float v0 = worldZ0 / kTileWorldM;
float v1 = worldZ1 / kTileWorldM;
const float vBase = std::floor(v0);   // 條帶內相對化，避免大數浮點誤差
v0 -= vBase; v1 -= vBase;             // 不 fmod、不拆段：交給 TEXTURE_WRAP_REPEAT 處理 v1 > 1
```

#### 3.4 必要配套
- `CMakeLists.txt`：`GrandTaipeiAuto` 已 link `raylib`（`CMakeLists.txt:63-67`），`rlgl.h` 隨 raylib 提供，**不需新增依賴** ✅
- 紋理需以 `TexWrap::Repeat` 載入（Phase 0.6），且 `reloadAllTextures()` 必須保留 wrap 設定
- **紅白節奏二選一**：若 tile 圖本身已含紅白路緣條紋，就**不要**再套 `band` 的 tint（否則條紋疊兩次且相位可能不一致）；
  若 tile 是純柏油 + 白線、紅白仍由程式控制，則保留 `band` 邏輯當 tint 來源
  （`band==0` 用白 tint、`band==1` 用 `Fade(GRAY,0.9)`）以維持現有節奏

#### 3.5 建議
**Phase 3 列為可選**。若時程緊，Phase 1 + 2(D) 可解決 §1.1 的問題 1、3、4、5；
**問題 2（地面速度感）需要 Phase 2′（D′）或 Phase 3 才能解決**。

---

## 5. 如何驗證（Verification）

### 5.1 無頭單元測試（`tests/test_core_sim.cpp`，接在 `188-198` 之後）

> 測試要測的是**遊戲實際使用的算式**：`BackgroundLayout` 由 `RoadGeometry` 建立，`roadStrip()` 被
> `drawOutRunRoadLUT` 實際呼叫（Phase 0.7），不是另寫一份再自己驗自己。

```cpp
#include "render/BackgroundLayout.hpp"
#include "config/ConfigLoader.hpp"
#include <filesystem>
#include <fstream>

TEST_CASE("BackgroundLayout derives its rects from RoadGeometry") {
    const gta::sim::RoadGeometry g;                       // 1280x720, horizonY=215
    const auto L = gta::render::BackgroundLayout::from(g);
    CHECK(L.skyRect().w == 1280.0f && L.skyRect().h == 215.0f);
    CHECK(L.groundRect().y == 215.0f && L.groundRect().h == 505.0f);
    CHECK(L.menuRect().w == 1280.0f && L.menuRect().h == 720.0f);
}

TEST_CASE("Card thumb rect matches real stage cards (main.cpp:1151-1165)") {
    const auto L = gta::render::BackgroundLayout::from(gta::sim::RoadGeometry{});
    // 真實卡片：r = {56 + i*(278+18), 214, 278, 440}
    const auto t0 = L.cardThumbRect({56.0f, 214.0f, 278.0f, 440.0f});
    CHECK(t0.x == 70.0f && t0.y == 298.0f);
    CHECK(t0.w == 250.0f && t0.h == 140.0f);              // 不是 251：278 - 28 = 250
    const auto t3 = L.cardThumbRect({56.0f + 3 * 296.0f, 214.0f, 278.0f, 440.0f});
    CHECK(t3.x == 958.0f);
}

TEST_CASE("skyWindow keeps aspect, wraps source X, and degrades for narrow textures") {
    const auto L = gta::render::BackgroundLayout::from(gta::sim::RoadGeometry{});
    // 2048x256 tile：s = 215/256，srcW = 1280/s ≈ 1524.09
    const auto a = L.skyWindow(2048.0f, 256.0f, 0.0f, 0.0f, 0.02f, 0.25f);
    CHECK(a.tiled);
    CHECK(a.src.x == doctest::Approx(0.0f));
    CHECK(a.src.w == doctest::Approx(1280.0f * 256.0f / 215.0f).epsilon(0.001));
    CHECK(a.dst.w == 1280.0f);
    CHECK(a.dst.h == 215.0f);
    // 負位移與超大距離都要 wrap 回 [0, texW)
    const auto b = L.skyWindow(2048.0f, 256.0f, 0.0f, -374.0f, 0.0f, 0.25f);
    CHECK((b.src.x >= 0.0f && b.src.x < 2048.0f));
    const auto c = L.skyWindow(2048.0f, 256.0f, 100000.0f, 0.0f, 0.02f, 0.25f);
    CHECK((c.src.x >= 0.0f && c.src.x < 2048.0f));
    // 1280x215 單張圖：不可捲動，整張貼滿
    const auto d = L.skyWindow(1280.0f, 215.0f, 5000.0f, 300.0f, 0.02f, 0.25f);
    CHECK(!d.tiled);
    CHECK(d.src.x == 0.0f);
    CHECK(d.src.w == 1280.0f);
}

TEST_CASE("roadStrip matches Projection.hpp mapping and keeps the +1px overlap") {
    const gta::sim::RoadGeometry g;
    const gta::sim::RoadCurveLUT zero{};                  // 全 0 → 直路
    const auto first = gta::render::roadStrip(g, zero, 0, 56);
    CHECK(first.yTop == 215.0f);
    CHECK(first.rwTop == 210.0f);
    CHECK(first.cxTop == 640.0f);
    const auto last = gta::render::roadStrip(g, zero, 55, 56);
    CHECK(last.yBot == doctest::Approx(721.0f));          // 720 + 1.0f 防縫隙
    CHECK(last.rwBot == doctest::Approx(1080.0f));
    // 相鄰條帶：上一條的 yBot 比下一條的 yTop 多 1px（重疊）
    const auto s10 = gta::render::roadStrip(g, zero, 10, 56);
    const auto s11 = gta::render::roadStrip(g, zero, 11, 56);
    CHECK(s10.yBot - s11.yTop == doctest::Approx(1.0f));
    // 有彎道時 cx 必須等於 640 + lut.offsetAtP(p)
    gta::sim::RoadCurveLUT bent{};
    for (int i = 0; i < gta::sim::RoadCurveLUT::kSlices; ++i) bent.offsetAtPIndex[static_cast<size_t>(i)] = 10.0f * i;
    const auto m = gta::render::roadStrip(g, bent, 28, 56);
    CHECK(m.cxTop == doctest::Approx(640.0f + bent.offsetAtP(28.0f / 56.0f)));
}

TEST_CASE("StageDef/BackgroundConfig image fields parse and default to empty") {
    namespace fs = std::filesystem;
    const fs::path p = fs::temp_directory_path() / "gta_bg_cfg_test.json";
    {
        std::ofstream o(p);
        o << R"({"stages":[
              {"id":"s1","sky_image":"assets/backgrounds/sky_stage_1.png",
               "ground_image":"assets/backgrounds/ground_stage_1.png",
               "card_thumb_image":"assets/backgrounds/thumb_stage_1.png",
               "sky_scroll_rate":0.5,"sky_parallax_factor":0.1},
              {"id":"s2"}
            ],
            "background":{"menu_image":"assets/backgrounds/menu_bg.png","enable_sky_image":false}})";
    }
    gta::config::ConfigLoader loader(p);
    gta::config::GameConfig cfg;
    std::string err;
    REQUIRE(loader.load(cfg, err));
    REQUIRE(cfg.stages.size() == 2);
    CHECK(cfg.stages[0].skyImage == "assets/backgrounds/sky_stage_1.png");
    CHECK(cfg.stages[0].skyScrollRate == doctest::Approx(0.5f));
    // 欄位缺失 → 空字串 / 預設值（= 走原程式繪製路徑）
    CHECK(cfg.stages[1].skyImage.empty());
    CHECK(cfg.stages[1].groundImage.empty());
    CHECK(cfg.stages[1].cardThumbImage.empty());
    CHECK(cfg.stages[1].skyScrollRate == doctest::Approx(0.02f));
    CHECK(cfg.stages[1].skyParallaxFactor == doctest::Approx(0.25f));
    CHECK(cfg.background.menuImage == "assets/backgrounds/menu_bg.png");
    CHECK(!cfg.background.enableSkyImage);
    CHECK(cfg.background.enableGroundImage);              // 未寫 → 預設 true
    fs::remove(p);
}
```

> **實作時的調整（Phase 0 完成後補記）**：`test_core_sim.cpp` 同時支援非 doctest 的 fallback 巨集，
> 因此實作版改用共用 `CHECK` 與 `nearf()`（不使用 `doctest::Approx` / `REQUIRE`），測試函式寫成一般函式後
> 由 `TEST_CASE` 與 fallback `main()` 各呼叫一次。另外 doctest 禁止在 `CHECK` 內直接用 `&&`，
> 檔案開頭改以 `#define CHECK(...) DOCTEST_CHECK((__VA_ARGS__))` 包住整個運算式
> （既有測試本來就有 `CHECK(a && b)`，不加這個巨集在 MSVC 上無法編譯）。
> `ConfigLoader::load` 對缺漏欄位寬容（皆為 `contains`/`value` 判斷），最小 JSON 即可載入。

執行：
```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure
```
**驗收標準**：原 **11** 個 TEST_CASE + 新增 **5** 個 = **16** 個全綠。

### 5.2 缺檔降級測試（最重要的一項）

| 步驟 | 預期結果 |
|---|---|
| 1. 正常執行 | 背景顯示圖檔 |
| 2. 把 `assets/backgrounds/sky_stage_1.png` 改名為 `.bak`，重啟 | **遊戲正常啟動**，天空回到原漸層，無 crash、無 spdlog error 以外異常 |
| 3. 把整個 `assets/backgrounds/` 刪除 | 遊戲完全等同改造前（四關卡、選單、卡片全部走原路徑） |
| 4. 圖檔損壞（用截斷到一半的 PNG，或把任意文字檔命名為 `sky_stage_1.png`） | `getTexture()` 回 `nullptr`（`AssetManager.cpp:19` `tex.id == 0`），自動降級，無 crash |

> ⚠️ **不要用「把 `.png` 改名為 `.jpg`、內容不變」當測項**：raylib 底層的 stb_image 以檔案內容偵測格式、
> 不看副檔名，該檔很可能仍然正常載入，測不出降級行為。損壞檔才是有效的失敗案例。
> （另：`fs::exists` 在 `AssetManager.cpp:15`、`tex.id == 0` 判斷在 `:19`。）
| 5. `game_config.json` 中 `sky_image` 設為 `""` | 走原路徑 |

### 5.3 視覺回歸（PowerShell 取色，無需 Python）

沿用 `docs/BACKGROUND_RENDERING.md` §7.4 的取色腳本，比對**改造前/後**：

| 測試點 | 座標 | 改造前實測 | 改造後預期 |
|---|---|---|---|
| 天空頂 | `play0001.png (100, 45)` | `(22,36,71)` | 圖檔對應像素（允許差異，但**不得為純黑/純白**） |
| 地平線位置 | 垂直掃描 x=100 | 跳變於 y=260 | **仍須在 y=260 ±2**（`horizonY` 不可被改動） |
| 地面色 | 青色橢圓區 | `(28,38,46)` | 圖檔像素，但**平均亮度應落在 20–60** 之間（不可過亮搶戲） |
| 道路柏油 | `(495, 323)` | `(47,52,63)` | Phase 1/2 應**完全不變**（確認沒誤動道路層） |
| 路緣紅 | `(495, 299)` | `(220,38,38)` | Phase 1/2 應**完全不變** |
| 中心黃線 | `(639, 600)` | `(250,204,21)` | Phase 1/2 應**完全不變** |

> **關鍵原則**：Phase 1/2 的驗收標準是「**道路層像素必須 100% 不變**」，
> 這保證了碰撞判定、GPS 小地圖、追捕系統的視覺基準沒有被動到。

自動比對腳本（MAE）：
```powershell
Add-Type -AssemblyName System.Drawing
function MAE($a,$b,$x0,$y0,$x1,$y1){
  $A=New-Object System.Drawing.Bitmap $a; $B=New-Object System.Drawing.Bitmap $b
  $s=0.0; $n=0
  for($y=$y0;$y -lt $y1;$y+=4){ for($x=$x0;$x -lt $x1;$x+=4){
    $p=$A.GetPixel($x,$y); $q=$B.GetPixel($x,$y)
    $s += [Math]::Abs($p.R-$q.R)+[Math]::Abs($p.G-$q.G)+[Math]::Abs($p.B-$q.B); $n++ }}
  $A.Dispose(); $B.Dispose(); return $s/$n/3.0
}
# 道路層應為 0
MAE 'before.png' 'after.png' 400 300 900 700
```
**驗收標準**：道路區域 MAE = 0（Phase 1/2）；天空區域 MAE 可 > 0 但需人工確認無接縫、無拉伸。

### 5.4 效能與記憶體

| 項目 | 方法 | 門檻 |
|---|---|---|
| FPS | `SetTargetFPS(60)`（`main.cpp:414`）已鎖 60，改用 `GetFPS()` 在 Debug 面板顯示 | 四關卡全程 ≥ 58 FPS |
| 每幀繪圖呼叫 | 天空由 1 次 `DrawRectangleGradientV` → 1~2 次 `DrawTexturePro` | 增量 ≤ 1 draw call |
| 紋理記憶體 | Debug 面板顯示 `assets.loadedTextureCount()`（`AssetManager.hpp:31`） | 以改造前**實測值 N** 為基準（`assets/sprites/` 有 12 個 PNG）；背景最多新增 **13 張**（選單 1 + 天空 4 + 地面 4 + 卡片 4，Phase 3 再 +1）→ 上限 **N + 13**。天空/地面為進入該關才載入，卡片在選關畫面一次載入 4 張 |
| 啟動時間 | 比對 `InitWindow` 到主選單第一幀 | 增量 ≤ 300 ms |
| 關卡切換 | 從 stage 1 跳到 stage 4 再跳回，觀察 `loadedTextureCount()` | **不應增加**（快取命中） |

### 5.5 熱重載驗證（美術工作流）

0. **先確認執行檔讀的是哪一份 `assets/`**：程式一律用相對路徑 `assets/...`（`main.cpp:401`、`AssetManager::getTexture`），
   讀的是**工作目錄**下的檔案。從專案根目錄啟動（`.\build\debug\Debug\GrandTaipeiAuto.exe`）→ 讀原始 `assets/`；
   從 build 輸出目錄啟動 → 讀 POST_BUILD 複製出來的那一份，此時改原始檔**不會**生效，
   必須改複製版，或重新 build 觸發 `copy_directory`（它只在執行檔重新連結時執行）。建議美術流程固定從專案根目錄啟動。
1. 遊戲運行中，`F1` 開 Debug 面板
2. 用繪圖軟體覆蓋 `assets/backgrounds/sky_stage_2.png`（**同名**）
3. 點 **Reload Textures**（`DebugPanel.cpp:67`）
4. 進入 stage 2 → 天空應立即更新，**不需重啟**；且 tile 仍為 `REPEAT`（接縫不應因重載而出現，見 Phase 0.6）
5. 改 `game_config.json` 的 `sky_image` 路徑 → `pollHotReload`（`main.cpp:630`）應自動生效
6. 取消勾選 Debug 的 `Use Sky Image`，或把設定檔 `enable_sky_image` 設 `false` → 立即回到漸層（有效開關 = 設定檔 AND Debug，見 Phase 0.5）

### 5.6 跨平台驗證

| 項目 | Windows (MSVC) | macOS (AppleClang) |
|---|---|---|
| 編譯 `/W4` vs `-Wall -Wextra -Wpedantic`（`CMakeLists.txt:70-74`） | 零警告 | 零警告 |
| 圖檔路徑大小寫 | 不敏感 | **敏感** → 必須確認 `sky_stage_1.png` 全小寫 |
| CJK 字型仍正常（`main.cpp:424-426`） | ✅ | ✅ |
| `assets/backgrounds/` 被 `copy_directory` 帶到執行檔旁（`CMakeLists.txt:77-81`） | ✅ | ✅ |

### 5.7 最終人工驗收清單

- [ ] 天空 `REPEAT` 環繞（`src.x + src.w > texW`）在實機**無接縫、無拉伸**（Phase 1.2 的依賴假設）
- [ ] 縮放視窗後天空/地面與純色版本相比沒有更糟（既有限制，§2.2 限制 4）
- [ ] （Phase 3）先用純洋紅紋理確認道路梯形可見（繞向/剔除檢查），再換正式圖
- [ ] 四關卡一眼可辨，且與卡片預覽圖一致
- [ ] 椰子樹與天空接縫自然，無硬邊、無雙重樹影
- [ ] 撞車震動時，天空行為符合預期（依 `skyOutsideShakeCam` 開關）
- [ ] 沙塵暴關卡：圖檔 + `main.cpp:1343-1349` 橘色霧氣疊層不互相抵消
- [ ] 終點線棋盤格仍清晰（`main.cpp:197-212` 未動）
- [ ] 教學模式 4 步驟提示框不被背景圖搶走對比
- [ ] 排行榜/說明/結算畫面背景正常
- [ ] 全部刪除 `assets/backgrounds/` 後，遊戲行為與改造前**逐像素相同**

---

## 6. 工作量與排程

| Phase | 項目 | 工時 | 風險 | 是否必要 |
|---|---|---|---|---|
| 0 | `BackgroundLayout.hpp`（含 `skyWindow`、`roadStrip`）+ config schema（`StageDef` + `BackgroundConfig`）+ Debug 開關 + `AssetManager` filter/wrap + `roadStrip` 重構（0.7）+ 5 個測試 | **1 天** | 低 | **必要** |
| 1 | 天空 + 選單 + 卡片圖檔化（含簽名變更與 6 個呼叫點） | 1 天 | 低 | **必要** |
| 1.6 | 天空移出震動相機（拆 `drawSky`） | 0.5 天 | 中 | 選用 |
| 1b | 產製 9 張圖（可先腳本匯出漸層佔位） | 0.5–2 天（視美術） | 低 | 必要 |
| 2 | 地面（方案 D） | 0.5 天 | 低 | 建議 |
| 2′ | 地面（方案 D′ 透視滾動） | 1 天 | 中 | 選用 |
| 3 | 道路 rlgl 紋理映射 | 2–3 天 | **高** | **可選** |
| — | 驗證、截圖、文件更新 | 0.5 天 | 低 | 必要 |
| | **合計（Phase 0+1+1b+2，不含 1.6）** | **3–5 天** | 低 | |
| | **合計（全做）** | **7–10.5 天** | 中 | |

**建議執行順序**：`Phase 0 → Phase 1 → 驗證 → Phase 2(D) → 驗證 →（時程允許才做 2′/3）`

---

## 7. 回滾策略

| 層級 | 操作 | 效果 |
|---|---|---|
| 執行期 | Debug 面板取消勾選 `Use Sky Image` | 立即回到程式繪製 |
| 設定檔 | `game_config.json` 的 `background.enable_sky_image: false` | 重啟後停用 |
| 設定檔 | 把 `sky_image` 設為 `""` | 該關卡停用 |
| 檔案層 | 刪除 `assets/backgrounds/` | 全部停用（`getTexture` 回 `nullptr`） |
| 程式層 | 每個新分支都是 `if (tex) ... else <原程式碼>`，`else` 分支**一字未改** | 可逐區塊 `git revert` |

> **設計保證**：只要 `else` 分支與改造前逐字相同，任何時刻都能把遊戲還原成
> `docs/BACKGROUND_RENDERING.md` §7 截圖驗證的狀態。

---

## 8. 附錄：本計畫引用的所有程式碼位置

| 檔案 | 行 | 內容 |
|---|---|---|
| `src/main.cpp` | 123-138 | `drawMenuParallaxBg` |
| `src/main.cpp` | 140-213 | `drawOutRunRoadLUT` |
| `src/main.cpp` | 152-154 | 天空漸層 ← **Phase 1 目標** |
| `src/main.cpp` | 156-159 | 地面純色 ← **Phase 2 目標** |
| `src/main.cpp` | 163-195 | 56 條道路帶 ← **Phase 3 目標** |
| `src/main.cpp` | 176 | `band = floor(worldZ*0.28)&1`（紅白節奏 7.143 m） |
| `src/main.cpp` | 197-212 | 終點線棋盤格（**不動**） |
| `src/main.cpp` | 1057 | `ClearBackground` |
| `src/main.cpp` | 1060,1090,1095,1128,1185,1463 | `drawMenuParallaxBg` 六個呼叫點 |
| `src/main.cpp` | 1162-1165 | 關卡卡片色塊 ← **Phase 1 目標** |
| `src/main.cpp` | 1220 / 1223 / 1341 | `BeginMode2D` / 背景呼叫 / `EndMode2D` |
| `src/main.cpp` | 1343-1349 | 霧氣疊層 |
| `src/main.cpp` | 467 | `RoadGeometry roadGeo` 宣告 |
| `src/main.cpp` | 630 | `pollHotReload` |
| `src/sim/Projection.hpp` | 35-43 | 視窗/地平線/路寬/深度/曲率參數 |
| `src/sim/Projection.hpp` | 55-62 | `zRelFromP`（Phase 2′/3 必備） |
| `src/sim/Projection.hpp` | 64-80 | `buildCurveLUT`（±325 px/單位曲率來源） |
| `src/assets/AssetManager.cpp` | 10-30 | `getTexture`（缺檔回 `nullptr`） |
| `src/assets/AssetManager.cpp` | 33-50 | `reloadAllTextures` |
| `src/assets/AssetManager.cpp` | 112 | `parseHexColor` |
| `src/assets/AssetManager.hpp` | 32 | `loadedTextureCount()` |
| `src/config/GameConfig.hpp` | 90-108 | `StageDef` ← **新增欄位處** |
| `src/config/ConfigLoader.cpp` | 159-162 | stage 欄位解析 ← **新增欄位處** |
| `src/config/ConfigLoader.cpp` | 206-249 | `savePhysicsToDisk`（已確認不丟新欄位） |
| `src/ui/DebugPanel.hpp` | 12-22 | `M1DebugState` ← **新增開關處** |
| `src/main.cpp` | 151-156 | 關卡卡片 `cardW=278 / cardH=440` / `r = {56+i*296, 214, 278, 440}` |
| `src/main.cpp` | 165-195 | 條帶迴圈（`p0/y0/y1/rw/cx` 在 166-173；`band` 176；`drawTrap` lambda 180-183） |
| `src/sim/Projection.hpp` | 74 | `curvature + manualBias`（bias 加在曲率上，不是 x） |
| `src/sim/Projection.hpp` | 83-90 | `projectWithLUT`：`cx` 不含玩家橫向位置 |
| `src/assets/AssetManager.cpp` | 15 / 19 / 26 | `fs::exists` / `tex.id == 0` / `TEXTURE_FILTER_BILINEAR` |
| `src/ui/DebugPanel.cpp` | 25 | 已顯示 `loadedTextureCount()` |
| `src/ui/DebugPanel.cpp` | 67-70 | Reload Textures 按鈕 |
| `CMakeLists.txt` | 48-53 | `gta_core`（無 raylib → 純函式才可測） |
| `CMakeLists.txt` | 77-81 | `assets/` 自動同步（新圖檔免改 CMake） |
| `CMakeLists.txt` | 85-89 | `gta_tests` + `add_test` |
| `tests/test_core_sim.cpp` | 188-198 | 現有 11 個 TEST_CASE |
