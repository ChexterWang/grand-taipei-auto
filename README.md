# Grand Taipei Auto（台大交通大亂鬥）— M4 完整體驗與教學模式版（純 C++17）

本版本完成 **M4 完整體驗升級**，並已固化所有 macOS (AppleClang 21 / CMake 4.x)、Linux (GCC 14 / raylib 5.5) 與 Windows (MSVC) 跨平台相容修正；Dear ImGui 已釘死 **v1.93.1**。

## 1. M4 核心新增與體驗升級
- **清楚的 4 種結局與 1.4 秒定格演出（`RunOutcome`）**：
  - `COMPLETED`（抵達終點線通關）、`CAUGHT`（遭校警超車切入前方攔停）、`CRASHED`（撞擊硬障礙致 HP 歸零）、`STALLED`（非紅燈停止超過 2.5 秒警告後熄火），結束前定格顯示專屬大字橫幅再進入違規鑑定報告。
- **追捕者「逼近 → 並排超車 → 切入攔截」可視化（`PursuitSystem`）**：
  - 頂部新增「追捕距離雷達條」與「車內後視鏡預警窗」；校警進入 `8m` 內會切換至相鄰車道一路超車與玩家並排狂閃警燈，若未在黃金時間內按 **`[Space]` 大聲公**或**飄移加速**甩開，便會切至正前方攔停觸發 `CAUGHT`。
- **完整 Help 系統、情境動態提示與 4 步驟教學／練習模式（`TutorialSystem`）**：
  - 首頁新增 **`教學與練習模式 [T]`**（不扣血、不計排名，手把手帶你實戰換道 → 飄移加速 → 大聲公震飛並排校警 → 紅燈停讓）與 **`操作與道具說明 [H]`** 圖文指南。
  - 遊戲中隨時按 **`[H]`** 或 **`[Esc]`** 暫停查閱操作與道具說明；校警逼近且持有大聲公時，車頭上方自動跳出閃爍金框提示按下 `[Space]`。
- **繁體中文零缺字與 C1 連續彎道**：內建單檔 `NotoSansTC-Bold.ttf`（約 7000 字的子集字型：Big5 常用字加標點符號，由 Windows 內建的 Noto Sans TC 可變字型以 `tools/build_font_subset.py` 取 Bold 後產生，授權 SIL OFL 1.1；已移除過時的 `rlImGuiReloadFonts()`）。新增中文字串後請跑 `uv run python -I tools/check_charset.py . --fix`：它會檢查字集與字型檔是否都有該字，字型有、只是沒進 `ui_charset.txt` 的字會自動補進去與 64 切片 OutRun 逐帶二次積分彎道，搭配 28 項純 C++17 無頭單元測試。

## 2. 一鍵建置與啟動
```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
./build/debug/GrandTaipeiAuto            # macOS / Linux
.\build\debug\Debug\GrandTaipeiAuto.exe  # Windows (MSVC)
```
（遊戲中按 `H` / `Esc` 暫停看操作說明、`M` 靜音、`F1` 開關調參面板。）

**Windows 注意事項**
- 請從**專案根目錄**啟動執行檔（程式以相對路徑 `assets/...` 讀檔）。
- 驗證畫面可用 `tools/capture_game.ps1` 啟動遊戲並依步驟腳本截圖；佔位背景圖由
  `tools/gen_placeholder_backgrounds.ps1` 產生。

**Linux 相依套件**（Debian 13 / GCC 14 實測可過，X11 + OpenGL 3.3 後端）
```bash
sudo apt install --no-install-recommends \
  cmake pkg-config ninja-build build-essential \
  libgl1-mesa-dev libglu1-mesa-dev libegl-dev \
  libx11-dev libxext-dev libxrandr-dev libxinerama-dev \
  libxcursor-dev libxi-dev libxfixes-dev \
  libdrm-dev libasound2-dev libpulse-dev
```

**Dear ImGui 版本（重要，請勿改回 `master`）**
- Dear ImGui 以 `GIT_TAG v1.93.1` 釘死；`master` 是移動靶，升級請改 tag 後重跑 `ctest` 並實際啟動遊戲驗證。
- 1.92+ 新增的 `AddFontDefault()` bitmap/vector 啟發式會在**第 2 幀**重算並與載入時的判定比對。
  本專案隨後把 `io.FontDefault` 換成 18px 的 CJK 字型，使 `style.FontSizeBase` 由預設 13px 變成 18px
  （判定門檻為 15px），判定翻轉即觸發
  `AddFontDefault() font selection heuristic parameters changed ...` 斷言中止。
  此問題與編譯器／作業系統無關，macOS、Windows、Linux 皆會發生。
- 現行解法：`rlImGuiSetLoadFontsCallback()` 安裝 `loadImGuiDefaultFont()`，
  在其中明確呼叫 `AddFontDefaultVector()` 跳過啟發式（`imgui.h` 官方建議用法）。
- 舊版 README 建議的「改建 Release 版」只是把 `IM_ASSERT` 關掉、掩蓋問題而已，已不需要該繞道步驟。
