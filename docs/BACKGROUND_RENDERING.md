# 背景畫面載入分析（Grand Taipei Auto — M4）

> 調查日期：2026-11-29（以原始碼行號與 `screenshots/` 截圖為準） · 專案：`grand_taipei_auto_m4`（純 C++17 + raylib 5.5 + EnTT + Dear ImGui）

## 0. 一句話結論

**本專案沒有任何「背景圖片檔」。** 所有背景（選單漸層、透視網格、天空、地面、道路）都是
**raylib 圖元即時繪製（procedural rendering）**；從磁碟載入的圖片只有 `assets/sprites/*.png`
（車輛、行人、道具、路邊椰子樹）與字型 `assets/fonts/*.otf`。

`assets/` 目錄實際內容：

```
assets/audio/     9 個 .wav
assets/config/    game_config.json
assets/fonts/     NotoSansTC-Bold.otf, ui_charset.txt
assets/sprites/   12 個 .png（無任何 background / sky / tile 圖）
```

> 資料夾內為 12 個 PNG；執行期實際被 `AssetManager` 載入（快取）的張數以
> `loadedTextureCount()`（Debug 面板顯示）實測為準，並非一定等於 12。

全專案（`src/`、`assets/config/`）以不分大小寫搜尋 `background` / `bg_` / `skybox`，紋理載入相關僅命中 `src/main.cpp:1057` 的 `ClearBackground()`，
無任何背景紋理載入呼叫。

---

## 1. 每幀清屏底色

`src/main.cpp:1057`

```cpp
BeginDrawing();
ClearBackground(Color{9, 13, 22, 255});   // 深藍黑 #090D16
```

---

## 2. 選單 / 排行 / 說明 / 結算場景背景

**函式**：`drawMenuParallaxBg(float W, float H, float timeSec)` — `src/main.cpp:123-138`

**呼叫點**（6 處，涵蓋所有非遊玩場景）：
`src/main.cpp:1060`（TitleMenu）、`1090`、`1095`、`1128`、`1185`、`1463`

**繪製內容**：

| 步驟 | raylib 呼叫 | 說明 |
|---|---|---|
| 1 | `DrawRectangleGradientV(0,0,W,H, {9,13,22}, {30,41,59})` | 全屏豎向漸層 |
| 2 | 13 條 `DrawLineEx()`（i = -6..6） | 匯聚到消失點的透視直線，色 `{56,189,248,48}` |
| 3 | 10 條 `DrawLineEx()` | 橫向網格線，`phase = fmod(j/10 + t*0.18, 1)`、`y = 340 + pow(phase,1.8)*(H-340)` → 持續向畫面下方流動 |

**互動性**：讀取 `GetMousePosition()`，以 `ox = -(mx/W - 0.5)*36`、`oy = -(my/H - 0.5)*18`
做視差位移，滑鼠移動時網格會跟著偏移。

---

## 3. 遊戲中場景背景（OutRun 偽 3D 道路）

**函式**：`drawOutRunRoadLUT(geo, stage, distanceM, lut, showFinishLine, finishZRel)`
— `src/main.cpp:140-213`

**呼叫點**：`src/main.cpp:1223`（在 `BeginMode2D(shakeCam)` 內，故背景會一起受螢幕震動影響）

### 3.1 繪製順序與來源

