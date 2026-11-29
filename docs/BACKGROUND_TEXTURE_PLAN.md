# 背景改「圖檔載入」計畫報告
### Grand Taipei Auto（台大交通大亂鬥）M4 → M5 提案

| 項目 | 內容 |
|---|---|
| 文件 | `docs/BACKGROUND_TEXTURE_PLAN.md` |
| 關聯文件 | `docs/BACKGROUND_RENDERING.md`（現況分析 + 截圖逐像素驗證） |
| 目標 | 將目前**純程式繪製**的背景區塊，改為可由 `assets/` 載入圖檔，同時保留程式繪製作為 fallback |
| 原則 | **不破壞現有遊戲性**、**缺檔必能降級**、**可單開關回滾**、**維持純 C++17 無頭可測** |

---

## 1. 動機（Why）

### 1.1 現況的實際問題（已由截圖佐證）

| # | 問題 | 證據 |
|---|---|---|
| 1 | **四關卡視覺辨識度太低**。四關卡只有天空漸層的 2 個色值不同，地面、路緣、柏油、椰子樹完全一樣。玩家在 `menu0002.png` 需要靠**文字**才分得出 Stage 1 跟 Stage 3。 | `game_config.json` 四關卡僅 `sky_top`/`sky_bot`/`side_theme` 不同；`roadside_props` 四個主題**全部指向同一張** `prop_palm.png` |
| 2 | **地面完全沒有速度感**。地平線以下 505 px（佔畫面 70%）是一整塊**靜止純色** `(28,38,46)`，只有道路 56 條帶有閃爍。玩家側向移動時，路旁毫無位移參考。 | `main.cpp:156-158` 單一 `DrawRectangle`；截圖青色橢圓區實測全程 `(28,38,46)` |
| 3 | **天空沒有深度線索**。天空是線性漸層，無雲、無遠山、無夕陽，`stage_4` 沙塵暴只靠最後疊一層半透明橘色矩形（`main.cpp:1343-1349`）模擬，效果生硬。 | `main.cpp:152-154` + `1343-1349` |
| 4 | **美術無法獨立迭代**。改背景 = 改 C++ 常數 + 重編譯。`AssetManager::reloadAllTextures()`（`AssetManager.cpp:33`）與 Debug 面板的 **Reload Textures** 按鈕（`DebugPanel.cpp:67`）目前**只能重載 sprite，背景完全吃不到**這個熱重載流程。 | `reloadAllTextures()` 的呼叫點只有 `DebugPanel.cpp:68` |
| 5 | **選單背景與遊戲內世界完全脫節**。選單是抽象網格，關卡卡片用 `sky_top/sky_bot` 當色塊（`main.cpp:1162-1165`），玩家選關時看不到關卡實際長什麼樣。 | 截圖 `menu0002.png` 四張卡片色塊 |

### 1.2 預期效益

- 四關卡一眼可辨（椰林大道 / 霓虹公館 / 陽明山霧林 / 沙塵暴公路）
- 地面有紋理滾動 → 速度感與換道回饋更明確
- 美術改圖 → 按 `F1` 點 Reload → 立即看到，不需重編譯
- 期末報告可展示「資源管線 + 熱重載」的工程完整性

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
| **D. 地面 / 路旁** | `main.cpp:156-158` 純色矩形 | ★★★☆☆ 中 | **Phase 2** |
| **E. 道路柏油面** | `main.cpp:163-200` 56 條梯形帶 | ★★★★★ 高 | **Phase 3（可選）** |
| **F. 路緣紅白帶** | 同上，`rw*0.54` | ★★★★★ 高 | 併入 Phase 3 |
| **G. 終點線棋盤格** | `main.cpp:202-216` | ★★☆☆☆ 低 | 建議**維持程式繪製**（要隨距離縮放，圖檔反而更糊） |

### 2.2 關鍵技術限制（必須在設計階段就處理）

#### 限制 1：道路會**動態彎曲**，單張靜圖無法彎
`main.cpp:1049` 每幀呼叫 `roadGeo.buildCurveLUT(track, car.distanceM, manualCurveBias)` 產生 64 切片 LUT，
道路每條帶的中心 x 為 `640 + lut.offsetAtP(p)`（`main.cpp:169-170`）。

由 `buildCurveLUT`（`Projection.hpp:64-80`）可推得**地平線處最大水平位移**：

```
offset(p=0) = c · curveScaleX · 2 · dp² · n(n+1)/2
            = c · 320 · 2 · (1/63)² · (63·64/2)
            ≈ 325 px × |curvature|
```

