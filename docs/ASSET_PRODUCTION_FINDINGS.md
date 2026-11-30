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

## 8. 待決定的問題

1. `ground_image` 欄位要直接移除，還是補四張地面圖？（建議移除）
2. 遠山輪廓要用 JSON 多邊形，還是 1 張 alpha PNG？（JSON 才能做季節色相置換）
3. Logo 手寫字由誰產出？（外部手寫掃描 → 矢量化 → 像素化，或請組員手繪）
4. 步驟 4 的像素畫重畫，在 12/12 錄影前是否來得及？若來不及，是否先只做「背景 + Logo」，前景維持現況並在報告中說明？
