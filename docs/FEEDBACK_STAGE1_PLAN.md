# Stage 1 計畫報告：回饋評估 B4、C1、C4、C5、B1

| 項目 | 內容 |
|---|---|
| 日期 | 2026-11-30 |
| 基準 | commit `0cf0cc8`（本文所有行號都以此為準，動工後會漂移） |
| 性質 | **只含計畫，尚未修改任何遊戲程式碼** |
| 範圍 | B4 退出關卡、C1 loading 改按鍵、C4 逐步提示、C5 HUD 逐步出現、B1 積分增加提示 |
| 名詞 | 本文的「Stage 1」指「第一批實作」，和遊戲裡的關卡一無關；遊戲關卡一律寫「關卡一」 |
| 來源 | [`FEEDBACK_EVALUATION.md`](FEEDBACK_EVALUATION.md) §3、[`FEEDBACK_NOTES.md`](FEEDBACK_NOTES.md) |
| 預估工時 | 約 20 h（含基準線與完成報告），是估計值不是量測值 |

---

## 0. 結論先講

這五項放在同一批做是合理的：它們都在改玩家「怎麼進出關卡、畫面上看到什麼」，而且大部分只動 `src/main.cpp` 的 HUD 與場景切換區，不碰物理與計分數值。但動工前有三件事要先知道。

第一，評估報告對 B4 的現況寫錯了。暫停畫面其實已經有「放棄並回主選單」，真正缺的是「重新開始」，以及玩家根本不知道可以按 Esc（HUD 只寫 `[H] 說明`）。所以 B4 比預估輕，重點從「新增退出」變成「讓玩家找得到、加上重新開始」。

第二，**新增的中文字如果不在字集裡，會顯示成方塊**。遊戲執行時的字型只收 `game_config.json`、`leaderboard.json`、`ui_charset.txt` 三個來源的字，程式碼裡寫死的字串不算。我實測「重」「新」都不在字集裡，所以 B4 的「重新開始」按鈕不處理就會破字。五項都要過同一道字集檢查（附錄 A）。

第三，五項都要改 `main.cpp` 的 HUD 繪製區與更新區，所以必須**單一視窗、依序執行**，不能分給多個視窗平行做，否則一定撞檔。

| 順序 | 項目 | 要做的事 | 估計 | 主要風險 |
|:-:|---|---|:-:|---|
| 1 | C1 | loading 畫面移除倒數，改按 Space 開始，Esc 返回選關 | 1 h | 動畫與倒數共用同一個計時器，要拆開 |
| 2 | B4 | 暫停選單加「重新開始」，HUD 提示 Esc | 3 h | 重新開始不能寫入排行榜 |
| 3 | C4 | 教學每步完成後先顯示完成，再出現下一步；去除重複提示 | 3.5 h | 步驟物件的生成時機要跟著延後 |
| 4 | C5 | 教學中 HUD 元件隨步驟逐一出現 | 5 h | 最大的一項，只做簡化版 |
| 5 | B1 | 加扣分浮動跳字與分數面板彈跳 | 6 h | 不可對每幀的距離分數觸發 |

---

## 1. 評估報告與程式現況不一致的地方

評估報告有幾處現況與程式不符，下面是我這次逐項對照程式碼後要更正的部分。評估報告原文暫不改，等完成報告時再一併更正對應的欄位。

| 項目 | 評估報告寫的 | 程式實際 | 對計畫的影響 |
|---|---|---|---|
| B4 | 「沒有回主選單、重新開始的選項」 | 暫停畫面已有「繼續遊戲」與「放棄並回主選單」（`drawHelpOverlay`，`main.cpp:359`，按鈕在 :415-424）。缺的只有重新開始。HUD 左上寫的是 `[H] 說明`（:1439），沒提 Esc | 工作量降低，重點改成可發現性與重新開始 |
| C1 | 「移除倒數與自動發車，約 1 h」 | `transitionTimer` 一個變數同時管倒數（:707）與滑入動畫（:1261 的 `animT`），三個入口各自設初值：選關點擊 :1254（3.0）、再挑戰一次 :1569（2.5）、挑戰下一關 :1575（3.0） | 不能只刪倒數，要拆出獨立的動畫計時器 |
| C4 | 「待確認畫面上是否同時殘留多則提示」 | 已確認會重複。橫幅每次只顯示當前一步，但步驟完成時 toast 先把下一步的操作講一遍（:754、:793），第 3、4 步車頭上方還有一則同樣內容的提示（:1455-1473）。最後一步的文字說「按 [Esc] 開始正式關卡」或「返回主選單」，但 Esc 實際只是開暫停（:722） | C4 要做的是去重與修正錯誤文字，不是新增提示 |
| C5 | 「HUD 沒有顯示旗標」 | 正確。HUD 有五組獨立繪製的元件（見 §4.4），沒有任何顯示條件，只有追捕雷達本來就要校警出現才畫 | 照評估報告建議做簡化版 |
| B1 | 「加分只用 `pushToast`」 | 大致正確，另有兩個細節。無敵狀態撞飛障礙的 toast 寫「+400」，但程式沒有加分（:982 附近）。一般模式撞到軟障礙扣 500，但 `resolveSoftImpact` 把分數夾在 0 以上，實際扣的可能小於 500 | 要用「前後分數差」當顯示值，「+400」要二選一處理（見 §6 決定 4） |