`game_config.json` 實際曲率範圍 **−1.15 ~ +1.10**，加上 Debug 面板 `Manual Curve Bias`（`-1.0 ~ 1.0`），
**地平線最大位移可達 ±374 px**。

> **結論**：道路**不能**用一張圖貼上去。若要紋理化，只能「沿深度軸切條 + 逐條紋理映射」。
> 相對地，**天空圖必須預留水平餘量**，或把視差係數壓到 ≤0.25（±94 px）。

#### 限制 2：raylib `DrawTexturePro` **無法畫任意四邊形**
現有 `drawTrap()`（`main.cpp:178-181`）用兩個 `DrawTriangle` 湊出梯形。
`DrawTexturePro` 只能畫「軸對齊 + 可旋轉」的矩形，無法把紋理拉成梯形。

**唯一可行解**：直接用 rlgl 手繪帶紋理的三角形
（`rlSetTexture()` → `rlBegin(RL_TRIANGLES)` → `rlVertex()`/`rlTexCoord()`/`rlColor()` → `rlEnd()`）。
約 30 行，是 OutRun 型賽道的標準做法。**這是 Phase 3 的全部工作量所在。**

#### 限制 3：`gta_core` 不連結 raylib → 圖檔相關程式碼**無法寫無頭測試**
`CMakeLists.txt:48-53`：`gta_core` 只有 `ConfigLoader.cpp` + `LeaderboardIO.cpp`，
只 link `nlohmann_json` + `EnTT`。`AssetManager.cpp` 在 `add_executable`（`CMakeLists.txt:56-61`）裡。
現有 12 個 doctest（`tests/test_core_sim.cpp:188-198`）全部測 **header-only 純函式**。

> **對策**：把所有「矩形/UV/視差」的算式抽成**新的 header-only 純函式模組**
> `src/render/BackgroundLayout.hpp`（不含 raylib 型別，用自訂 `struct RectF {float x,y,w,h;}`），
> 放進 `gta_core` 可測範圍，再讓 raylib 繪圖層只做「取 RectF → 呼叫 DrawTexturePro」。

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
| 已快取的紋理數量 | `AssetManager.hpp:32` `loadedTextureCount()` | 驗證記憶體/載入次數 |
| Debug 面板 Reload 按鈕 | `DebugPanel.cpp:67-70` | 不用新寫 UI |
| JSON 熱重載（poll mtime） | `ConfigLoader.hpp:16` `pollHotReload()`，`main.cpp:630` 已接 | 改設定即時生效 |
| 存 JSON 不丟欄位 | `ConfigLoader.cpp:206-249` 讀整個 root、只改 `physics`、`dump(2)` 回寫 | **新增欄位不會被存檔洗掉** ✅ |
| HEX → Color | `AssetManager.cpp:112` `parseHexColor()` | 保留做 tint 疊色 |
| assets 自動同步到 build 輸出 | `CMakeLists.txt:77-81` `copy_directory` | 新圖檔放 `assets/` 即自動帶過去 ✅ |
| doctest + ctest | `CMakeLists.txt:85-89` | 新增測試零成本 |

### 2.4 風險矩陣

| 風險 | 機率 | 衝擊 | 緩解 |
|---|---|---|---|
| 圖檔遺失 → 遊戲崩潰 | 中 | 高 | `getTexture()` 回 `nullptr` 時走原漸層路徑；每個新區塊都要有 `else` 分支 |
| 道路紋理在彎道出現縫隙 | 高 | 中 | 沿用現有 `y1 + 1.0f` 重疊技巧（`main.cpp:166`）；條帶數 56 不變 |
| 天空圖被椰子樹蓋住看起來怪 | 中 | 低 | 樹是 sprite，本來就疊在天空上；只要天空圖**下緣不要有樹/雲的低空細節** |
| 圖檔太大 → 載入卡頓 | 中 | 中 | 設定大小上限（見 §3.5）；啟動時預載，不在遊戲迴圈中載入 |
| 關卡間切換時紋理反覆載入 | 低 | 中 | `AssetManager` 已依 path 快取，同一張圖只載入一次 |
| 與 `rlImGui` 疊層順序錯亂 | 低 | 中 | 背景一律在 `BeginDrawing()` 後、`BeginMode2D()` 前/內最早繪製 |
| 中文檔名路徑跨平台問題 | 中 | 中 | **圖檔路徑一律 ASCII**，避免影響 `main.cpp:419` 的 CJK 字元掃描 |
| 視窗縮放後圖檔變形 | 中 | 低 | 與現有純色行為一致（既有限制），列為已知不修 |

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
| 關卡卡片色塊 | **251 × 140**，位置 `(r.x+14, r.y+84)` | `main.cpp:1162-1165`；截圖實測 x=69→319 寬 251 ✅ |

