# M4.5 架構重構與組員版本融合紀錄（Changelog）

> **基底版本**：組員 `grand-taipei-auto-main`（含全套 V2 HUD、色帶天空、遠景剪影、B1 跳字、教學逐步解鎖、ImGui `v1.93.1` 鎖版與 33 項無頭測試）  
> **重構目標**：100% 保留組員所有視覺、手感、工具、文件與測試成果，同時將 2,219 行的 `src/main.cpp` 拆解為嚴格 5 層 DAG 架構（`main.cpp` 縮減至 19 行），並補齊 C++ 課程核心設計模式。

## 1. 組員原始專案成果盤點（100% 保留）
- **新增 Asset 與設定**：`assets/backgrounds/`（9 張背景與縮圖）、`assets/sprites/obs_police_front.png`、`assets/fonts/NotoSansTC-Bold.ttf`（約 7,000 字子集）、`game_config.json` 的 `background`/`sky_bands`/`skylines`。
- **新增純 C++ 模擬模組（Layer 3）**：`DriftBar.hpp`、`EventLog.hpp`、`GpsLayout.hpp`、`HpBarAnim.hpp`、`BackgroundLayout.hpp`、`ScorePopup.hpp`，以及升級後的 `TutorialSystem.hpp`、`PursuitSystem.hpp`、`CarPhysics.hpp`。
- **組員開發工具與文件**：完整保留 `tools/check_charset.py`、`tools/build_font_subset.py`、`tools/gen_sky_bands.py`、`tools/gen_skyline.py`、`docs/` 與 `screenshots/`。
- **建置穩定性修正**：保留 `CMakeLists.txt` 中 `imgui` 釘死 `v1.93.1` 與 MSVC `gta_tests` `/utf-8` 編譯旗標，以及 `loadImGuiDefaultFont()` 修正 Dear ImGui 1.92+ Debug 版字型啟發式斷言。

## 2. 本次 M4.5 重構修正對照表

| 修正項目 | 原組員版本 | M4.5 融合重構後 | 工程與課程效益 |
| :--- | :--- | :--- | :--- |
| **入口點拆解** | `src/main.cpp`（2,219 行單檔上帝函式） | `src/main.cpp`（**19 行**）+ `src/app/GameApp.{hpp,cpp}` + `src/app/GameContext.hpp` | 徹底消除 2,200+ 行巨型檔案與 30+ 區域變數，由 `GameApp` 以 RAII 管理生命週期 |
| **多型場景狀態機** | `AppScene` enum + 1,000 行 `if/else` | `src/scenes/IScene.hpp` + `SceneManager.hpp` + `MenuScenes.{hpp,cpp}`（7 場景）+ `PlayScene.{hpp,cpp}` | 實戰 **Inheritance & Polymorphism** 與 `std::unique_ptr`，團隊可並行開發不同場景不衝突 |
| **渲染層抽離** | 天空、遠景、道路與全部 V2 HUD 繪製函式全寫在 `main.cpp` | 拆為 `src/render/RoadRenderer.{hpp,cpp}` 與 `src/render/HudRenderer.{hpp,cpp}` | `MapSelectScene` 與 `PlayScene` 共用同一份背景／遠景／HUD 模組，職責單一 |
| **模板零堆積物件池** | `ParticleSystem` 與 `bullets` 使用 `std::vector` 動態配置與 `erase` | 新增 `src/core/FixedPool.hpp`（`FixedPool<T, Capacity>`），套用於 `ParticleSystem` 與 `PlayScene::bullets_` | 實戰 **Templates**，達成零堆積配置與 $O(1)$ Swap-and-Pop 回收 |
| **運算子多載** | 道路座標散落於 `float laneX, zRel`；排行榜排序寫 Lambda | 新增 `src/core/RoadCoord.hpp`（`+`, `-`, `*`, `+=`, `==`）與 `LeaderboardEntry::operator>` | 實戰 **Operator Overloading**，排行榜直接以 `std::sort(..., std::greater<>{})` 排序 |
| **自訂例外階層** | `LeaderboardIO.cpp` 使用靜默 `catch (...) {}` | 新增 `src/core/GameExceptions.hpp`（`GameException` → `ConfigLoadException` / `SaveDataException`） | 實戰 **Exception Handling**，`GameApp` 與 `main()` 分級記錄錯誤並安全回退，不再靜默吞錯 |
| **無頭測試擴充** | `tests/test_core_sim.cpp` 共 33 項測試 | 保留全部 33 項組員測試 + 新增 3 項 M4.5 核心測試（共 **36 項**） | 同時覆蓋組員 V2 HUD 與 M4.5 模板／運算子／例外邏輯 |
| **字集自動檢核** | 需手動確認新字串不缺字 | 已執行 `python3 tools/check_charset.py . --fix` 通過兩道檢核（0 缺字） | 保證所有繁中字串 100% 正確渲染 |