---

## 2. 執行規則（五項共用）

1. **先讀 `OPUS.md` 的「驗證」與「除錯與升級」兩節**，非 Opus 的執行者同樣適用。要寫「完成」之前，每個宣稱都要附同一輪真實輸出的引用，格式是 `Verified: <指令> -> <結果行>`；沒跑的寫 `UNVERIFIED — to confirm, run: <指令>`。
2. **依序執行、單一視窗**：C1 → B4 → C4 → C5 → B1。B1 排最後，是因為分數面板的出現時機（C5）與它的彈跳動畫要一起設計。
3. **定位用符號名，行號只當參考**。每項改完行號就會漂移，所以本文同時給函式、變數或註解名稱。
4. **每項的完成門檻**：建置通過、`ctest` 通過、字集檢查 0 缺字、該項驗收條目逐條有證據。編譯通過只是第 0 關，不算完成。
5. **字集檢查**：每項改完都跑附錄 A 的腳本。有缺字就把缺的字補進 `assets/fonts/ui_charset.txt`，再重跑到 0 為止。
6. **不自行 commit**。建議一項一個 commit，訊息沿用 repo 慣例（`feat:`、`fix:`、`docs:` 加繁中說明），由使用者決定何時 commit。
7. **不動的東西**：計分數值、物理參數、關卡設定。那是回饋的 A 系列，不在這一批。
8. **完成報告**寫成 `docs/FEEDBACK_STAGE1_REPORT.md`（只寫 md），每個交付項標 `VERIFIED`、`EDITED-UNVERIFIED` 或 `NOT-DONE`，附指令或關鍵數值。測試數量變了就要同步更新 `README.md` 第 13 行的「16 項」。

---

## 3. Step 0：基準線（動工前先做）

1. `git status --short` 應無輸出，`git log -1 --format=%h` 應是 `0cf0cc8`。
2. 建置與測試（PowerShell，在專案根目錄）：
   ```powershell
   cmake --preset debug
   cmake --build --preset debug
   ctest --preset debug
   ```
   **實測結果（2026-11-30）**：16 個測試全過（`[doctest] test cases: 16 | 16 passed | 0 failed`）。這台機器的 cmake 是 Strawberry Perl 附的 3.29.2，產生器是 Ninja，編譯器是 Strawberry 的 GCC 13.2.0，所以執行檔在 `build/debug/GrandTaipeiAuto.exe` 與 `build/debug/gta_tests.exe`，不是 README 寫的 MSVC 路徑 `build/debug/Debug/...`。第一次建置要下載依賴，約 100 秒設定加數分鐘編譯。

   **執行環境的坑**：在 Git Bash 裡直接跑 `ctest` 或 `gta_tests.exe` 會失敗，結束碼 `0xc0000139`（找不到 DLL 進入點）。原因是 Git Bash 的 `/mingw64/bin/libstdc++-6.dll` 排在 PATH 前面，蓋掉了 Strawberry GCC 用的那份。解法是執行前把 Strawberry 的 bin 放到 PATH 最前面：Git Bash 用 `export PATH="/c/ProgramData/Strawberry/c/bin:$PATH"`，PowerShell 用 `$env:PATH = "C:\ProgramData\Strawberry\c\bin;" + $env:PATH`。遊戲本體（`capture_game.ps1` 啟動的程式）同理。
3. 字集基準：我已跑過附錄 A 的腳本，結果是 `have 496 need 419 missing 0`、結束碼 0，也就是現況 0 缺字（含 `•`、方向箭頭等非中文符號）。這是之後的對照線。
4. 建立 `tools/check_charset.py`（內容就是附錄 A 的腳本，決定 6a），之後所有字集檢查都用 `uv run python -I tools/check_charset.py .`。
5. 基準截圖，存進被 `.gitignore` 忽略的 `build/verify/before/`（`<exe>` 換成第 2 步確認的路徑）：
   ```powershell
   pwsh -File tools/capture_game.ps1 -Exe <exe> -OutDir build/verify/before -Steps "wait:3;shot:title;key:T;wait:2;shot:tutorial1;key:ESC;wait:0.5;shot:pause"
   ```