### 3.2 各區塊 → 畫面矩形 → 圖檔規格總表

> 繪製目標矩形一律為 `(dstX, dstY, dstW, dstH)`；`src` 為整張圖 `0,0,texW,texH`。

| ID | 區塊 | 畫面矩形 (dst) | 邏輯尺寸 | 建議圖檔尺寸 | 比例 | 格式 | 無縫需求 |
|---|---|---|---|---|---|---|---|
| **A** | 選單/結算背景 | `(0, 0, 1280, 720)` | 1280×720 | **1280×720**（1x，像素對像素）<br>或 2560×1440（2x 未來保險） | 16:9 | PNG（可含 alpha） | 不需要 |
| **B** | 遊戲內天空 | `(0, 0, 1280, 215)` | 1280×215 | **1280×215**；若做視差滾動 → **2048×256** 水平無縫 tile | 5.95:1 | JPG（不透明）或 PNG | **水平無縫**（若滾動） |
| **C** | 關卡卡片預覽 | `(r.x+14, r.y+84, r.width-28, 140)` | **251×140** | **504×280**（2x）或 252×140（1x） | 1.8:1 | PNG | 不需要 |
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
2. **現有紅白閃爍節奏 = 每 3.571 m 變色一次**（`band = floor(worldZ × 0.28) & 1`，`main.cpp:174`），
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
`CMakeLists.txt:77-81` 的 `copy_directory` 會自動把整個 `assets/` 同步到 build 輸出，**不需改 CMake**。

### 3.5 製作規範（給美術的 checklist）

| 項目 | 規定 | 理由 |
|---|---|---|
| 色彩空間 | sRGB，**不嵌入 ICC profile** | raylib 不做色彩管理，嵌入 profile 會導致跨平台色差 |
| 天空圖下緣 | **最後 8 px 漸變到該關卡地面色**（stage_1/2/3 = `#1C262E`，stage_4 = `#5C4028`） | 避免天空與地面接縫出現硬邊 |
| 天空圖**不可**有低空細節 | 雲、鳥、遠山最高只到圖高 60% | 椰子樹 sprite 會疊在天空下緣（`main.cpp:1240-1265`），會打架 |
| 不可含文字/Logo | 一律由 `DrawTextEx` 疊 | 中文字由 `NotoSansTC-Bold.otf` 渲染，圖內文字會糊 |
| Alpha | 天空/地面/道路 = **全不透明**；選單背景可含 alpha | 不透明才能用 JPG 省容量 |
| 檔案大小上限 | 天空 ≤ 400 KB、地面 ≤ 600 KB、選單 ≤ 800 KB、卡片 ≤ 80 KB | 4 關 × 2 張 + 選單 ≈ 4 MB，啟動載入可接受 |
| 無縫 tile 檢查 | 用 Photoshop「其他 → 位移」檢查 50% 位移後無接縫 | 滾動時接縫會很明顯 |
| 道路 tile 對齊 | 左右邊緣各留 8 px 純色邊，紅白路緣畫在 tile 內側 | 避免紋理採樣溢出（clamp/wrap 邊界） |
| 紋理過濾 | 天空/選單用 `BILINEAR`（現況預設，`AssetManager.cpp:26`）；道路 tile 若走像素風需 `POINT` | 需在 `AssetManager` 增加過濾模式參數 |

### 3.6 視差對應公式（天空圖）

```
skySrcX = fmod( car.distanceM × skyScrollRate + lut.offsetAtP(0.0f) × skyParallaxFactor
              , skyTexW )
```

| 參數 | 建議預設 | 說明 |
|---|---|---|
| `skyScrollRate` | `0.02` | 每公尺滾動 0.02 px，遠景緩慢移動 |
| `skyParallaxFactor` | `0.25` | 把 ±374 px 的最大曲率位移壓到 **±94 px**，2048 寬 tile 綽綽有餘 |

---

## 4. 預計執行方式（Implementation Plan）

### 4.0 總原則

1. **每個區塊都有 `if (tex) 畫圖 else 畫原本程式`**，缺檔 = 自動降級，絕不崩潰。
2. **每個區塊都有 Debug 開關**（`F1` 面板），可即時切換圖檔/程式繪製做 A/B 比對。
3. **幾何算式一律抽成 header-only 純函式**，放 `gta_core` 可測範圍。
4. 每個 Phase 結束都要 `ctest` 全綠 + 手動跑四關卡。

---

### Phase 0：基礎建設（0.5 天，無視覺變更）

