# 素材產製調查：哪些能用程式畫、哪些必須手繪

| 項目 | 內容 |
|---|---|
| 日期 | 2026-11-30 |
| 性質 | **調查與清單**，本文件尚未修改任何遊戲程式碼或素材 |
| 關聯 | [`MISTRIA_STYLE_GUIDE.md`](MISTRIA_STYLE_GUIDE.md)（風格規則）、[`BACKGROUND_RENDERING.md`](BACKGROUND_RENDERING.md)（繪製路徑） |
| 方法 | 量測 `assets/**` 全部 PNG 的尺寸／唯一色數／暗色比例，比對 `game_config.json` 宣告與實際檔案 |

## 0. 一句話結論

**天空、地面、雲、星月、天氣、UI、menu_bg 全部可以程式生成；真正非畫不可的只有「辨識度內容」——Logo 手寫字、載具、障礙物、角色、頭像、路側場景、UI 圖示。**

---

## 1. Finding #1（Bug）：`ground_image` 宣告了但檔案不存在

`game_config.json` 中 `background.enable_ground_image = true`，且四個 stage 都寫了 `ground_image`，但檔案全缺：

```text
OK   sky_image         assets/backgrounds/sky_stage_1.png
MISS ground_image      assets/backgrounds/ground_stage_1.png
OK   card_thumb_image  assets/backgrounds/thumb_stage_1.png
（stage_2 / 3 / 4 同樣：sky ✓、ground ✗、thumb ✓）
OK   menu_image        assets/backgrounds/menu_bg.png
```

**影響**：地面一直走程序繪製的 fallback 路徑，`enable_ground_image` 這個開關其實是空轉的。
**處置建議**：直接把四個 stage 的 `ground_image` 欄位與 `enable_ground_image` 移除（地面本來就該是程序繪製，見 §2），避免之後誤以為有圖檔在生效。

## 2. Finding #2（最大落差）：現有素材色數與目標風格差 2~3 個數量級

| 素材 | 尺寸 | 唯一色數 | 暗色(V<0.18)比例 |
|---|---|---|---|
| `obs_bus.png` | 360×320 | **36,728** | 15.7% |
| `portrait_uncle_shuiyuan.png` | 480×540 | 32,401 | 3.2% |
| `obs_truck_door.png` | 320×280 | 34,884 | 14.4% |
| `obs_police_pursuit.png` | 320×240 | 24,066 | 16.5% |
| `car_player_idle.png` | 320×240 | 14,816 | 38.2% |
| `prop_palm.png` | 180×320 | 14,719 | 8.0% |
| `cat_sheet.png` | 384×128 | 9,257 | 3.8% |
| `bike_student.png` | 128×192 | 6,932 | 23.9% |
| `ped_phone.png` | 128×192 | 4,691 | 8.5% |
| `animal_blue_magpie.png` | 128×128 | 3,266 | 7.3% |
| `item_guai_guai.png` | 96×96 | 3,161 | 2.6% |
| `item_megaphone.png` | 96×96 | 2,747 | 6.7% |
| **背景 `sky_stage_*`** | 2048×256 | **306 / 985 / 1783 / 1963** | — |
| **`menu_bg.png`** | 1280×720 | 543 | — |
| **`thumb_stage_*`** | 500×280 | 1063–1913 | — |

對照目標風格（Mistria）：**每一層只有 4–29 色**（天空 9 色、遠崖 6 色、前景草 7 色、遠山 18 色）。

→ 現況是「平滑漸層／類照片渲染」，與目標的「極小色版＋階梯色帶」不同調。**背景先改，角色載具遲早要重畫**，否則前景會像貼上去的另一種畫風。

## 3. 可以程式畫（不需要圖檔，甚至該把圖檔刪掉）