---

## 4. 逐項計畫

### 4.1 C1：loading 畫面改按鍵繼續（約 1 h）

**現況**：loading 畫面已經有「立即發車 [Space]」按鈕（:1283），Space 與 Enter 也能提前發車（:708）。要拿掉的是 3 秒倒數自動發車（:707-708 的 `transitionTimer <= 0.0f`）與倒數文字（:1281）。

**改法**
1. 新增 `float loadingElapsed`，在三個入口（:1254、:1569、:1575）歸零，取代 `transitionTimer` 的初始化。
2. update 階段（:706 起）每幀 `loadingElapsed += rawDt`；發車條件只留 Space 或 Enter，不再有時間條件。
3. 繪製階段（:1261）改成 `animT = easeOutCubic(clamp(loadingElapsed / 3.0f, 0, 1))`。除以 3 是為了讓滑入動畫和現在從 3.0 進入時完全一樣；再挑戰一次（原本 2.5）之後也會一致。
4. 把倒數文字換成閃爍提示「按 [Space] 開始」（用 `GetTime()` 做亮度脈動即可），按鈕文字改成「出發 [Space]」。
5. 新增 Esc 返回選關（`scene = AppScene::MapSelect`），並在畫面上加小字提示「[Esc] 返回選關」。**這個判斷要寫在 update 階段（:706 這個分支裡），不要寫在繪製階段**，原因見附錄 B。
6. 刪掉不再使用的 `transitionTimer` 變數（:541）。

**驗收**
- 從選關進入 loading 畫面後，等 10 秒仍停留在 loading 畫面，沒有自動發車。
- 按 Space 或 Enter 會進入關卡；按 Esc 回到選關畫面。
- 三個入口（選關點擊、再挑戰一次、挑戰下一關）的滑入動畫看起來一致。
- 「按 [Space] 開始」「返回選關」用到的字全部在字集內（附錄 A 為 0 缺字）。

**驗證方式**：純畫面行為，沒有可用的無頭測試，用截圖證明（座標是 1280x720 遊戲座標，依 UI 推算，執行者需自己確認有點到）：
```powershell
pwsh -File tools/capture_game.ps1 -Exe <exe> -OutDir build/verify/c1 -Steps "wait:3;click:990,228;wait:1;key:ENTER;wait:1;click:200,330;wait:1;shot:load_1s;wait:9;shot:load_10s;key:ESC;wait:1;shot:back_to_select"
```
`load_1s` 與 `load_10s` 兩張都應是 loading 畫面，`back_to_select` 應是選關畫面。

---

### 4.2 B4：退出關卡方式不明確（約 3 h）

**現況**：遊玩中按 Esc 或 H 會切換 `isPausedHelp`（:720-723），暫停時畫 `drawHelpOverlay(..., true, ...)`（:1525-1535），裡面已有兩顆按鈕：「繼續遊戲」與「放棄並回主選單」（:415-424）。放棄會設 `tutorial.active = false` 並回 `TitleMenu`。**缺的是重新開始，以及玩家不知道 Esc 能暫停**：HUD 左上第二行寫 `[H] 說明`（:1439）。

**改法**
1. `drawHelpOverlay` 增加一個輸出參數 `bool& outRestart`（只在 `isInGamePause` 時有效）。主選單說明頁那個呼叫點（:1155）傳一個用不到的暫存變數即可。
2. 暫停時的按鈕改成三顆：「繼續遊戲 [H / Esc]」「重新開始」「放棄並回選關」（決定 3b：放棄後回選關畫面 `MapSelect`，教學模式也一樣，先把 `tutorial.active` 設回 false），在原本 `panel.y + panel.height - 76` 這一列重新排版（目前兩顆是 x 偏移 32 與 314，寬 260 與 220，改成 32、314、554 左右即可）。
3. 不要在繪製階段直接改場景。新增 `bool pendingRestart = false`，按下重新開始只設旗標；在主迴圈的 update 階段開頭（場景更新分支之前）處理：`if (pendingRestart) { pendingRestart = false; startStageRun(tutorial.active); }`。`tutorial.active` 在暫停期間不變，所以教學模式會回教學第一步，一般關卡會重開同一關。
4. 重新開始**直接開局，不經 loading 畫面**，也**不呼叫 `beginEndingSequence`**，所以不會寫入排行榜、不會解鎖下一關。
5. 在畫面左下角新增常駐小字提示「[Esc] 暫停」（約 `{16, H-22}`，字級 16、灰色），只在 `scene == Playing && !isPausedHelp` 時畫。**這個提示不屬於 C5 的任何隱藏群組**。原本想改左上狀態欄第二行的 `[H] 說明`（:1439），但 C5 會在教學第 1、2 步把狀態欄藏起來，最需要知道怎麼離開的新手反而看不到，所以狀態欄那行不動，H 鍵功能也不變。
6. 「重新開始」的「重」「新」要補進 `ui_charset.txt`（附錄 A 會抓到）。

