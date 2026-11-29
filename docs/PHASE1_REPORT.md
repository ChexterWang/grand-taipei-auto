# Phase 1 完成報告 — 背景改「圖檔載入」（天空 + 選單 + 關卡卡片）

| 項目 | 內容 |
|---|---|
| 日期 | 2026-11-29 |
| 對應計畫 | `docs/BACKGROUND_TEXTURE_PLAN.md`（Phase 0 基礎建設 + Phase 1 天空/選單/卡片） |
| 結論 | **Phase 0 + Phase 1 完成並通過驗證**；單元測試 16/16 通過；四關天空、選單背景、關卡卡片皆由圖檔載入，缺檔/損壞檔會自動降級回原本的程式繪製 |
| 範圍外（未做） | Phase 1.6（天空移出震動相機）、Phase 2（地面）、Phase 3（道路紋理）；正式美術圖（目前為程式產生的佔位圖） |

---

## 1. 這台電腦怎麼編譯（以及上層 `Release` 資料夾能不能省時間）

**這台電腦的工具鏈**：CMake 4.4.4 + Visual Studio Build Tools 2026（MSVC 14.52、Windows SDK 10.0.22621），
`cmake --preset debug` 會自動選 `Visual Studio 18 2026` 產生器；另有 MinGW g++ 11.5，但專案 CMake 以 MSVC 為準，沒有使用。

```powershell
cd <專案根目錄>
cmake --preset debug                                   # 首次約 3 分鐘（FetchContent 下載 raylib / imgui / EnTT / spdlog / doctest）
cmake --build --preset debug -j 8 --config Debug       # 單元測試用
ctest --preset debug -C Debug --output-on-failure
cmake --build --preset debug -j 8 --config Release     # 實際執行遊戲請用 Release（原因見 §6）
build\debug\Release\GrandTaipeiAuto.exe                # 請從專案根目錄啟動
```