| 層 | 程式碼 | raylib 呼叫 | 顏色來源 |
|---|---|---|---|
| 天空 | `main.cpp:152` | `DrawRectangleGradientV(0, 0, W, horizonY, skyTopHex, skyBotHex)` | `stage.skyTopHex` / `stage.skyBotHex` |
| 地面 | `main.cpp:156-159` | `DrawRectangle(0, horizonY, W, H-horizonY, groundCol)` | 硬編碼：`sideTheme=="desert_storm"` → `{92,64,40}`，否則 `{28,38,46}` |
| 道路 | `main.cpp:163-195` | 56 條梯形帶（`kStrips=56`），每帶 `drawTrap()` = 2×`DrawTriangle` | `stage.roadHex` 交錯 `{38,43,52}` |
| ├ 路緣 | 寬度 `rw*0.54` | 同上 | 紅 `{220,38,38}` / 白 `{241,245,249}` 交錯 |
| ├ 柏油 | 寬度 `rw*0.50` | 同上 | `roadHex` / `{38,43,52}` 交錯 |
| ├ 中心黃線 | 固定 ±3px | 同上 | `{250,204,21}` |
| └ 車道白線 | `rw*0.25 ± 2px`（僅 `band==0`） | 同上 | `{226,232,240}` |
| 終點線 | `main.cpp:197-212` | 2×12 棋盤格 `DrawRectangle` | `WHITE` / `{15,23,42}` |

**彎道效果**：每帶中心 `cx = W*0.5 + lut.offsetAtP(p)`，`lut` 由
`roadGeo.buildCurveLUT(track, car.distanceM, ...)`（`main.cpp:1049`）逐幀建立。
**閃爍/移動感**：`band = floor(worldZ * 0.28) & 1`，`worldZ = distanceM + zRelFromP(p)`。

### 3.2 天空/道路色由設定檔驅動

`assets/config/game_config.json` → `src/config/ConfigLoader.cpp:159-162` → `StageDef`
（預設值見 `src/config/GameConfig.hpp:100-103`）

```cpp
s.skyTopHex = st.value("sky_top",    "#162447");
s.skyBotHex = st.value("sky_bot",    "#2d4f8e");
s.roadHex   = st.value("road_color", "#2f343f");
s.sideTheme = st.value("side_theme", "palms");
```

HEX → `Color` 轉換：`gta::assets::parseHexColor()`（`src/assets/AssetManager.cpp:110`，
用 `std::sscanf("%02x%02x%02x")`）。

### 3.3 四關卡背景參數一覽

| Stage | 名稱 | `sky_top` | `sky_bot` | `road_color` | `side_theme` |
|---|---|---|---|---|---|
| stage_1 | 臺大校園（椰林大道） | `#162447` | `#2d4f8e` | `#2f343f` | `palms` |
| stage_2 | 繁華都市（公館 / 羅斯福路） | `#0f0c29` | `#302b63` | `#282b36` | `neon_city` |
| stage_3 | 蜿蜒山林（北宜 / 陽明山） | `#132a13` | `#31572c` | `#343a40` | `mountain_forest` |
| stage_4 | 狂野沙漠（末日沙塵暴） | `#5c2c06` | `#b85d19` | `#4a3b2c` | `desert_storm` |

---

## 4. 唯一從檔案載入的圖檔 = sprites（路邊景物屬背景的一部分）

**載入入口**：`gta::assets::AssetManager::getTexture(path, generateMipmaps)`
— `src/assets/AssetManager.cpp:10-30`，底層為 raylib `LoadTexture()`，以 `std::unordered_map`
依路徑快取，`fs::exists()` 檢查後才載入；`reloadAllTextures()` 支援熱重載。

**路邊景物（背景遠景）**：
- 資料來源：`game_config.json` 的 `roadside_props.<theme>`（`spacing_m`、`side_lane_offset`、
  `sprite.path`、`frame_w/h`）。四個主題目前**皆指向同一張圖** `assets/sprites/prop_palm.png`。
- 生成：`seedProps()` — `src/main.cpp:508-518`，沿 `z = 6..62m` 依 `spacing` 在左右兩側
  `±side_lane_offset` 放置 `RoadsidePropComp`。
- 繪製：`src/main.cpp:1240-1265`，與障礙物一起放進 `drawList` 依 `zRel` 由遠到近排序，
  再經 `roadGeo.projectWithLUT()` 透視投影後呼叫
  `gta::render::drawRoadSprite(assets, propDef->visual, proj, opts)`
  （`src/render/SpriteRenderer.cpp`，`drawGroundShadow = true`）。