**驗收**
- 遊玩中按 Esc 會看到三顆按鈕；畫面左下角一直有「[Esc] 暫停」，包含教學第 1 步（此時狀態欄還沒出現）。
- 一般關卡：行駛一段後暫停並重新開始，距離、HP、護盾、連擊都回到初始值，仍是同一關同一模式。
- 教學模式：完成第 1 步後暫停並重新開始，回到「教學 1/4」。
- 一般關卡重新開始前後，`assets/config/leaderboard.json` 的內容不變（該檔被 `.gitignore` 忽略，是執行期資料；比對指令見下）。
- 放棄並回選關後，畫面是選關頁，再進任何關卡都正常。

**驗證方式**

排行榜比對必須用**一般關卡**。教學模式本來就不會寫排行榜（`beginEndingSequence` 在 `tutorial.active` 時跳過寫入），拿教學跑比對的話，重新開始有沒有寫壞都會得到相同雜湊，等於沒有驗證。
```powershell
$before = (Get-FileHash assets/config/leaderboard.json).Hash
pwsh -File tools/capture_game.ps1 -Exe <exe> -OutDir build/verify/b4 -Steps "wait:3;click:990,228;wait:1;key:ENTER;wait:1;click:200,330;wait:1;key:SPACE;wait:2;hold:UP,3;shot:before_restart;key:ESC;wait:0.5;shot:pause;click:514,626;wait:1;shot:after_restart"
$after = (Get-FileHash assets/config/leaderboard.json).Hash
$before -eq $after
```
最後一行應輸出 `True`。比對前先看 `before_restart` 截圖，確認當時還在遊玩中；如果已經撞毀結算，結算本身會寫排行榜，這次比對就無效，要重跑。教學模式的「回到 1/4」另外用截圖確認：
```powershell
pwsh -File tools/capture_game.ps1 -Exe <exe> -OutDir build/verify/b4t -Steps "wait:3;key:T;wait:3;hold:LEFT,0.4;hold:RIGHT,0.4;wait:2;shot:tutorial_step2;key:ESC;wait:0.5;click:514,626;wait:1;shot:tutorial_restart"
```
`tutorial_step2` 應顯示「教學 2/4」，`tutorial_restart` 應回到「教學 1/4」。`514,626` 是新版「重新開始」按鈕中心的推算座標，按鈕位置調整後要同步修正。引擎聲與警笛在暫停時應停止、重新開始後恢復，這需要人耳確認，列為人工驗證項目，不能寫成已驗證。

---

### 4.3 C4：每完成一步才出現下一步提示（約 3.5 h）

**現況**：教學是 `TutorialSystem.hpp` 的步驟狀態機，橫幅一次只顯示當前一步，這部分本來就符合「畫面簡潔」。問題在重複與突兀：步驟一完成，toast 立刻講下一步要做什麼（:754、:793），橫幅同一幀就換成下一步，等於同時出現兩次；第 3 步（大聲公）與第 4 步（紅燈）另外還有車頭上方的情境提示（:1455-1473）講同一句話；最後一步與完成 toast 的 Esc 說明是錯的（見 §1）。

**改法**
1. `TutorialState` 新增 `float clearSec`（剩餘的「完成」顯示秒數）與 `TutorialStep clearedStep`。`advanceTutorialStep` 在切換時記下被完成的那一步並把 `clearSec` 設成常數 `kTutorialClearSec`（建議 1.2 秒）；`resetTutorial` 把它歸零。
2. 新增純邏輯函式 `tickTutorial(TutorialState&, float dt)`：累加 `stepTimer`、把 `clearSec` 往 0 減且不會變負。主迴圈裡原本的 `tutorial.stepTimer += fdt`（:751）換成它，這樣可以無頭測試。
3. 橫幅（`// Tutorial Mission Banner`，:1475）：`clearSec > 0` 時只顯示一行綠色「教學 n/4 完成！」（C5 做完後這裡會多一行「新增：某某」），`clearSec` 歸零後才顯示下一步的標題與說明。**不要用 ✓ 這類符號**：它不在目前字集內，而且 NotoSansTC 不一定有這個字形，用純文字最保險。
4. 步驟物件的生成（:756-770，第 3 步的追捕校警、第 4 步的紅燈斑馬線）要多加條件 `tutorial.clearSec <= 0.0f`，避免校警先出現、提示卻還沒出現。
5. 刪掉教學完成時的 toast：:669、:754、:793、:1042 這幾則，其中 :754 與 :793 還順便預告下一步的操作，是重複的主因；完成改由橫幅表示。完成時的音效（`audio.playPowerup()`）保留。
6. 車頭上方的情境提示整塊（`// Contextual Action Prompts`，:1455）加上 `!tutorial.active` 條件。正式關卡不受影響。
7. 修正最後一步的文字：`getTutorialPrompt` 的 `FreePractice` 說明改成「可繼續自由練習，或按 [Esc] 開啟暫停選單離開」；教學專用橫幅上原本的「前往正式選關 >>」按鈕（:1485）保留。
8. 說明文字本身不縮短，那是 C8 的工作，這裡只修錯誤與重複。