**上層 `Release\` 資料夾（別台機器編好的）無法省下編譯時間**：
- 它只有成品（`.exe`、`.lib`、`assets/` 副本），沒有物件檔/建置快取；Phase 1 改的是 C++ 程式碼，一定要重新編譯。
- 它仍有用處：可當作「改造前」的基準來對照畫面。
- 實務上，首次 configure+build 後（約 5–10 分鐘），之後只重編有改動的檔案，增量 build 很快。

---

## 2. 本次變更內容

### 新增檔案
| 檔案 | 用途 |
|---|---|
| `src/render/BackgroundLayout.hpp` | header-only、無 raylib 依賴。`BackgroundLayout::from(RoadGeometry)`、`skyWindow()`（等比縮放 + 視差 + wrap）、`cardThumbRect()`、`roadStrip()` |
| `assets/backgrounds/*.png`（9 張） | `menu_bg.png`、`sky_stage_1..4.png`（2048×256 水平無縫）、`thumb_stage_1..4.png`（500×280）— **佔位圖**，可用同名檔覆蓋 |
| `tools/gen_placeholder_backgrounds.ps1` | 產生上述佔位圖（PowerShell + System.Drawing，因本機無 Python） |
| `tools/capture_game.ps1` | 啟動遊戲、依步驟腳本送滑鼠/按鍵並擷取遊戲視窗，用於視覺驗證 |
| `docs/PHASE1_REPORT.md` | 本報告 |
| `screenshots/phase1_*.png`（8 張） | 驗證截圖 |

### 修改檔案
| 檔案 | 變更 |
|---|---|
| `src/config/GameConfig.hpp` | `StageDef` 新增 `skyImage / groundImage / cardThumbImage / skyScrollRate / skyParallaxFactor`；新增 `BackgroundConfig`（`menuImage` + 三個 `enable*`）；`GameConfig::background` |
| `src/config/ConfigLoader.cpp` | 解析上述欄位；缺欄位時為空字串 / 預設值（= 走原程式繪製） |
| `assets/config/game_config.json` | 每個 stage 加 5 個圖檔欄位；頂層加 `background` |
| `src/assets/AssetManager.{hpp,cpp}` | 新增 `TexFilter`、`TexWrap`；`getTexture(path, mip, filter, wrap)`；`textureMipFlags_` 改為 `TexParams`，`reloadAllTextures()` 重載後 mip/filter/wrap **全部重新套用** |
| `src/ui/DebugPanel.{hpp,cpp}` | `useSkyImage / useGroundImage / useMenuImage / skyOutsideShakeCam`；面板新增三個 checkbox（設定檔已停用者 disabled） |
| `src/main.cpp` | `BackgroundParams`（有效開關 = 設定檔 AND Debug 勾選）；`drawMenuParallaxBg` 與 `drawOutRunRoadLUT` 改簽名並加圖檔分支；6 個選單呼叫點與 1 個道路呼叫點補參數；卡片色塊加圖檔分支；條帶迴圈改用 `roadStrip()`（純搬運） |
| `tests/test_core_sim.cpp` | 新增 5 個測試；`CHECK` 巨集調整（見 §5） |
| `CMakeLists.txt` | `gta_tests` 在 MSVC 加 `/utf-8`（見 §5） |
| `README.md`、`.gitignore` | 測試數量 11→16、Windows 執行注意事項、忽略 `imgui.ini` |
| `docs/BACKGROUND_TEXTURE_PLAN.md` | §5.1 補記實作時對測試寫法的調整 |

### 設計重點（與計畫一致）
- **每個新分支都是 `if (tex) 畫圖 else <原程式碼>`**，`else` 分支內容與改造前相同。
- 天空不再把整張圖壓進 1280×215：`s = horizonY / texH`，視窗寬 `srcW = viewportW / s`，用 `REPEAT` 一次 `DrawTexturePro` 環繞，不拆兩段。
- 道路條帶幾何抽成 `roadStrip()` 並由 `drawOutRunRoadLUT` 實際呼叫，單元測試測的就是遊戲用的算式。

---

## 3. 驗證結果

### 3.1 單元測試（`gta_tests.exe`，doctest 2.4.11）
```
[doctest] test cases: 16 | 16 passed | 0 failed | 0 skipped
[doctest] assertions: 83 | 83 passed | 0 failed
```
原有 11 個 + 新增 5 個：`BackgroundLayout` 由 `RoadGeometry` 衍生、卡片縮圖矩形（250×140）、`skyWindow`（等比、wrap、窄圖降級）、`roadStrip`（含 +1px 重疊與彎道）、`StageDef/BackgroundConfig` 解析與預設值。

### 3.2 實機畫面驗證（Release 版，`tools/capture_game.ps1` 擷取）
| 項目 | 結果 | 截圖 |
|---|---|---|
| 主選單背景為圖檔（星點 + 光暈 + 淡網格疊層） | ✅ | `phase1_menu.png` |
| 關卡選擇：四張卡片縮圖各不相同（天空/城市/山林/沙漠） | ✅ | `phase1_mapselect.png` |
| Stage 1 遊玩：雲 + 太陽天空 | ✅ | `phase1_play_stage1.png` |
| Stage 2 遊玩：夜空 + 霓虹天際線 | ✅ | `phase1_play_stage2.png` |
| Stage 3 遊玩：山稜 + 霧（含彎道） | ✅ | `phase1_play_stage3.png` |
| Stage 4 遊玩：沙塵 + 夕陽（含彎道） | ✅ | `phase1_play_stage4.png` |
| 結算畫面沿用選單背景 | ✅（stage 3/4 的結算畫面截圖） | — |
| **降級：整個 `assets/backgrounds/` 改名** | ✅ 遊戲正常，天空為原漸層 | `phase1_fallback_missing_dir.png` |
| **降級：`sky_stage_1.png` 換成文字檔（損壞檔）** | ✅ 遊戲正常，天空為原漸層，無 crash | `phase1_fallback_corrupt_file.png` |
| 暫時把 stage 1 `sky_scroll_rate` 調到 40 強迫 wrap | 天空明顯橫移、無可見接縫（設定已還原） | （未存檔） |
| 道路像素抽樣：中心黃線 | ✅ `(250,204,21)` 與程式常數一致 | — |

### 3.3 建置
- Debug 與 Release 設定皆編譯成功、無新增警告（僅既有的 `strncpy` C4996 與第三方 C4819 字碼頁警告）。

---

## 4. 與計畫的差異 / 實作時的調整
1. **Phase 0 工時**：實際包含 `roadStrip` 重構、AssetManager wrap/filter 與測試，約 1 天（計畫已修訂為 1 天）。
2. **測試寫法**：沿用檔案既有的共用 `CHECK`，不使用 `doctest::Approx` / `REQUIRE`，改用 `nearf()`（原因：檔案同時支援非 doctest 的 fallback `main()`）。
3. **卡片縮圖受 `bg.sky` 控制**：關閉「Use Sky Image」時卡片縮圖也回到漸層，讓一個開關能還原整套畫面（計畫原只看檔案是否存在）。
4. **未解鎖卡片的圖檔分支會套半透明灰**（計畫 §1.4 的刻意新行為）；原漸層分支行為不變。
5. **`BackgroundLayout::from` 定義在類別之外**：MSVC 對「在含預設成員初始化的類別內，於靜態成員函式中宣告自身型別區域變數」報 C2460，改為宣告在類內、定義在類別之後（語意不變）。
6. **`main.cpp` 行號漂移**：新增程式碼後，原計畫書中 `main.cpp` 150 行之後的行號約 +32；之後請以函式名稱定位，不要信任舊行號。

---

## 5. 順手修正的既有問題（非 Phase 1 本身，但擋住在本機建置/測試）
- **`gta_tests` 在中文 Windows 無法編譯**：`sim/*.hpp` 含 UTF-8 中文字串，`gta_tests` 沒有 `/utf-8`（只有 `gta_core` 與主程式有），在 CP950 系統碼頁下出現一大串 C2001/C3872。已在 `CMakeLists.txt` 對 `gta_tests` 加 `/utf-8`。
- **既有測試在 doctest 下無法編譯**：原本就有 `CHECK(a && b)`，doctest 2.4.11 以 static_assert 禁止。已用 `#define CHECK(...) DOCTEST_CHECK((__VA_ARGS__))` 整體加括號，行為不變。
  （README 先前聲稱 `ctest` 通過，在這台機器上改動前其實無法編譯；請留意其他機器是否使用不同的 doctest 版本。）

---

## 6. 已知問題 / 風險
1. **Debug 版啟動後被 ImGui 斷言中止**：
   `AddFontDefault() font selection heuristic parameters changed between load/init time and now ...`（`imgui.cpp:11288`）。
   原因與本次改動無關：`CMakeLists.txt` 以 `GIT_TAG master` 抓 Dear ImGui，版本會漂移，這台機器抓到的新版加了這個斷言。
   Release 版斷言停用、遊戲可正常執行（日誌仍會印一行 `imgui-error`）。**建議另開工作把 ImGui 釘在固定 tag**（不在本次範圍）。
2. **佔位圖是程式產生的，不是正式美術**：構圖簡單、僅用來打通管線與驗證規格（尺寸、無縫、底部 8px 漸變）。
3. **`useGroundImage` 與 `skyOutsideShakeCam` 目前無效果**：欄位與 Debug 勾選已在，但地面圖（Phase 2）與天空移出震動相機（Phase 1.6）尚未實作。

---

## 7. 尚未驗證（誠實揭露）
| 項目 | 狀況 |
|---|---|
| 道路層像素 MAE = 0（§5.3） | **未量測**。遊玩狀態隨時間變動，無法取得逐像素相同的前後畫面；改以 `roadStrip` 數值單元測試 + 中心黃線取色 + 目視比對替代。`else` 分支與條帶迴圈算式未改。 |
| Debug 面板 Reload Textures 後 wrap 仍為 `REPEAT` | **未實機操作**（程式路徑已實作：`reloadAllTextures()` 套用 `TexParams`），建議手動按一次確認天空無接縫。 |
| Debug 面板三個 checkbox 的即時切換 | **未實機操作**。 |
| FPS（≥58）、紋理數量（`loadedTextureCount()`）、啟動時間增量 | **未量測**。 |
| `REPEAT` 環繞路徑 | 以 `sky_scroll_rate=40` 強迫捲動，畫面無可見接縫；但未用儀器確認哪一幀實際跨過 `texW`。 |
| 縮放視窗、撞車震動、教學提示框對比、霧氣疊層 | 未逐項驗收。 |
| 鍵盤輸入 | 擷取腳本以 `keybd_event` 注入按鍵，GLFW 視窗未收到，故導覽一律用滑鼠點擊；遊玩畫面是「車輛未加速、未按 W」的起步狀態（結算畫面為熄火 STALLED）。 |

---

## 8. 下一步建議
1. 手動快速檢查：F1 面板勾選/取消三個 checkbox、按 Reload Textures、縮放視窗、撞車震動。
2. 用正式美術覆蓋 `assets/backgrounds/` 同名檔；注意計畫 §3.5 的規格（天空底部 8px 漸變到地面色、不放文字）。
3. 決定是否做 Phase 2 方案 D（平面地面圖，0.5 天；只解決辨識度）或直接評估 D′（透視滾動，才解決速度感）。
4. 把 Dear ImGui 釘到固定 tag，並確認 Debug 版可執行。