#### 0.1 新增 `src/render/BackgroundLayout.hpp`（header-only，純 C++17，無 raylib）

```cpp
#pragma once
#include <algorithm>
#include <cmath>
#include <string>

namespace gta::render {

struct RectF { float x = 0, y = 0, w = 0, h = 0; };

/// 依邏輯視窗與地平線，算出各背景區塊的目標繪製矩形。
/// 不含任何 raylib 型別，可被 gta_core 無頭單元測試直接驗證。
struct BackgroundLayout {
    float viewportW = 1280.0f, viewportH = 720.0f, horizonY = 215.0f;

    RectF skyRect()   const { return {0.0f, 0.0f, viewportW, horizonY}; }
    RectF groundRect()const { return {0.0f, horizonY, viewportW, viewportH - horizonY}; }
    RectF menuRect()  const { return {0.0f, 0.0f, viewportW, viewportH}; }

    /// 關卡卡片預覽矩形（對齊 main.cpp:1162-1165 的 r.x+14 / r.y+84 / w-28 / 140）
    RectF cardThumbRect(RectF card) const {
        return {card.x + 14.0f, card.y + 84.0f,
                std::max(0.0f, card.w - 28.0f), 140.0f};
    }

    /// 天空視差的來源 X（已 wrap 到 [0, texW)），供 DrawTexturePro 的 src.x 使用
    float skySourceX(float distanceM, float horizonCurveOffset,
                     float scrollRate, float parallaxFactor, float texW) const {
        const float raw = distanceM * scrollRate + horizonCurveOffset * parallaxFactor;
        float m = std::fmod(raw, texW);
        if (m < 0.0f) m += texW;
        return m;
    }
};

/// 依 p 值算道路幾何（對齊 Projection.hpp:85-87 與 main.cpp:165-171）
struct RoadStripGeom {
    float yTop, yBot, cxTop, cxBot, rwTop, rwBot;
    float asphaltHalfTop, asphaltHalfBot;
    float curbHalfTop, curbHalfBot;
};

inline RoadStripGeom roadStrip(float p0, float p1,
                               float viewportW, float viewportH, float horizonY,
                               float roadNearW, float roadFarW,
                               float (*offsetAtP)(float), float lutBias) {
    auto yOf = [&](float p){ return horizonY + p * (viewportH - horizonY); };
    auto rwOf = [&](float p){ return roadFarW + p * (roadNearW - roadFarW); };
    RoadStripGeom g{};
    g.yTop = yOf(p0);
    g.yBot = yOf(p1) + 1.0f;                       // 對齊 main.cpp:166 的 +1.0f 防縫隙
    g.rwTop = rwOf(p0); g.rwBot = rwOf(p1);
    g.cxTop = viewportW * 0.5f + offsetAtP(p0) + lutBias;
    g.cxBot = viewportW * 0.5f + offsetAtP(p1) + lutBias;
    g.asphaltHalfTop = g.rwTop * 0.50f; g.asphaltHalfBot = g.rwBot * 0.50f;
    g.curbHalfTop    = g.rwTop * 0.54f; g.curbHalfBot    = g.rwBot * 0.54f;
    return g;
}

} // namespace gta::render
```

> ⚠️ `BackgroundLayout.hpp` 若放 `src/render/`，需確認 `gta_tests` 的 include path 抓得到
> （`CMakeLists.txt:52` 已 `target_include_directories(gta_core PUBLIC .../src)`，✅ 可直接 include）。

#### 0.2 擴充 `StageDef`（`src/config/GameConfig.hpp:90-108`）

```cpp
    std::string skyTopHex   = "#162447";   // 保留：fallback + tint
    std::string skyBotHex   = "#2d4f8e";
    std::string roadHex     = "#2f343f";
    std::string sideTheme   = "palms";
    // ↓ 新增（全部預設空字串 = 走原程式繪製路徑）
    std::string skyImage;                  // "assets/backgrounds/sky_stage_1.png"
    std::string groundImage;               // "assets/backgrounds/ground_stage_1.png"
    std::string cardThumbImage;            // "assets/backgrounds/thumb_stage_1.png"
    float       skyScrollRate   = 0.02f;
    float       skyParallaxFactor = 0.25f;
```

#### 0.3 擴充 `ConfigLoader`（`src/config/ConfigLoader.cpp:159-162` 之後）

```cpp
    s.skyImage          = st.value("sky_image", "");
    s.groundImage       = st.value("ground_image", "");
    s.cardThumbImage    = st.value("card_thumb_image", "");
    s.skyScrollRate     = st.value("sky_scroll_rate", 0.02f);
    s.skyParallaxFactor = st.value("sky_parallax_factor", 0.25f);
```