| 項目 | 現況 | 做法 |
|---|---|---|
| **天空色帶** | `sky_top`/`sky_bot` 兩色漸層 + 2048×256 圖檔 | config 擴成 `sky_bands`（9 段 hex + y%），`BackgroundLayout` 直接畫色帶；可省 4 張圖 |
| **地面／道路** | 已用 `RoadCurveLUT` 條帶繪製 | 維持（見 Finding #1） |
| **雲** | 無 | 手畫 **1 張**剪影 → 程式做位移＋時段染色（目標風格也是 back/front 同形狀換色） |
| **星／月** | 無 | 純程序：點 + 圓 + 遮罩 |
| **雨／雪／沙塵** | `ParticleSystem.hpp` 已有 | 維持；天氣差異全靠粒子（目標風格雨雪共用同一張天空） |
| **陰影** | 無 | 壓扁橢圓 |
| **UI 面板／按鈕／卡片** | `DrawRectangleRounded` 13 處、`...LinesEx` 11 處 | 維持 |
| **速度線／震屏／閃白／警燈** | 部分有 | 程序 |
| **大氣透視霧** | `visibility_fog` 已有（0 / 0.05 / 0.22 / 0.35） | 程序疊色，越遠越淡 |
| **`menu_bg`** | 1280×720 / 543 色 | **可程式合成**：色帶 + 遠山多邊形 + 雲 + 前景草 |

## 4. 要「畫」但可存成資料、不用圖檔

1. **遠山輪廓** — 存 JSON 多邊形點（160×96 座標系），程式填色。4 關 × 3 層（far/mid/near）= 12 組點陣；換季節只改色表。
2. **前景草／灌木剪影** — 同上，或 1 張 alpha PNG。
3. **關卡卡片 `thumb`** — 可**程式合成**（色帶 + 遠山 + 雲 + 該關標誌物），不必手畫四張 500×280。

## 5. 一定要手畫（辨識度內容，程序生成不出來）

| # | 項目 | 現況 | 需產出 |
|---|---|---|---|
| 1 | **標題 Logo**（手寫／毛筆「台大交通大亂鬥」） | 無 | 1 張 static + 1 條動畫條 |
| 2 | **玩家載具**（4 種 `vehicle_theme`） | 僅 `car_player_idle`（14,816 色） | 4 張，≤32 色像素畫 |
| 3 | **障礙物** | bus / truck_door / police_pursuit（2.4–3.7 萬色） | 3 張重畫 |
| 4 | **道具** | guai_guai / megaphone | 2 張重畫 |
| 5 | **行人／動物** | ped_phone / bike_student / magpie / cat_sheet | 4 組（含動畫格） |
| 6 | **過場頭像** `transition_tip.portrait` | **只有 1 張** | 每關 1 張 → 補 3 張 |
| 7 | **路側場景** `side_theme` | 僅 `prop_palm` | palms / neon_city / mountain_forest / desert_storm 各 2–4 種 |
| 8 | **UI 圖示**（硬幣、警報、加速、按鍵提示） | 無，現用文字 | 18×18 模數，約 8–12 個 |

## 6. 字型：Logo 做「圖」，不做字型

- **內文**：`NotoSansTC-Bold.otf` 保留（繁中零缺字；`ui_charset.txt` 子集化 + `LoadFontEx` 已就緒）。
- **HUD 數字／英文**：可加一套像素字，但**只給數字＋拉丁**（CJK 像素字體積可達數 MB），一樣走子集化。
- **標題手寫字**：做**圖**，不做字型——Logo 需要描邊、陰影、漸層、浮動動畫，字型做不到。

## 7. 建議動手順序（依 CP 值）

| 步驟 | 項目 | 需要畫技？ | 預期效果 |
|---|---|---|---|
| 1 | 天空改 `sky_bands` 色表 | **不用** | 立刻最像，零手繪 |
| 2 | 遠山輪廓 JSON + `menu_bg` 程序合成 | 少量 | 整屏質感跳上來 |
| 3 | Logo 手寫字 | 需要 | 選單第一眼，辨識度最高 |
| 4 | 載具／障礙物重畫 ≤32 色 | 需要（**最大工作量**） | 消除前景與背景畫風割裂 |
| 5 | 補頭像、路側場景、UI 圖示 | 需要 | 完整性 |

步驟 1、2 完全不需要畫技，屬純程式工作。

## 8. 已決定事項（2026-11-30）

| # | 問題 | 決定 |
|---|---|---|
| 1 | `ground_image` 欄位要移除嗎？ | **不移除**。保留 `ground_image` 欄位與 `enable_ground_image` 開關（地面仍走程序繪製，但保留未來補圖的能力）。Finding #1 視為「已知狀態」而非待修。 |
| 2 | 遠山輪廓用 JSON 多邊形還是 alpha PNG？ | **JSON 多邊形**。只有存成點陣才能做季節/時段的色相置換（§4）。 |
| 3 | Logo 手寫字由誰產出？ | **暫不處理**，留待後續。 |
| 4 | 步驟 4（載具/障礙物重畫）在 12/12 前是否來得及？ | **暫不處理**，留待後續。 |