**霧氣/沙塵暴覆蓋層**：`src/main.cpp:1343-1349`，依 `stage.visibilityFog` 疊一层半透明
`DrawRectangle`（沙漠主題用 `{180,110,45}`，其餘用 `{200,220,235}`）。

---

## 5. 若要改用真實背景圖片

> 完整的設計、規格與驗證流程見 `docs/BACKGROUND_TEXTURE_PLAN.md`。本節僅為最小示意；
> 其中天空取樣（等比縮放、`REPEAT`、視差）已在該計畫的 `BackgroundLayout::skyWindow()` 中修正，
> 下方 `DrawTexturePro` 範例會把整張圖拉伸進 `W × horizonY`，只適用於**不捲動的 1280×215 單張圖**。

1. 放入圖檔，例如 `assets/backgrounds/stage_1_sky.png`。
2. 在 `GameConfig.hpp` 的 `StageDef` 增加 `std::string skyImage;`，
   於 `ConfigLoader.cpp:159` 附近讀取 `"sky_image"` 欄位。
3. 在 `drawOutRunRoadLUT()`（`src/main.cpp:152`）把天空那段改成：

```cpp
if (const Texture2D* sky = assets.getTexture(stage.skyImage, false)) {
    DrawTexturePro(*sky,
                   Rectangle{0, 0, (float)sky->width, (float)sky->height},
                   Rectangle{0, 0, (float)W, (float)horizonY},
                   Vector2{0, 0}, 0.0f, WHITE);
} else {
    DrawRectangleGradientV(0, 0, W, horizonY,
        gta::assets::parseHexColor(stage.skyTopHex),
        gta::assets::parseHexColor(stage.skyBotHex));   // 保留原漸層當 fallback
}
```

4. 需把 `AssetManager` 以參數傳入 `drawOutRunRoadLUT()`（目前該函式未持有 `assets` 指標）。
5. 若要視差滾動的天空，可讓 `Rectangle.x` 隨 `car.distanceM` 或 `lut.offsetAtP(0)` 位移。

---

## 6. 快速索引

| 想知道… | 檔案:行號 |
|---|---|
| 清屏色 | `src/main.cpp:1057` |
| 選單背景 | `src/main.cpp:123` |
| 遊戲中天空/地面/道路 | `src/main.cpp:140`（天空 152、地面 156、道路 163、終點線 197） |
| 背景呼叫點 | `src/main.cpp:1060, 1090, 1095, 1128, 1185, 1223, 1463` |
| 背景色設定值 | `assets/config/game_config.json:279-282, 320-323, 361-364, 402-405`（`sky_top`/`sky_bot`/`road_color`/`side_theme`） |
| 設定值解析 | `src/config/ConfigLoader.cpp:159-162` |
| 設定值預設 | `src/config/GameConfig.hpp:100-103` |
| 紋理載入 | `src/assets/AssetManager.cpp:10` |
| HEX 轉色 | `src/assets/AssetManager.cpp:110` |
| 路邊景物 | `src/main.cpp:508`（生成）、`1240-1265`（繪製）、`game_config.json:57` |
| 霧氣覆蓋 | `src/main.cpp:1343` |

---

## 7. 截圖逐像素驗證（`screenshots/`）

以 PowerShell + System.Drawing 對截圖取色，與程式碼常數逐一比對，**全部吻合**。
視窗客戶區偏移：`menu0001.png` 遊戲 y=0 對應截圖 y=52；`play0001.png` 對應截圖 y=44。

### 7.1 `screenshots/menu0001.png`（主選單）