**驗收**
- 完成任一步後，畫面先出現 1.2 秒的綠色完成橫幅，之後才換成下一步說明；這段時間沒有 toast 重複同一句話。
- 第 3 步的校警與第 4 步的斑馬線，在「完成」橫幅結束之後才出現。
- 教學模式裡車頭上方不再出現第二則同樣的提示；正式關卡的追捕提示仍在。
- 文字裡不再有「按 [Esc] 開始正式關卡／返回主選單」的說法。
- 既有的 `testFourStepInteractiveTutorial` 仍通過（步驟推進的判定沒有改）。

**測試**（`tests/test_core_sim.cpp` 新增一個 `TEST_CASE`）：`advanceTutorialStep` 後 `clearSec == kTutorialClearSec` 且 `clearedStep` 是被完成的那一步；`tickTutorial` 連續呼叫後 `clearSec` 降到 0 且不為負；`resetTutorial` 後 `clearSec == 0`。

---

### 4.4 C5：HUD 的每個格子介紹後才出現（約 5 h，簡化版）

**現況**：HUD 都直接畫在主迴圈裡，沒有任何顯示條件。共五組：

| 群組 | 位置（@`0cf0cc8`） | 範圍（遊戲座標） |
|---|---|---|
| 狀態欄（HP、護盾、大聲公數、模式與 ID） | `// HUD Top-Left` :1431 | `{16, 14, 368, 122}` |
| GPS 小地圖 | `drawTopGpsMinimap` :247（呼叫 :1445） | 函式內部算，約 `{W/2-145, 14, 290, 96}` |
| 追捕雷達與後視鏡 | `drawPursuitRadarAndMirror` :304（呼叫 :1446） | 本來就只在校警出現時才畫 |
| 分數與罰單 | `// HUD Top-Right` :1448 | `{W-310, 14, 294, 92}` |
| 速度表 | `// Bottom-Right Speedometer` :1492 | `{W-196, H-148, 180, 132}` |

教學橫幅、toast、車輛與道路一律保持顯示。B4 新增的左下角「[Esc] 暫停」提示也一律顯示，不受 C5 管轄，不要把它併進任何一個隱藏群組。

**做法（簡化版，沿用現有 4 個教學步驟）**：只有教學模式會隱藏 HUD，正式關卡一律全部顯示。可見性邏輯放在 `TutorialSystem.hpp` 當純函式，這樣能無頭測試，而且 B4 的重新開始呼叫 `resetTutorial` 之後會自動回到第一步的可見狀態。

```cpp
struct HudVisibility { bool statusPanel, gps, pursuitRadar, speedometer, scorePanel; };
HudVisibility hudVisibilityForStep(TutorialStep step);   // 單一步驟的可見集合
HudVisibility hudVisibilityFor(const TutorialState& t);  // 教學未啟用時全部 true
```

解鎖對應如下（已依 §6 決定 1 調整：「加速」與「看分數」併入第一步，不增加步驟數）：

| 教學步驟 | 本步驟新增的 HUD | 理由 |
|---|---|---|
| 1/4 加速與換道 | 速度表、分數與罰單 | 第一步的橫幅一併介紹 [W] 加速、右下速度表、右上分數。**完成條件不變**，仍是左右各換道一次，不另外檢查速度，所以 `testFourStepInteractiveTutorial` 不用改判定 |
| 2/4 飄移 | GPS 小地圖 | 剛學完換道，GPS 顯示四條車道與前方障礙 |
| 3/4 大聲公 | 狀態欄、追捕雷達與後視鏡 | 這一步才會用到大聲公數量與看校警位置 |
| 4/4 紅燈 | 無新增 | 速度表第一步就已出現 |
| 教學完成 | 無新增 | HUD 已全部到齊；分數規則本身留給 Stage 2 |