## 9. 進度

### ✅ 步驟 1：天空改 `sky_bands` 色表（2026-11-30 完成）

| 項目 | 內容 |
|---|---|
| 設定 | 每個 stage 新增 `sky_bands`（9 段 `{y, color}`），由 `tools/gen_sky_bands.py` 從該關 `sky_top`/`sky_bot` 做 HSV 插值產出（見下方「配色修正」） |
| 結構 | `SkyBand{y, hex}` → `StageDef::skyBands`；`ConfigLoader` 解析 `sky_bands` |
| 幾何 | `render::skyBandRects(tops, skyH)`（純函式、無 raylib 依賴、可單測） |
| 繪製 | `drawSkyBands()`；優先級 **色表 > 天空圖檔 > 兩色漸層**，段間 +1px 防縫隙 |
| 套用範圍 | 遊戲中天空（`drawOutRunRoadLUT`）+ 選關卡片 thumb（見下方「配色修正」） |
| 測試 | 新增 `skyBandRects` 單測（無縫、最後段到地平線、非遞增壓零高度、越界 clamp）+ 解析測試；共 17 cases / 112 assertions 全過 |
| 相容性 | 未寫 `sky_bands` 的 stage 自動退回圖檔/兩色漸層，舊行為不變 |

**四關色表設計**（沿用各關原本的色相家族，色帶兩端 = 該關 `sky_top` / `sky_bot`）：

| stage | 主題 | 色相範圍 | 飽和 | 明度 | 頂端 → 地平線 |
|---|---|---|---|---|---|
| 1 臺大校園（椰林大道） | 藍夜 | H223→219 | 69→68 | 28→56 | `#162447` → `#2D4F8E` |
| 2 繁華都市（公館/羅斯福路） | 紫夜 | H246→245 | 71→57 | 16→39 | `#0F0C29` → `#302B63` |
| 3 蜿蜒山林（北宜/陽明山） | 森林綠 | H120→113 | 55→49 | 16→34 | `#132A13` → `#31572C` |
| 4 狂野沙漠（末日沙塵暴） | 沙塵橘 | H27→26 | 93→86 | 36→72 | `#5C2C06` → `#B85D19` |

#### 配色修正（2026-11-30，天空/thumb 與原設計衝突）

**問題**：第一版色表把 stage 1 改成 Mistria 式晴空（H202、V80→93）、stage 3 改成雨霧藍灰（H206）。
但地面 `{28,38,46}`、副道 `{38,43,52}`、霧色、UI 面板都是寫死在 `main.cpp`、對著原本的夜空/森林綠調的，
於是 stage 1 出現「亮藍白天 + 近黑夜間地面」的硬接縫，stage 3 離開綠色色相家族。

**處理**（範圍限定在天空 + thumb，不動地面/路面/UI）：
1. 色帶改為從各關 `sky_top` / `sky_bot` 產生：只借 Mistria 的**技法**（9 段階梯、段厚不均、色相基本固定），
   不換各關配色。要改色：改 `sky_top`/`sky_bot`（或 `tools/gen_sky_bands.py` 的 `OVERRIDES`）後重跑腳本。
2. thumb 改畫「遊戲同一份色帶天空 + 地面 + 路面三角」（`drawStageThumbScene`，版型沿用舊 PNG：地平線 54%、
   路面三角底邊半寬 0.38×寬）。優先級與遊戲中天空一致：**色帶（受 sky 開關控制）> thumb 圖檔 > 兩色漸層**；
   地面色、霧色抽成 `stageGroundColor()` / `stageFogColor()`，遊戲中與卡片共用（stage 3/4 的卡片因此也帶同一層霧）；鎖定關卡加暗色遮罩（此路徑尚未實機目視驗證）。
3. 第一版晴空/雨霧色表保留在 git 歷史（`5ec4cc0`），日後若要走「晴空」路線可從那邊取回。

**更正前版紀錄**：前版寫「選單卡片 thumb 9/9 段全中」不符實況。原本的程式先看 `thumb_stage_*.png`，
只有關閉 sky 開關時才會落到色帶，所以預設情況下卡片一直顯示舊 PNG（夜空 + 雲），
與進關後的新色帶天空不同色。本次已改成色帶優先。