> ✅ 已確認 `savePhysicsToDisk`（`ConfigLoader.cpp:206-249`）是「讀整個 root → 只改 `physics` → `dump(2)` 回寫」，
> **新增欄位不會被 Debug 面板存檔洗掉**。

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

#### 0.5 擴充 `M1DebugState`（`src/ui/DebugPanel.hpp:12-22`）

```cpp
    bool useSkyImage    = true;
    bool useGroundImage = true;
    bool useMenuImage   = true;
    bool skyOutsideShakeCam = false;   // §2.2 限制 5 的實驗開關
```
並在 `DebugPanel.cpp` 加三個 `ImGui::Checkbox` + 顯示 `assets.loadedTextureCount()`。

#### 0.6（選用）`AssetManager` 支援過濾模式
`AssetManager.hpp:19` 加一個 `enum class TexFilter { Bilinear, Point }`，
讓道路 tile 可選 `POINT` 保持銳利。預設不變，**不影響現有 11 張 sprite**。

---

### Phase 1：天空 + 選單 + 卡片（1 天，低風險）

#### 1.1 改動清單

| 檔案 | 位置 | 動作 |
|---|---|---|
| `src/main.cpp` | `140` `drawOutRunRoadLUT` 簽名 | 新增首參 `assets::AssetManager& assets` |
| `src/main.cpp` | `152-154` 天空 | 插入圖檔分支 |
| `src/main.cpp` | `1223` 呼叫點 | 補 `assets` 參數 |
| `src/main.cpp` | `123` `drawMenuParallaxBg` 簽名 | 新增 `assets::AssetManager& assets, const config::GameConfig& cfg` |
| `src/main.cpp` | `1060, 1090, 1095, 1128, 1185, 1463` 六個呼叫點 | 補參數 |
| `src/main.cpp` | `124` 漸層 | 插入圖檔分支 |
| `src/main.cpp` | `1162-1165` 卡片色塊 | 插入圖檔分支 |

#### 1.2 天空程式碼草圖（取代 `main.cpp:152-154`）

```cpp
// 原本：
//   DrawRectangleGradientV(0, 0, W, horizonY,
//                          parseHexColor(stage.skyTopHex),
//                          parseHexColor(stage.skyBotHex));

const bool useSky = debugUseSkyImage && !stage.skyImage.empty();
if (const Texture2D* sky = useSky ? assets.getTexture(stage.skyImage, false) : nullptr) {
    const float srcX = layout.skySourceX(distanceM, lut.offsetAtP(0.0f),
                                         stage.skyScrollRate, stage.skyParallaxFactor,
                                         static_cast<float>(sky->width));
    const float srcW = std::min(static_cast<float>(sky->width),
                                static_cast<float>(W) * static_cast<float>(sky->width) / 1280.0f);
    // 水平無縫 tile：先畫主段，超出右邊界再補畫頭段
    DrawTexturePro(*sky, Rectangle{srcX, 0, srcW, (float)sky->height},
                   Rectangle{0, 0, srcW * 1280.0f / sky->width, (float)horizonY},
                   Vector2{0,0}, 0.0f, WHITE);
    if (srcX + srcW > sky->width) {
        const float over = srcX + srcW - sky->width;
        DrawTexturePro(*sky, Rectangle{0, 0, over, (float)sky->height},
                       Rectangle{srcW * 1280.0f / sky->width, 0,
                                 over * 1280.0f / sky->width, (float)horizonY},
                       Vector2{0,0}, 0.0f, WHITE);
    }
} else {
    DrawRectangleGradientV(0, 0, W, horizonY,
                           gta::assets::parseHexColor(stage.skyTopHex),
                           gta::assets::parseHexColor(stage.skyBotHex));   // 原路徑，一字不改
}
```

#### 1.3 選單背景草圖（`main.cpp:124`）

```cpp
if (const Texture2D* bg = useMenuImage ? assets.getTexture(cfg.menuBgImage, false) : nullptr) {
    DrawTexturePro(*bg, Rectangle{0,0,(float)bg->width,(float)bg->height},
                   Rectangle{0,0,W,H}, Vector2{0,0}, 0.0f, WHITE);
    // 網格保留當疊層，但調低 alpha，讓畫面仍有「速度感」
    // （直接沿用 127-136 的迴圈，gridCol 的 alpha 由 48 降到 28）
} else {
    DrawRectangleGradientV(0, 0, (int)W, (int)H, Color{9,13,22,255}, Color{30,41,59,255});
}
```

#### 1.4 卡片預覽草圖（`main.cpp:1162-1165`）