| 圈選區域 | 對應程式碼 | 實測像素 | 預期值 |
|---|---|---|---|
| 紅框內（上半部，無網格） | `main.cpp:124` 漸層上半段 | y=52 → `(9,13,22)` | `{9,13,22}` ✅ |
| 紅框下緣 | 網格原點 `340.0f + oy`（`main.cpp:129`） | 截圖 y≈391–396 → 遊戲 y≈339–344 | `340` ✅ |
| 紅框下方（網格區） | `main.cpp:127-136`，色 `{56,189,248,48}` | y=396 → `(26,55,77)` | 漸層(19,26,40) 疊 alpha48 ≈ `(26,57,79)` ✅ |
| 橫線間距 | `pow(phase,1.8f)` | y=402,418,441,471,508,551,600,655,716（間距 16→61 遞增） | 由密到疏 ✅ |
| 畫面最底 | 漸層底色 | y=772 → `(30,41,59)` | `{30,41,59}` ✅ |

白車為 `assets/sprites/car_player_idle.png`（`main.cpp:1066`），屬 sprite 非背景。

### 7.2 `screenshots/menu0002.png`（關卡選擇）

卡片中央色塊 = `src/main.cpp:1162-1165`，直接把 `sky_top`/`sky_bot` 當預覽圖：

```cpp
DrawRectangleGradientV(r.x + 14, r.y + 84, r.width - 28, 140,
                       parseHexColor(st.skyTopHex),
                       parseHexColor(st.skyBotHex));
```

| Stage | 色塊底端實測 | `sky_bot` |
|---|---|---|
| 1 | `(45,79,142)` | `#2d4f8e` ✅ |
| 4 | `(184,93,25)` | `#b85d19` ✅ |

頂端 `(25,41,79)`/`(19,16,48)`/`(23,47,22)`/`(103,50,8)` ≈ 各 stage `sky_top` 插值後 ✅

### 7.3 `screenshots/play0001.png`（遊玩中，stage_1）

| 圈選區域 | 對應程式碼 | 實測像素 | 預期值 |
|---|---|---|---|
| 紅框（上半部） | `main.cpp:152` 天空漸層 | 頂 y=45 → `(22,36,71)`；底 y=259 → `(45,79,142)` | `#162447` / `#2d4f8e` ✅✅ |
| 紅框下緣 | 地平線 `horizonY` | 截圖 y=260 → 遊戲 y=216 | `Projection.hpp:37` `horizonY = 215.0f` ✅ |
| 左/右青色橢圓 | `main.cpp:156-159` 地面 | 圈內 `(28,38,46)` | `Color{28,38,46}`（非 desert 分支）✅ |

道路（水平掃描 y=300/600、垂直掃描 x=495）：

| 元素 | 實測 | 程式碼常數 |
|---|---|---|
| 路緣紅 | `(220,38,38)` | `Color{220,38,38}` ✅ |
| 路緣白 | `(241,245,249)` | `Color{241,245,249}` ✅ |
| 柏油 A | `(47,52,63)` | `road_color "#2f343f"` ✅ |
| 柏油 B | `(38,43,52)` | `roadColB Color{38,43,52}` ✅ |
| 中心黃線 | `(250,204,21)` | `Color{250,204,21}` ✅ |
| 車道白線 | `(226,232,240)` | `Color{226,232,240}` ✅ |

椰子樹（`assets/sprites/prop_palm.png`）在 `main.cpp:1240-1265` 的 `drawList` 排序後才繪製，
因此會**疊在天空層之上**，紅框內看到的樹葉不屬於天空層。

> 左上 HP 面板、上方 GPS 框、右上 SCORE 框、右下「37 km/h」皆為 UI overlay，非背景。

### 7.4 取色指令（可重現）

```powershell
Add-Type -AssemblyName System.Drawing
$b = New-Object System.Drawing.Bitmap 'play0001.png'
$prev = $null
for ($y = 30; $y -lt $b.Height; $y++) {          # 垂直掃描找邊界
  $c = $b.GetPixel(100, $y)
  if ($prev -ne $null) {
    $d = [Math]::Abs($c.R-$prev.R) + [Math]::Abs($c.G-$prev.G) + [Math]::Abs($c.B-$prev.B)
    if ($d -gt 25) { Write-Host ("y=$y -> " + $c.R + "," + $c.G + "," + $c.B) }
  }
  $prev = $c
}
```