#### 實機驗證（截圖逐像素比對）

用 `xdotool` 操作選單 + `import` 截圖，再拿截圖像素與 config 色表比對：

| 場景 | 結果 |
|---|---|
| 選單卡片 thumb（四張） | ⚠️ 前版結論作廢：預設實際顯示舊 PNG，並未使用色帶（已於「配色修正」處理） |
| 遊戲中天空（stage 1，跨多幀） | **9/9 段全中**；段界落在 y=0/60/86/116/129/176/184/191，與 `y 比例 × horizonY(215)` 完全吻合 |

**更正**：前版寫「遠山層半透明蓋住上半部色帶」不成立——`src/` 內**沒有任何遠山/山脈/天際線繪製程式**（grep `hill|mountain|skyline|silhouette` 無結果）。
當時那張截圖其實是**選單/結算畫面**：`drawMenuParallaxBg()` 會用 menu_bg 圖（或不透明漸層 `#090D16→#1E293B`）蓋滿整屏，再疊 `#0F172A` 面板與 `#34D399` 邊框，
所以看到的「暗色漸層 + 色帶邊界階梯」是選單疊在舊幀上的結果，不是遊戲中的遮蓋。
**結論：色帶在遊戲中是否被遮擋，尚未驗證。**步驟 2 開始前需先取得一張可靠的遊戲中截圖作為基準。

#### 驗證時踩到的坑（留檔備查）

- `xdotool key --window <id>` / `click --window <id>` 的**合成事件 raylib 不收**，必須用不帶 `--window` 的 XTest 事件（先 `mousemove --window` 定位、再 `click` / `key`）。
- 點擊要生效得用 `mousedown` + 稍後 `mouseup`；`xdotool click 1` 的按壓時間太短，偶爾會漏。
- 遊戲啟動會先進 `IdInput`（輸入玩家名），要按 **兩次 Enter** 才到選關畫面。
- `pkill -f GrandTaipeiAuto` 會把命令列裡含該字串的 shell 一起殺掉，要用 `pkill -x`。

### ✅ 步驟 2：遠景剪影層（JSON 點陣 + 視差捲動）

| 項目 | 內容 |
|---|---|
| 設定 | 新增頂層 `skyline`，以 `side_theme` 為 key；每層 `{name, scroll_px_per_m, curve_gain, height, color, points}` |
| 結構 | `SkylinePoint{x,h}` / `SkylineLayer` → `GameConfig::skylines`；`findSkyline(theme)` 找不到回傳 nullptr（**不**退回其他主題，避免畫錯關卡） |
| 開關 | `background.enable_skyline` + debug 面板 `Use Skyline` |
| 幾何 | `render::skylineTopEdge()` / `skylineTileOffsets()` / `skylineFillTriangles()`（純函式、無 raylib / 無 config 型別依賴） |
| 繪製 | `drawSkyline()`：tile 寬 = 畫面寬，far → near 依序畫，**逐欄梯形填充**（底邊補在地平線上，並裁切到天空矩形）；在天空之後、**地面之前**，些微超出地平線的點會被地面蓋掉 |
| 捲動 | `scroll = distanceM × scroll_px_per_m + curveOffset × curve_gain`；far 0.30 / mid 0.70 / near 1.40 px/m，曲線權重 0.20 / 0.40 / 0.65 |
| 工具 | `tools/gen_skyline.py`（幾何 + 顏色）、`tools/preview_skyline.py`（離線預覽，不用開遊戲就能調輪廓） |
| 配色 | 遠景色一律由該關 `sky_bot` 做飽和/明度縮放派生（far 0.85/0.72、mid 0.95/0.52、near 1.00/0.36），`gen_sky_bands.py` 重跑時會一起更新，不會出現天空改了、山還是舊色 |
| 測試 | 新增 `skylineTopEdge`、`skylineTileOffsets`、skyline 解析三組單測；共 20 cases / 189 assertions 全過 |

#### 踩到並修掉的問題：近層把遠層整片吞掉

第一版每層剪影的 h 最小值高達 0.25–0.50，等於「懸空的厚板」。以 stage 1 為例：
far 最高 0.60×0.18 = 0.108，而 near 最低 0.35×0.34 = 0.119 → **far 可見度 0%**，白畫一層。