```cpp
const gta::render::RectF thumb = layout.cardThumbRect({r.x, r.y, r.width, r.height});
if (const Texture2D* th = !st.cardThumbImage.empty()
        ? assets.getTexture(st.cardThumbImage, false) : nullptr) {
    DrawTexturePro(*th, Rectangle{0,0,(float)th->width,(float)th->height},
                   Rectangle{thumb.x, thumb.y, thumb.w, thumb.h},
                   Vector2{0,0}, 0.0f, unlocked ? WHITE : Fade(GRAY, 0.5f));
} else {
    DrawRectangleGradientV((int)thumb.x, (int)thumb.y, (int)thumb.w, (int)thumb.h,
                           parseHexColor(st.skyTopHex), parseHexColor(st.skyBotHex));
}
```

> **額外好處**：卡片預覽改用真實關卡縮圖後，`menu0002.png` 的「四張卡片長得一樣」問題直接解決。

#### 1.5 交付物
- 4 張天空圖 + 1 張選單圖 + 4 張卡片圖（可先用 `tools/` 寫腳本把現有漸層**匯出成 PNG** 當佔位圖，確保管線先通）

---

### Phase 2：地面/路旁（1.5 天，中風險）

#### 2.1 兩個方案，先做 D 再評估 D′

**方案 D（平面貼圖，0.5 天）** — 只把 `main.cpp:156-158` 換掉：
```cpp
if (const Texture2D* g = useGround ? assets.getTexture(stage.groundImage, false) : nullptr) {
    DrawTexturePro(*g, Rectangle{0,0,(float)g->width,(float)g->height},
                   Rectangle{0,(float)horizonY,(float)W,(float)(H-horizonY)},
                   Vector2{0,0}, 0.0f, WHITE);
} else {
    DrawRectangle(0, horizonY, W, H - horizonY, groundCol);   // 原路徑
}
```
- ✅ 極簡單、零風險
- ❌ **沒有透視、沒有滾動**，速度感依然不足 → 只當過渡

**方案 D′（透視滾動條帶，1 天）** — 複用現有 56 條帶迴圈：
- 地面圖做成 **1024×1024 四向無縫 tile**
- V 軸 = 世界深度：`v0 = fmod(distanceM + zRelFromP(p0), tileWorldM) / tileWorldM`
  （`zRelFromP` 見 `Projection.hpp:55`，**必須用它，不能用 p 線性對應**，理由見 §3.3）
- H 軸 = 車道座標：`u = (cx ± rw/2) / roadWorldWidth`
- 繪製方式同 Phase 3 的 rlgl 帶紋理三角形（見 §4.6），只是範圍是整條畫面寬度
- 建議**只畫道路兩側**（左 `0 → cx - curbHalf`、右 `cx + curbHalf → W`），
  中間留給道路，避免遮到後面的柏油帶

#### 2.2 建議
先上 **D** 取得立即視覺改善，再視時程決定是否投入 **D′**。

---

### Phase 3：道路柏油/路緣紋理化（2–3 天，高風險，**可選**）

#### 3.1 為什麼最難
見 §2.2 限制 1（動態彎曲）與限制 2（`DrawTexturePro` 不能畫任意四邊形）。

#### 3.2 實作方式：rlgl 帶紋理三角形

新增 `src/render/TexturedQuad.hpp`：
```cpp
#pragma once
#include "rlgl.h"
#include <raylib.h>

namespace gta::render {
/// 以兩個三角形畫出「任意四邊形 + 紋理座標」。
/// 用於 OutRun 型梯形道路帶，DrawTexturePro 無法勝任。
inline void drawTexturedTrap(
    const Texture2D& tex,
    float x0L, float x0R, float yTop,
    float x1L, float x1R, float yBot,
    float u0, float v0, float u1, float v1,
    Color tint = WHITE)
{
    rlSetTexture(tex.id);
    rlBegin(RL_TRIANGLES);
    rlColori(tint.r, tint.g, tint.b, tint.a);
    // 上三角形
    rlTexCoord2f(u0, v0); rlVertex2f(x0L, yTop);
    rlTexCoord2f(u1, v0); rlVertex2f(x0R, yTop);
    rlTexCoord2f(u1, v1); rlVertex2f(x1R, yBot);
    // 下三角形
    rlTexCoord2f(u0, v0); rlVertex2f(x0L, yTop);
    rlTexCoord2f(u1, v1); rlVertex2f(x1R, yBot);
    rlTexCoord2f(u0, v1); rlVertex2f(x1L, yBot);
    rlEnd();
    rlSetTexture(0);
}
}
```