第一步沒有「上一步完成」橫幅可以掛介紹文字，所以它的介紹直接寫在步驟橫幅裡：`LaneSwitch` 的標題改成「加速與換道」，說明改成「按住 [W] 加速（看右下速度表），再用 [A] [D] 切換車道；右上是分數」，長度不超過現有其他步驟的說明。分數在教學中不會增加（距離分數在教學模式關閉），所以這裡只是讓玩家認識這個欄位，不教計分。

**改法**
1. 實作上面兩個純函式，另加 `hudNewlyUnlocked(const TutorialState&)`（「本步驟可見、上一步不可見」的集合），給高亮用。
2. `main.cpp` 的五組 HUD 繪製各自加 `if (hud.xxx)`；GPS 的範圍抽成一個 `gpsRect(W)` 函式，讓繪製與高亮共用，不要複製數字。
3. 新解鎖的元件（追捕雷達除外，它不一定在畫面上）畫一圈金色脈動外框，持續約 1.5 秒（用 `tutorial.stepTimer` 判斷），讓玩家知道「這是新出現的」。
4. 介紹文字放在 C4 的「完成」橫幅上：第二行寫「新增：右下速度表」這類短句，每一步的文案是一個字串，寫在 `TutorialSystem.hpp` 旁邊，文案要簡短。

**驗收**
- 進教學模式第一步時，畫面只有道路、車、教學橫幅，沒有左上、右上、右下、上方 GPS。
- 依序完成各步驟，元件照上表出現，新出現的元件有金框。
- 正式關卡所有 HUD 都在，和現在一樣。
- 暫停後重新開始教學，HUD 回到第一步的狀態。

**測試**（新增一個 `TEST_CASE`）：教學未啟用時五項全為 true；第 1 步全為 false；各步驟的集合與上表一致；五個元件各自只會「新解鎖」一次（用 `hudNewlyUnlocked` 逐步累加，總和恰為五項且無重複）。

**決定 1 的處理**：不新增獨立的「加速」「看分數」步驟，而是併入第一步（見上表），教學維持 4 步，`教學 n/4` 的文字與既有測試都不用改。

---

### 4.5 B1：積分增加通知不明顯（約 6 h）

**現況**：加分只靠 `pushToast` 的文字（擦彈是 :977），位置固定在左下，很容易漏看。右上的 `SCORE: %d`（:1451）沒有任何變化效果。

**哪些事件要顯示**：只對「一次性的加扣分事件」，絕對不能對每幀累積的距離分數（:782）觸發，否則分數面板會一直彈。

| 事件 | 位置（@`0cf0cc8`） | 顯示值 |
|---|---|---|
| 擦彈 | `Graze` 分支 :973 | `+pts` |
| 甩開追捕的逃脫獎勵 | :851 | `+800` |
| 紅燈停讓獎勵（僅一般模式） | :1044 | `+1000` |
| 惡棍模式撞飛賞金 | `resolveSoftImpact` 之後，Villain 分支（:1006 附近） | `+imp.scoreDelta` |
| 一般模式撞到軟障礙扣分 | 同一處 else 分支（:1008 附近） | 用「呼叫前後的分數差」，因為分數被夾在 0 以上 |

**改法**
1. 新增 `src/render/ScorePopup.hpp`，**不引入 raylib**（仿 `BackgroundLayout.hpp`，測試端能直接 include）：
   ```cpp
   struct ScorePopup { float x, y; int delta; float ttl, maxTtl; int stackIdx; };
   void pushScorePopup(std::vector<ScorePopup>&, float x, float y, int delta);
   void stepScorePopups(std::vector<ScorePopup>&, float dt);
   float scorePopupRise(const ScorePopup&);   // 0..1，用於上飄與淡出
   ```
   0.25 秒內連續產生的跳字用 `stackIdx` 錯開高度，避免疊在一起。不要把它塞進 `Particle`，兩者欄位差太多。
