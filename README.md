# Grand Taipei Auto（台大交通大亂鬥）— M4 完整體驗與教學模式版（純 C++17）

本版本完成 **M4 完整體驗升級**，並已固化所有 macOS (AppleClang 21 / CMake 4.x / Dear ImGui 1.92+) 與 Windows 跨平台相容修正。

## 1. M4 核心新增與體驗升級
- **清楚的 4 種結局與 1.4 秒定格演出（`RunOutcome`）**：
  - `COMPLETED`（抵達終點線通關）、`CAUGHT`（遭校警超車切入前方攔停）、`CRASHED`（撞擊硬障礙致 HP 歸零）、`STALLED`（非紅燈停止超過 2.5 秒警告後熄火），結束前定格顯示專屬大字橫幅再進入違規鑑定報告。
- **追捕者「逼近 → 並排超車 → 切入攔截」可視化（`PursuitSystem`）**：
  - 頂部新增「追捕距離雷達條」與「車內後視鏡預警窗」；校警進入 `8m` 內會切換至相鄰車道一路超車與玩家並排狂閃警燈，若未在黃金時間內按 **`[Space]` 大聲公**或**飄移加速**甩開，便會切至正前方攔停觸發 `CAUGHT`。
- **完整 Help 系統、情境動態提示與 4 步驟教學／練習模式（`TutorialSystem`）**：
  - 首頁新增 **`教學與練習模式 [T]`**（不扣血、不計排名，手把手帶你實戰換道 → 飄移加速 → 大聲公震飛並排校警 → 紅燈停讓）與 **`操作與道具說明 [H]`** 圖文指南。
  - 遊戲中隨時按 **`[H]`** 或 **`[Esc]`** 暫停查閱操作與道具說明；校警逼近且持有大聲公時，車頭上方自動跳出閃爍金框提示按下 `[Space]`。
- **繁體中文零缺字與 C1 連續彎道**：內建單檔 `NotoSansTC-Bold.otf`（全專案自動掃描零缺字，已移除過時的 `rlImGuiReloadFonts()`）與 64 切片 OutRun 逐帶二次積分彎道，搭配 16 項純 C++17 無頭單元測試。

## 2. 一鍵建置與啟動
```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
./build/debug/GrandTaipeiAuto            # macOS / Linux
.\build\debug\Debug\GrandTaipeiAuto.exe  # Windows (MSVC)
```
（遊戲中按 `H` / `Esc` 暫停看操作說明、`M` 靜音、`F1` 開關調參面板。）

**Windows 注意事項**
- 請從**專案根目錄**啟動執行檔（程式以相對路徑 `assets/...` 讀檔）。
- 相依套件的 Dear ImGui 以 `master` 抓取；若 Debug 版啟動後被 ImGui 斷言中止
  （`AddFontDefault() font selection heuristic parameters changed ...`），改建 Release 版：
  `cmake --build --preset debug --config Release`，再執行 `build\debug\Release\GrandTaipeiAuto.exe`。
- 驗證畫面可用 `tools/capture_game.ps1` 啟動遊戲並依步驟腳本截圖；佔位背景圖由
  `tools/gen_placeholder_backgrounds.ps1` 產生。