`main.cpp:178-181` 的 `drawTrap` lambda 改為雙軌：
```cpp
auto drawTrapTextured = [&](float x0L,float x0R,float yT,float x1L,float x1R,float yB,
                            float v0,float v1, Color tint) {
    drawTexturedTrap(*roadTex, x0L,x0R,yT, x1L,x1R,yB, 0.0f,v0, 1.0f,v1, tint);
};
```

#### 3.3 V 座標計算（對齊 §3.3 的深度非線性）
```cpp
constexpr float kTileWorldM = 7.143f;   // 一個完整紅白循環 = 1/0.28*2，對齊 main.cpp:174
const float worldZ0 = distanceM + geo.zRelFromP(p0);
const float worldZ1 = distanceM + geo.zRelFromP(p1);
const float v0 = std::fmod(worldZ0, kTileWorldM) / kTileWorldM;
const float v1 = std::fmod(worldZ1, kTileWorldM) / kTileWorldM;
// 跨邊界時 v1 < v0，需拆兩段畫，或改用 RL_WRAP 紋理取樣模式
```

#### 3.4 必要配套
- `CMakeLists.txt`：`GrandTaipeiAuto` 已 link `raylib`（`CMakeLists.txt:63-67`），`rlgl.h` 隨 raylib 提供，**不需新增依賴** ✅
- 紋理取樣模式需設 `TEXTURE_WRAP_S/T = GL_REPEAT`，否則跨邊界會拉長
- 保留 `band` 邏輯當 tint 來源（`band==0` 用白 tint、`band==1` 用 `Fade(GRAY,0.9)`），
  即使圖檔本身沒有紅白條紋也能維持現有節奏

#### 3.5 建議
**Phase 3 列為可選**。若時程緊，Phase 1 + 2 已能解決 §1.1 的 5 個問題中的 1、2、3、4、5。

---

## 5. 如何驗證（Verification）

### 5.1 無頭單元測試（`tests/test_core_sim.cpp`，接在 `188-198` 之後）

```cpp
TEST_CASE("BackgroundLayout rects match hardcoded main.cpp geometry") {
    gta::render::BackgroundLayout L;   // 預設 1280x720, horizonY=215
    CHECK(L.skyRect().w == 1280.0f && L.skyRect().h == 215.0f);
    CHECK(L.groundRect().y == 215.0f && L.groundRect().h == 505.0f);
    CHECK(L.menuRect().w == 1280.0f && L.menuRect().h == 720.0f);
}

TEST_CASE("Card thumb rect matches main.cpp:1162-1165 (251x140)") {
    gta::render::BackgroundLayout L;
    const auto t = L.cardThumbRect({54.0f, 271.0f, 279.0f, 420.0f});
    CHECK(t.x == 68.0f && t.y == 355.0f);
    CHECK(t.w == 251.0f && t.h == 140.0f);   // 與 menu0002.png 實測 x=69→319 對齊
}

TEST_CASE("Sky source X wraps into [0, texW) for negative & large offsets") {
    gta::render::BackgroundLayout L;
    CHECK(L.skySourceX(0.0f, 0.0f, 0.02f, 0.25f, 2048.0f) == 0.0f);
    const float a = L.skySourceX(0.0f, -374.0f, 0.0f, 0.25f, 2048.0f);
    CHECK(a >= 0.0f && a < 2048.0f);
    CHECK(L.skySourceX(100000.0f, 0.0f, 0.02f, 0.25f, 2048.0f) >= 0.0f);
}

TEST_CASE("Road strip geometry matches Projection.hpp mapping") {
    // p=0 -> y=215, rw=210 ; p=1 -> y=720, rw=1080 （對齊 §3.3 表格）
    // 並驗證 yBot 含 +1.0f 重疊（防縫隙）
}

TEST_CASE("StageDef new image fields parse from JSON and default to empty") {
    // 用臨時 json 驗證 ConfigLoader 讀取 sky_image / ground_image / card_thumb_image
    // 並驗證欄位缺失時預設為 ""（= 走程式繪製路徑）
}
```

執行：
```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure
```
**驗收標準**：原 12 個 TEST_CASE + 新增 5 個全綠。

### 5.2 缺檔降級測試（最重要的一項）