**修法**：不手改幾百個點，而是在 `gen_skyline.py` 加一層**垂直重映射** `DEPTH_RANGE`：
先把每層 h 正規化，再線性塞進 `[floor, ceil]`（far 0.15–0.80、mid 0.12–0.90、near 0.10–1.00）。
仿射變換保序，所以「首尾 h 相等」的 tile 接縫條件不會被破。

重映射後各層可見度（400 欄取樣）：

| stage | far | mid | near | 最高輪廓 / 色帶仍可見 |
|---|---|---|---|---|
| 1 palms | 12.5% | 13.0% | 74.5% | 34% / 66% |
| 2 neon_city | 13.0% | 40.0% | 47.0% | 40% / 60% |
| 3 mountain_forest | 10.0% | 44.0% | 46.0% | 33% / 67% |
| 4 desert_storm | 19.8% | — | 80.2% | 22% / 78% |

高度預算維持「色帶天空仍佔上半部 60% 以上」；沙漠因霧濃只留兩層且壓到 22%。

#### 驗證方式與侷限

- 幾何與解析：單元測試。
- 形狀與深度：用 `tools/preview_skyline.py` 離線渲染（與 `BackgroundLayout.hpp` 同式的純函式），
  再轉成 ASCII 剖面逐關檢查，並用 400 欄取樣算各層可見度。
- **raylib 實際繪製路徑已實機截圖目視驗證**（見下方「遠景繪製蟲」）；仍未做逐像素比對，
  因為遠景近層都是極深色、容易與 UI 深色面板撞色，全域顏色比對不可靠。

#### 遠景繪製蟲（實機截圖才發現，單測抓不到）

第一版只經程式審查與啟動驗證就 commit，實機一跑出現兩個蟲：

| # | 現象 | 原因 | 修法 |
|---|---|---|---|
| 1 | 遊戲中建築變成斜坡、山變成鯊魚鰭狀；選關 thumb 長出大片尖刺 | 用「以左下角為中心的扇形」填色。扇形只對「從左下角看得到整個輪廓」成立，輪廓只要有往右上爬的線段（建築側邊、山的上坡），三角形就蓋到輪廓上方。同一輪廓實算面積 19500，正確值 12500 | 改成逐欄梯形填色 `skylineFillTriangles()`，對任何高度函數都正確、欄與欄互不重疊 |
| 2 | thumb 的尖刺蓋過卡片文字、溢到隔壁卡片 | thumb 路徑把螢幕絕對座標 `y+skyH`（≈373）當「天空高度」，層高預算變約 5 倍；tile 也從螢幕 x=0 而非 thumb 左緣開始，且沒有裁切 | `drawSkyline()` 改收天空矩形 `(x, y, w, skyH)`，高度預算與 tile 原點都相對於它；幾何在 `skylineFillTriangles` 內水平裁切 |

兩個蟲在遊戲全螢幕路徑都不明顯（天空矩形剛好是 `(0, 0, W, horizonY)`，絕對座標與相對座標相等），
所以 #2 只會在 thumb 出現。新增單測 `skylineFillTriangles`：面積 = 折線下梯形積分（舊扇形算法在同一輪廓是 19500，會失敗）、
重心不可高於上緣、頂點繞向與 `drawTrap` 一致、裁切後不超出範圍、thumb 情境不溢出也不超過層高預算。
實機驗證：四關天空 + 選關畫面截圖；stage 3 按住加速前後比對，三層山以不同速度向左捲動、tile 接縫無縫。

### ⏭ 下一步：步驟 2 — 背景遠景輪廓

每關一個主題，與現有 `side_theme` 一一對應（不需新增概念，直接以 `side_theme` 為 key）：

| stage | `side_theme` | 遠景主題 | 輪廓特徵 |
|---|---|---|---|
| 1 臺大校園 | `palms` | **校園建築** | 低矮、斜屋頂、鐘樓當地標 |
| 2 繁華都市 | `neon_city` | **都市建築** | 高樓天際線 + 窗格點陣 |
| 3 蜿蜒山林 | `mountain_forest` | **山** | 三層疊山 + 森林線 |
| 4 狂野沙漠 | `desert_storm` | **沙丘** | 平緩曲線 + 沙脊線 |

要與**路旁物件**（`RoadsidePropComp`，隨透視縮放）明確區分：遠景是地平線以上的靜態層，兩者可共存。