2. `main.cpp` 新增 `std::vector<ScorePopup> scorePopups` 與 `float scoreBounceSec`，再用一個小 lambda `onScoreEvent(int delta)`：在玩家車頭位置（沿用擦彈特效的 `roadGeo.projectWithLUT(car.laneX, 1.15f, ...)`，可直接用 `frameCurveLUT` 免得每次重建）加一則跳字，並把 `scoreBounceSec` 設成 0.28。五個事件點各自呼叫一次。
3. 更新放在固定步長迴圈裡、緊接著 `particles.update(fdt)`（:1108），暫停時自然會停；繪製放在 `EndMode2D()` 之後（:1415 之後），這樣畫面震動時文字不會跟著抖。
4. 外觀：加分顯示金色 `+N`，扣分顯示紅色 `-N`，字級約 30，先畫一層黑色偏移做描邊增加可讀性，上飄約 70 像素、約 1 秒、最後 0.3 秒淡出。
5. 分數面板（:1451）在 `scoreBounceSec > 0` 時放大到最多 1.35 倍並閃白，之後回到金色；扣分時閃紅。
6. 擦彈的 toast（:977）可以拿掉，改由跳字承載；toast 留給規則訊息（見 §6 決定 5）。
7. 為了讓外觀能重現驗證，在 F1 調參面板（`DebugPanel`）加兩顆測試按鈕「測試 +450」「測試 -500」，只在 Debug 面板出現，不影響正式畫面。這需要在 `M1DebugState` 加兩個旗標，由主迴圈讀取後呼叫 `onScoreEvent`。
8. 無敵撞飛的 toast 把「+400」刪掉，改成「無敵鳴笛撞飛障礙！」，不改計分（決定 4a）。計分規則與程式的同步另開 Stage 2 處理。

**驗收**
- 擦彈、逃脫、紅燈停讓、惡棍賞金、一般模式扣分五種情況都會出現跳字，分數面板同步彈跳。
- 連續擦彈時跳字不互相重疊。
- 連續行駛 5 秒且沒有任何接觸事件時，沒有跳字、面板也沒有彈跳（證明沒有被距離分數誤觸發）。
- 一般模式在分數很低時被扣分，跳字顯示的是實際被扣的數字，不是固定的 500。
- 暫停時跳字凍結。

**測試**（新增一個 `TEST_CASE`）：`pushScorePopup` 後 `stepScorePopups` 到 `maxTtl` 之後清空；0.25 秒內連推兩則，第二則的 `stackIdx` 為 1；`delta < 0` 可被辨識為扣分；`scorePopupRise` 在 `ttl == maxTtl` 時為 0、`ttl == 0` 時為 1。外觀用 F1 面板的測試按鈕搭配截圖：
```powershell
pwsh -File tools/capture_game.ps1 -Exe <exe> -OutDir build/verify/b1 -Steps "wait:3;key:T;wait:3;key:F1;wait:0.5;shot:panel"
```
測試按鈕的點擊座標要等實作完成才知道，執行者補上；拍不到就在完成報告標 `UNVERIFIED` 並附人工試玩的確認方法。

---

## 5. 相依與衝突

```
C1 ─► B4        （都動場景切換與 Esc 處理，先做 C1 讓 Esc 規則一致）
C4 ─► C5        （C5 的「新增：某某」文案放在 C4 的完成橫幅上）
C5 ─► B1        （分數面板何時出現由 C5 決定，B1 在它上面加彈跳）
B4 ─► C4        （C4 的最後一步文字要提到暫停選單，B4 先讓它真的存在）
```

`src/main.cpp` 的 HUD 繪製區（:1431-1503）會被 B4（提示文字）、C4（橫幅與情境提示）、C5（顯示旗標）、B1（分數面板）四項各改一次，這是要求依序執行的主因。`TutorialSystem.hpp` 只有 C4 與 C5 會改，`ScorePopup.hpp` 是 B1 新增的檔案，`tests/test_core_sim.cpp` 會新增三個 `TEST_CASE`（C4、C5、B1 各一個），測試總數從 16 變 19，要同步更新 README。`CMakeLists.txt` 不需要動，因為都是 header-only 檔案，測試端用 include 就能看到。

B4 與 C5 之間有一個要刻意避開的衝突：B4 的 Esc 提示放在畫面左下角，而不是左上的狀態欄，因為 C5 會在教學前兩步把狀態欄藏起來，最需要知道怎麼離開的新手反而看不到。C5 實作時請確認左下角提示沒有被誤藏。

之後如果做 C6（說明角色對話），它會取代橫幅式的教學提示，但 C4 的步驟與「完成」計時、C5 的 HUD 旗標都在 sim 層，不受影響，只有橫幅的繪製要換掉。

---

## 6. 決定紀錄（2026-11-30）

七個待決定事項的回覆如下。標「暫用預設」的三項，是你說先做出來看過再決定，所以先照原本建議的選項實作，並盡量讓它之後好改。