| 步驟 | 預期結果 |
|---|---|
| 1. 正常執行 | 背景顯示圖檔 |
| 2. 把 `assets/backgrounds/sky_stage_1.png` 改名為 `.bak`，重啟 | **遊戲正常啟動**，天空回到原漸層，無 crash、無 spdlog error 以外異常 |
| 3. 把整個 `assets/backgrounds/` 刪除 | 遊戲完全等同改造前（四關卡、選單、卡片全部走原路徑） |
| 4. 圖檔格式錯誤（把 `.png` 改名為 `.jpg` 但內容不變） | `getTexture()` 回 `nullptr`（`AssetManager.cpp:17` `fs::exists` 或 `tex.id == 0`），自動降級 |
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
| 紋理記憶體 | Debug 面板顯示 `assets.loadedTextureCount()`（`AssetManager.hpp:32`） | 由 11 → ≤ 21 張 |
| 啟動時間 | 比對 `InitWindow` 到主選單第一幀 | 增量 ≤ 300 ms |
| 關卡切換 | 從 stage 1 跳到 stage 4 再跳回，觀察 `loadedTextureCount()` | **不應增加**（快取命中） |

### 5.5 熱重載驗證（美術工作流）

1. 遊戲運行中，`F1` 開 Debug 面板
2. 用繪圖軟體覆蓋 `assets/backgrounds/sky_stage_2.png`（**同名**）
3. 點 **Reload Textures**（`DebugPanel.cpp:67`）
4. 進入 stage 2 → 天空應立即更新，**不需重啟**
5. 改 `game_config.json` 的 `sky_image` 路徑 → `pollHotReload`（`main.cpp:630`）應自動生效

### 5.6 跨平台驗證

| 項目 | Windows (MSVC) | macOS (AppleClang) |
|---|---|---|
| 編譯 `/W4` vs `-Wall -Wextra -Wpedantic`（`CMakeLists.txt:70-74`） | 零警告 | 零警告 |
| 圖檔路徑大小寫 | 不敏感 | **敏感** → 必須確認 `sky_stage_1.png` 全小寫 |
| CJK 字型仍正常（`main.cpp:424-426`） | ✅ | ✅ |
| `assets/backgrounds/` 被 `copy_directory` 帶到執行檔旁（`CMakeLists.txt:77-81`） | ✅ | ✅ |

### 5.7 最終人工驗收清單

- [ ] 四關卡一眼可辨，且與卡片預覽圖一致
- [ ] 椰子樹與天空接縫自然，無硬邊、無雙重樹影
- [ ] 撞車震動時，天空行為符合預期（依 `skyOutsideShakeCam` 開關）
- [ ] 沙塵暴關卡：圖檔 + `main.cpp:1343-1349` 橘色霧氣疊層不互相抵消
- [ ] 終點線棋盤格仍清晰（`main.cpp:202-216` 未動）
- [ ] 教學模式 4 步驟提示框不被背景圖搶走對比
- [ ] 排行榜/說明/結算畫面背景正常
- [ ] 全部刪除 `assets/backgrounds/` 後，遊戲行為與改造前**逐像素相同**

---

## 6. 工作量與排程

| Phase | 項目 | 工時 | 風險 | 是否必要 |
|---|---|---|---|---|
| 0 | `BackgroundLayout.hpp` + config schema + Debug 開關 + 5 個測試 | 0.5 天 | 低 | **必要** |
| 1 | 天空 + 選單 + 卡片圖檔化 | 1 天 | 低 | **必要** |
| 1b | 產製 9 張圖（可先腳本匯出漸層佔位） | 0.5–2 天（視美術） | 低 | 必要 |
| 2 | 地面（方案 D） | 0.5 天 | 低 | 建議 |
| 2′ | 地面（方案 D′ 透視滾動） | 1 天 | 中 | 選用 |
| 3 | 道路 rlgl 紋理映射 | 2–3 天 | **高** | **可選** |
| — | 驗證、截圖、文件更新 | 0.5 天 | 低 | 必要 |
| | **合計（Phase 0+1+1b+2）** | **2.5–4.5 天** | 低 | |
| | **合計（全做）** | **6–9 天** | 中 | |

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
| `src/main.cpp` | 156-158 | 地面純色 ← **Phase 2 目標** |
| `src/main.cpp` | 162-200 | 56 條道路帶 ← **Phase 3 目標** |
| `src/main.cpp` | 174 | `band = floor(worldZ*0.28)&1`（紅白節奏 7.143 m） |
| `src/main.cpp` | 202-216 | 終點線棋盤格（**不動**） |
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
| `src/ui/DebugPanel.cpp` | 67-70 | Reload Textures 按鈕 |
| `CMakeLists.txt` | 48-53 | `gta_core`（無 raylib → 純函式才可測） |
| `CMakeLists.txt` | 77-81 | `assets/` 自動同步（新圖檔免改 CMake） |
| `CMakeLists.txt` | 85-89 | `gta_tests` + `add_test` |
| `tests/test_core_sim.cpp` | 188-198 | 現有 12 個 TEST_CASE |