| # | 事項 | 決定 | 對計畫的影響 |
|:-:|---|---|---|
| 1 | C5 教學步驟 | 「加速」與「看分數」併入第一步，不增加步驟 | 教學維持 4 步；第一步同時出現速度表與分數欄（§4.4 表已更新） |
| 2 | 暫停選單形式 | 暫用預設 a：維持同一頁，只加重新開始 | 做出來後再看要不要改成獨立小選單（約 +2 h） |
| 3 | 放棄後回哪 | b：回選關畫面 | 按鈕文字改「放棄並回選關」，教學模式也回選關 |
| 4 | 無敵撞飛「+400」 | a：刪文字不動計分，另開 Stage 2 處理計分規則與程式同步 | 見 §7 的 Stage 2 |
| 5 | 擦彈 toast | 暫用預設 a：拿掉，由跳字承載 | 做出來後再看，要恢復只需把那一行 `pushToast` 加回去 |
| 6 | 字集檢查腳本 | a：放進 `tools/check_charset.py` | 在 Step 0 建立，之後檢查都用這個檔 |
| 7 | Enter 雙觸發疑點 | 暫用預設 a：先實機確認，成立再另開小 commit | 本批不修，只在 Step 0 順手截圖確認 |

---

## 7. 不在這一批的事

A 系列手感（Hitbox、Shift、加速度、撞擊減速）、B2 透視、B3 鏡像、B5 畫風、C2 loading 內容、C3 隨機 ID、C6 說明角色、C7 積分說明、C8 精簡文字，以及 R1 生成密度，都不在這一批。有兩處日後會回頭再碰：C7 會重新定義計分文案（會用到 B1 的跳字顯示值），C8 會統一縮短 C4、C5 寫下的說明文字。

**Stage 2（尚未規劃，先記下範圍）**：計分規則與程式碼的同步。包含無敵撞飛是否加分、一般模式扣分被夾在 0 的行為要不要明講、各種加分事件的數值整理、結算畫面的分項明細（C7）。B1 的跳字只顯示「實際發生的分數變化」，不決定規則，所以不用等 Stage 2。

---

## 附錄 A：字集檢查腳本

做法：蒐集 `src/**/*.cpp`、`src/**/*.hpp` 裡所有雙引號字串中的非 ASCII 字元（中文、全形標點、符號都算），比對遊戲執行時實際載入的三個來源（`game_config.json`、`leaderboard.json`、`ui_charset.txt`）。只掃字串，不掃註解。

```python
import re, sys, pathlib

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")

def cjk(s):
    return {c for c in s if ord(c) > 0x7F}

have = set()
for p in ["assets/config/game_config.json", "assets/config/leaderboard.json", "assets/fonts/ui_charset.txt"]:
    f = root / p
    if f.exists():
        have |= cjk(f.read_text(encoding="utf-8"))

need = set()
for f in list(root.glob("src/**/*.cpp")) + list(root.glob("src/**/*.hpp")):
    for line in f.read_text(encoding="utf-8").splitlines():
        cut = line.index("//") if "//" in line else len(line)
        for m in re.finditer(r'"([^"\n]*)"', line[:cut]):
            need |= cjk(m.group(1))

miss = sorted(need - have)
print("have", len(have), "need", len(need), "missing", len(miss))
print("".join(miss))
sys.exit(1 if miss else 0)
```

執行（在專案根目錄，用 Workspace 的 uv 環境）：`uv run python -I check_charset.py .`，結束碼 0 表示沒有缺字。這個版本有兩個限制：一是以第一個 `//` 當註解起點，所以含 `//` 的字串（例如網址）會被截斷，目前程式裡沒有這種中文字串；二是它只能保證「這個字有被要求載入」，不能保證 `NotoSansTC-Bold.otf` 本身有這個字形。新增的字如果是一般中文，字型一定有；如果是符號（例如 ✓、★），要看截圖確認有沒有顯示成方塊，能用純文字就不要用符號。

## 附錄 B：Enter 被同一幀重複處理（已實機確認）

標題畫面的「開始遊戲」判斷在繪製階段（:1137 附近，`... || IsKeyPressed(KEY_ENTER)`），成立時把 `scene` 設成 `IdInput`。同一幀稍後 ImGui 區塊（:1583 起）看到 `scene == IdInput`，它的「確認」判斷也含 `IsKeyPressed(KEY_ENTER)`（:1590），而 `IsKeyPressed` 在整幀內都是 true，所以可能直接跳到 `MapSelect`，使用者根本看不到輸入 ID 的視窗。這是我讀程式碼推出來的，**UNVERIFIED**。確認方法：

```powershell
pwsh -File tools/capture_game.ps1 -Exe <exe> -OutDir build/verify/enter -Steps "wait:3;key:ENTER;wait:1;shot:after_enter"
```
**確認結果（2026-11-30）**：截圖 `build/verify/before/after_enter.png` 顯示在標題畫面按一次 Enter 後直接進入「選擇關卡與駕駛模式」，沒有出現輸入 ID 的視窗，疑點成立。依決定 7a，本批不修，之後另開小 commit。C1 與 B4 新增的按鍵判斷都放在 update 階段，就是為了不重蹈這個寫法。
