# Stage 1 完成報告：B4、C1、C4、C5、B1

| 項目 | 內容 |
|---|---|
| 日期 | 2026-11-30 |
| 分支 | `feat/feedback-stage1`（從 `main` 的 `0cf0cc8` 分出；沒有 merge、沒有 push） |
| 對應計畫 | [`FEEDBACK_STAGE1_PLAN.md`](FEEDBACK_STAGE1_PLAN.md) |
| 名詞 | 「Stage 1」指第一批實作，和遊戲裡的關卡一無關 |

---

## 0. 結論先講

五項都做完並各自 commit，建置通過，單元測試從 16 個增加到 19 個全過，字集與字型檢查 0 缺字。畫面行為我用 `tools/capture_game.ps1` 實際啟動遊戲、送出按鍵與滑鼠並截圖確認，截圖已放進 `screenshots/stage1_*.png`。**沒有驗證到的部分我逐項列在 §1，並附確認方法**，主要是需要同時按 Shift 加 A/D 才能走到的教學第 3、4 步，以及必須真的遊玩才會觸發的加扣分事件。

過程中有三個計畫外的發現，其中第一個需要你決定：

1. （已處理，見 §6）**專案內附的字型原本是約三千字的子集**，「重」「新」「欄」「表」「雷」等字不在裡面，字集檔補了也不會顯示（畫面上字會直接消失）。我已把檢查工具擴充成同時檢查字型檔，並改用字型有的說法，但之後 B、C 系列要寫大量文案，這個限制會一再出現（§3.1）。
2. 計畫附錄 B 的 **Enter 疑點成立**：標題畫面按一次 Enter 會直接跳到選關畫面，跳過輸入 ID 的視窗。依你的決定 7a，本批沒有修。
3. 這台機器的建置環境和 README 寫的不同，且在 Git Bash 裡直接跑測試會因 DLL 衝突失敗（§3.3）。

---

## 1. 逐項結果

狀態標示沿用 OPUS.md：`VERIFIED` 已驗證，`EDITED-UNVERIFIED` 已改但未驗證，`NOT-DONE` 沒做。

### 1.1 C1：loading 畫面改按鍵繼續（`c1e86cc`）

| 內容 | 狀態 | 證據或確認方法 |
|---|---|---|
| 停在 loading 畫面不會自動發車 | VERIFIED | `build/verify/c1/load_10s.png`（進入後等 10 秒仍是 loading 畫面，提示「按 [Space] 開始」），副本 `screenshots/stage1_c1_loading_10s.png` |
| Esc 回選關 | VERIFIED | `back_to_select.png` 是選關畫面 |
| Space 發車進入遊戲 | VERIFIED | `play.png` 是遊戲畫面 |
| 「返回選關」按鈕、「出發」按鈕的外觀與文字 | VERIFIED | 同 `load_10s.png` |
| 「再挑戰一次」「挑戰下一關」兩個入口的滑入動畫與第一個入口一致 | EDITED-UNVERIFIED | 程式上三個入口都改成 `loadingElapsed = 0.0f`，但我沒有實際走到結算畫面。確認方法：玩到結算後點「再挑戰一次」，看 loading 畫面的立繪是否從左側滑入 |

### 1.2 B4：退出關卡方式不明確（`d3c9ce5`）

| 內容 | 狀態 | 證據或確認方法 |
|---|---|---|
| 暫停選單三顆按鈕、按鈕文字正常顯示 | VERIFIED | `build/verify/b4/pause.png`（當時第二顆叫「從頭開始」），副本 `screenshots/stage1_b4_pause.png`。換字型後改回「重新開始」，見 §6 |
| 一般關卡從頭開始：距離、分數、罰單回到初始值 | VERIFIED | 重開前 `GPS 137 / 450 m`、`SCORE: 1419`；`after_restart.png` 為 `GPS (20 / 450 m)`、`SCORE: 1000`、`罰單：0 張` |
| 從頭開始不寫排行榜 | VERIFIED | 一般關卡流程前後比對 `assets/config/leaderboard.json`，輸出 `leaderboard hash equal: True` |
| 教學模式從頭開始回到「教學 1/4」 | VERIFIED | `b4t/tutorial_step2.png` 為「教學 2/4」，`tutorial_restart.png` 回到「教學 1/4」，副本 `screenshots/stage1_b4_tutorial_restart.png` |
| 左下角常駐「[Esc] 暫停」，包含教學第 1 步 | VERIFIED | 以上截圖左下角都有 |
| 「放棄並回選關」按鈕確實回到選關畫面 | EDITED-UNVERIFIED | 我的截圖流程沒有點這顆按鈕。程式改成 `scene = AppScene::MapSelect`。確認方法：遊玩中按 Esc，點紅色按鈕，應看到選關畫面 |
| 暫停時引擎聲與警笛停止、從頭開始後恢復 | EDITED-UNVERIFIED | 需要耳朵確認，沒有做 |

### 1.3 C4：每完成一步才出現下一步提示（`15a1278`）

| 內容 | 狀態 | 證據或確認方法 |
|---|---|---|
| 完成第 1 步後先顯示「教學 1/4 完成！」，約 1.2 秒後才換成下一步說明 | VERIFIED | `build/verify/c4/cleared1.png`（完成橫幅，副本 `screenshots/stage1_c4_step_cleared.png`）與 `step2.png`（之後換成「教學 2/4」說明，左下沒有重複的 toast） |
| 倒數邏輯（不會變負、每步重新倒數、重開教學歸零） | VERIFIED | 單元測試 `Tutorial step-clear banner countdown (C4)`；`gta_tests.exe` 輸出 `test cases: 19 \| 19 passed \| 0 failed` |
| 第 3 步校警、第 4 步斑馬線等完成橫幅結束後才生成 | EDITED-UNVERIFIED | 要走到第 3、4 步，需要同時按 Shift 與 A/D 飄移，截圖工具一次只能按一個鍵。確認方法：手動玩教學，完成飄移後看校警是否在橫幅換成說明之後才出現 |
| 教學中車頭上方的情境提示不再出現 | EDITED-UNVERIFIED | 同上，要走到第 3、4 步才看得到。確認方法：教學第 3 步時，車頭上方不應有第二則「按 [Space]」提示 |
| 最後一步的 Esc 說明改正 | EDITED-UNVERIFIED | 文字已改成「按 [Esc] 開啟暫停選單離開」，字集與字型檢查通過，但沒有走到最後一步看畫面 |

### 1.4 C5：HUD 的每個格子介紹後才出現（`60aa4c3`）

依你的決定 1，「加速」與「看分數」併入第一步，教學維持 4 步。

| 內容 | 狀態 | 證據或確認方法 |
|---|---|---|
| 教學第 1 步只有車速與分數，且有金色脈動外框 | VERIFIED | `build/verify/c5/t_start.png`，副本 `screenshots/stage1_c5_tutorial_start.png`。左上狀態欄與上方 GPS 不在畫面上，左下「[Esc] 暫停」仍在 |
| 完成第 1 步後 GPS 出現並有外框，完成橫幅第二行寫「出現：上方 GPS 小地圖」 | VERIFIED | `c5/t_cleared.png`，副本 `screenshots/stage1_c5_gps_unlock.png` |
| 正式關卡 HUD 全部顯示、沒有金框 | VERIFIED | `c5n/normal_play.png` |
| 各步驟的可見集合、每個元件恰好新出現一次、重開教學回到第 1 步 | VERIFIED | 單元測試 `Tutorial HUD elements unlock step by step (C5)` |
| 第 3 步出現耐久度與護盾欄、追捕距離條 | EDITED-UNVERIFIED | 邏輯有單元測試，但畫面沒有走到第 3 步。確認方法：手動玩教學到第 3 步 |

### 1.5 B1：積分增加通知不明顯（`88d0849`）

| 內容 | 狀態 | 證據或確認方法 |
|---|---|---|
| 加分跳字（金色 `+450`、下方 `COMBO x3`） | VERIFIED | 用 F1 調參面板最上方新增的 `Test +450` 按鈕觸發，`build/verify/b1/popup_pos.png`，副本 `screenshots/stage1_b1_popup_gain.png` |
| 扣分跳字（紅色 `-500`） | VERIFIED | `Test -500` 按鈕，`popup_neg.png`，副本 `screenshots/stage1_b1_popup_penalty.png` |
| 約 1 秒後消失 | VERIFIED | `popup_gone.png`（觸發後 1.5 秒）畫面上沒有跳字 |
| 分數面板放大彈跳 | VERIFIED | `bounce_pos.png`，副本 `screenshots/stage1_b1_score_bounce.png`：觸發後立即截圖，`SCORE: 1000` 比平常大、顏色偏白 |
| 生命週期、疊放、淡出、彈跳倍率 | VERIFIED | 單元測試 `Score popups: lifetime, stacking, fade and bounce (B1)` |
| 五個真實事件點會呼叫跳字：擦彈、逃脫 +800、紅燈停讓 +1000、惡棍賞金、一般模式撞軟障礙扣分 | EDITED-UNVERIFIED | 測試按鈕只證明跳字與彈跳本身可用，沒有證明這五處程式有被觸發。確認方法：一般模式玩關卡一，故意擦過障礙與撞行人；惡棍模式撞行人 |
| 每幀累積的距離分數不會觸發跳字 | VERIFIED | 上述所有截圖，分數隨行駛增加期間（例如 `popup_gone.png`）沒有跳字、面板沒有彈跳。這是觀察結果，不是專門的測試 |
| 連續跳字畫面上錯開不重疊 | EDITED-UNVERIFIED | 疊放邏輯有單元測試；我試著用滑鼠連點兩次按鈕，只出現一則跳字，推測是點擊太快沒被 ImGui 當成兩次按下，所以畫面上沒拍到疊放 |
| 暫停時跳字凍結 | EDITED-UNVERIFIED | 更新放在固定步長迴圈內，暫停時該迴圈不執行，但沒有實際暫停截圖確認 |

### 1.6 整體

| 指令 | 結果 |
|---|---|
| `cmake --build --preset debug` | 通過（第三方 entt 有編譯警告，不是本批改動） |
| `./build/debug/gta_tests.exe` | `[doctest] test cases: 19 \| 19 passed \| 0 failed \| 0 skipped`、`assertions: 163 \| 163 passed`（字型擴充與第 1 步加速判定之後的最終數字） |
| `ctest --preset debug` | `100% tests passed, 0 tests failed out of 1`（需先把 Strawberry 的 bin 放到 PATH 最前面，見 §3.3） |
| `uv run python -I tools/check_charset.py .` | `字集 have 498 need 422 缺 0`、`字型 cmap 6979 缺 0`，結束碼 0（字型擴充之後的最終數字；擴充前是 `cmap 3211`） |

---

## 2. 與計畫不同的地方

| 計畫寫的 | 實際做的 | 原因 |
|---|---|---|
| 按鈕叫「重新開始」 | 原本實作叫「從頭開始」，**換字型後已改回「重新開始」**（§6） | 當時字型子集沒有「重」「新」（§3.1） |
| 完成橫幅第二行寫「新增：…」 | 寫「**出現**：…」 | 「新」不在字型 |
| 「右下是速度表」「左上狀態欄與追捕雷達」 | 「右下是**車速**」「左上**耐久度與護盾**、追捕**距離條**」 | 「表」「欄」「雷」不在字型 |
| 字集檢查只比對三個字集來源 | 另外比對字型檔的 cmap | 字集檢查通過、畫面仍缺字的情形真的發生了 |
| 擦彈跳字只顯示分數 | 跳字下方加 `COMBO x數字` | 原本的擦彈 toast 是畫面上唯一顯示連擊數的地方，拿掉 toast 就看不到連擊了 |
| 第一步標題維持「平滑 4 線道換道」 | 改成「加速與換道」，說明改寫 | 決定 1：「加速」與「看分數」併入第一步 |

（此段已過時）第 1 步原本只要求左右各換道一次，依你的決定 4，已加上「車速曾達到 60 km/h」的判定，見 §6。

---

## 3. 計畫外的發現

### 3.1 字型是子集，影響後續所有新文案（已依決定 1b 處理，見 §6；以下是當時的分析）

`assets/fonts/NotoSansTC-Bold.otf` 約 1.3 MB，cmap 只有 3211 個字。字集檔（`ui_charset.txt`）只決定哪些字交給 raylib 點陣化，字型檔本身沒有的字，畫面上直接不見（例如「重新開始」只剩「開始」）。我實測缺的字有「重」「新」「局」「玩」「遍」「復」「欄」「表」「雷」與 ✓。

Windows 內建了 `C:/Windows/Fonts/NotoSansTC-VF.ttf`（完整的可變字型），可以當擴充來源，但要先取出 Bold 實例再重新子集，檔案大小與涵蓋範圍的取捨我沒有實際量測，下面的數字都是估計。

| 選項 | 內容 | 代價 |
|---|---|---|
| a | 維持子集，之後每次新文案都先跑檢查、缺字就換說法（目前的做法） | 零成本，但 C2（loading 內容）、C6（對話）、C7（計分說明）、D1（故事線）會寫很多字，常常要繞字，文案會變得不自然 |
| b | 用 fontTools 從 `NotoSansTC-VF.ttf` 取出 Bold，再子集到常用字（例如約 5000 到 6000 字） | 約 1 到 2 小時，檔案會變大（估計數 MB，未量測）；一次解決，我建議這個 |
| c | 直接把完整字型放進專案 | 最省事，但檔案最大，載入時要點陣化的字也更多，要先量測啟動時間 |

### 3.2 附錄 B 的 Enter 疑點成立

在標題畫面按一次 Enter，截圖 `build/verify/before/after_enter.png` 直接是「選擇關卡與駕駛模式」，沒有出現輸入 ID 的視窗。原因是標題畫面的 `|| IsKeyPressed(KEY_ENTER)` 在繪製階段把場景切到輸入 ID，同一幀稍後的 ImGui 區塊又用同一個 Enter 把它確認掉。本批沒有修，修法大概是一個旗標或把判斷搬到 update 階段，約 1 小時含驗證。

### 3.3 建置環境與 README 不同

這台機器用 Ninja 加 Strawberry 的 GCC 13.2，執行檔在 `build/debug/`（沒有 `Debug/` 子資料夾），不是 README 寫的 MSVC。在 Git Bash 裡直接跑 `ctest` 或 `gta_tests.exe` 會以 `0xc0000139` 失敗：Git 的 `/mingw64/bin/libstdc++-6.dll` 排在 PATH 前面蓋掉了 GCC 用的那份。執行前先 `export PATH="/c/ProgramData/Strawberry/c/bin:$PATH"`（PowerShell 是 `$env:PATH = "C:\ProgramData\Strawberry\c\bin;" + $env:PATH`）即可。我沒有改 README 的建置說明，因為不確定你的其他組員用的是不是 MSVC。

### 3.4 其他

- 無敵狀態撞飛障礙的 toast 原本寫「+400」但沒有加分，我把「+400」字樣刪掉，沒有動計分（決定 4a）。計分規則與程式同步留給 Stage 2。
- 評估報告 `FEEDBACK_EVALUATION.md` 的 B4 現況（寫「沒有回主選單選項」）與程式不符，更正記在計畫 §1；評估報告原文我沒有改。
- README 第 13 行的測試數量已從 16 改成 19，並把「全專案自動掃描零缺字」改成實際情形（要手動跑檢查工具）；字型擴充後又改寫了這段，見 §6.1。

---

## 4. 待決定與待確認（使用者回覆後更新）

1. 字型擴充：**已完成**（決定 1b，見 §6）。
2. 決定 2、5、7 的回頭確認：**等你玩過再說**。你要看的事情列在 §7。
3. Enter 問題要不要修：**尚未回覆**。
4. 第 1 步要求加速：**已完成**（決定 4b，見 §6）。
5. 分支要不要 merge：**等你決定**，目前沒有 merge、沒有 push。
6. Stage 2（計分規則與程式碼同步）什麼時候開：**尚未回覆**。

---

## 5. 重現驗證的指令

```powershell
# 在專案根目錄；先讓 Strawberry 的 DLL 優先
$env:PATH = "C:\ProgramData\Strawberry\c\bin;" + $env:PATH
cmake --build --preset debug
.\build\debug\gta_tests.exe
uv run python -I tools/check_charset.py .

# 畫面驗證（座標是 1280x720 遊戲座標；會注入真實鍵鼠，執行時請不要碰鍵盤滑鼠）
pwsh -File tools/capture_game.ps1 -Exe build/debug/GrandTaipeiAuto.exe -OutDir build/verify/c1 -Steps "wait:3;click:990,228;wait:1;key:ENTER;wait:1;click:200,330;wait:1;shot:load_1s;wait:9;shot:load_10s;key:ESC;wait:1;shot:back_to_select"
pwsh -File tools/capture_game.ps1 -Exe build/debug/GrandTaipeiAuto.exe -OutDir build/verify/b4 -Steps "wait:3;click:990,228;wait:1;key:ENTER;wait:1;click:200,330;wait:1;key:SPACE;wait:2;hold:UP,3;shot:before_restart;key:ESC;wait:0.5;shot:pause;click:514,626;wait:1;shot:after_restart"
pwsh -File tools/capture_game.ps1 -Exe build/debug/GrandTaipeiAuto.exe -OutDir build/verify/c5 -Steps "wait:3;key:T;wait:0.7;shot:t_start;wait:2.5;hold:LEFT,0.4;hold:RIGHT,0.4;shot:t_cleared;wait:1.8;shot:t_step2"
pwsh -File tools/capture_game.ps1 -Exe build/debug/GrandTaipeiAuto.exe -OutDir build/verify/b1 -Steps "wait:3;click:990,228;wait:1;key:ENTER;wait:1;click:200,330;wait:1;key:SPACE;wait:1.5;key:F1;wait:0.7;click:199,241;shot:bounce_pos;wait:1;click:273,241;shot:bounce_neg"
```

---

## 6. 使用者回覆後的追加處理（2026-11-30）

### 6.1 決定 1b：字型擴充（`e08549d`）

| 項目 | 內容 |
|---|---|
| 做法 | 新增 `tools/build_font_subset.py`，從 Windows 內建的 `C:/Windows/Fonts/NotoSansTC-VF.ttf`（完整可變字型，授權 SIL OFL 1.1，從字型檔的 name 表確認）先做子集再固定 wght=700（Bold） |
| 字元範圍 | ASCII、Big5 第一級常用字、Big5 標點符號區，以及舊字型已有且來源字型也有的字 |
| 結果 | `NotoSansTC-Bold.ttf`，6979 字（原本 3211 字），約 2.1 MB（原本 1.3 MB）。舊的 `.otf` 已刪除，`game_config.json` 的 `primary_ttf` 改成 `.ttf` |
| 略過的字 | 舊字型裡有 691 個字（多為簡體字與罕用字）、Big5 符號區 4 個字，來源字型本來就沒有，所以略過。專案實際用到的字沒有受影響（字型檢查缺 0） |
| 「重新開始」 | 暫停選單按鈕改回「重新開始」，`ui_charset.txt` 補上「重」「新」 |
| 檢查工具 | `tools/check_charset.py` 的字型路徑改讀 `game_config.json`；新增 `--fix`：字型有、只是沒進 `ui_charset.txt` 的字自動補進去 |

**過程中踩到的坑**：第一次換上去後，畫面上所有文字都變大約 20%（選關畫面標題寬度從 218 變 257 像素）。原因是 raylib 用字型 `hhea` 的 `ascent - descent` 決定縮放，Windows 的 Noto Sans TC 是 1000/-200，專案原本的字型是 1160/-288。我把新字型的 `hhea` 固定成 1160/-288，字形不變，標題寬度回到 218 像素。這一步已寫進 `build_font_subset.py` 的註解。

**驗證**：
- `build/verify/font2/select.png` 與 `pause.png`：版面寬度與換字型前一致，「重新開始」正常顯示。
- `./build/debug/gta_tests.exe`：`test cases: 19 | 19 passed | 0 failed`。
- `uv run python -I tools/check_charset.py .`：`字集 have 498 need 422 缺 0`、`字型 cmap 6979 缺 0`，結束碼 0。

**EDITED-UNVERIFIED**：
- 排行榜、結算、說明頁等其他畫面的字形沒有逐張看過。我只看了選關、暫停、教學與遊玩畫面。確認方法：走一遍排行榜與結算畫面，看有沒有字破或版面溢出。
- 啟動時間沒有量測。字型檔大了約 1 MB，但實際點陣化的字數沒變（約 500 字），我推測不受影響，這是推論不是量測。
- 少數符號（例如 ✓）仍然不在字型裡，要用的話請先跑檢查工具並看截圖。

### 6.2 決定 4b：教學第 1 步加入加速判定（`7cf35cb`）

第 1 步現在要同時滿足三件事才完成：左右各換道一次，而且車速曾達到 60 km/h，順序不拘。說明文字改成兩行，60 這個數字由常數產生，不會與判定不同步。

**驗證**：
- `build/verify/speed/steer_only.png`：只換道不加速，車速 28 km/h，畫面仍是「教學 1/4 加速與換道」。
- `build/verify/speed/cleared.png`：按住 W 之後車速 80 km/h，出現「教學 1/4 完成！」。
- `gta_tests.exe`：`test cases: 19 | 19 passed`、`assertions: 163 | 163 passed`。單元測試涵蓋：只換道不算、差 0.1 km/h 不算、先加速後換道也可、離開第 1 步後車速通知無效。

**觀察**：目標車速 60 高於教學關的速限 30，所以右下車速會變紅。教學模式不開測速罰單（程式裡測速照相只在非教學模式觸發），不影響遊玩，但紅色可能讓玩家以為做錯。如果在意，可以把目標改成 30 以內，或教學時不變紅，這要你決定。

---

## 7. 決定 2、5、7 要看的事

建議各玩關卡一與教學一輪，邊玩邊看下面這些。看完直接告訴我哪幾項要改。

**決定 2：暫停選單的形式**
- 按 Esc，這一頁是否太像一整頁說明文字？三顆按鈕是否一眼找得到？
- 想像錄影時暫停重來，這個畫面會不會太雜？如果會，改成獨立的小選單、說明另開子頁（約 +2 小時）。
- 左下角「[Esc] 暫停」小字夠不夠明顯？

**決定 5：擦彈只剩浮動跳字**
- 擦過障礙時，金色 `+N` 與 `COMBO xN` 的跳字是否夠清楚？
- 你是否會想念以前左下角那則文字（「GRAZE 擦彈 x3！+450」）？它是唯一用文字說明「這是擦彈」的地方，現在跳字上只有數字與連擊。
- 分數面板的彈跳會不會太搶眼或太弱？

**決定 7：Enter 問題**
- 在標題畫面按 Enter，現在會直接進選關、跳過輸入 ID。你覺得這是問題還是順手？如果是問題，修法約 1 小時。

---

## 8. 之後的追加（2026-11-30 到 12-01）

本節記錄第 7 節的試玩回饋之後發生的事。HUD 與教學的改版另開計畫 [`FEEDBACK_STAGE1_V2_PLAN.md`](FEEDBACK_STAGE1_V2_PLAN.md)，這裡只記已經完成的兩個 commit 與回饋的去向。

### 8.1 `873ea81`：決定 2、5、7 的處理

依試玩回饋做了三件事，都在 `src/main.cpp`：

- **決定 7（Enter）**：標題畫面按 Enter 切到 ID 輸入的同一幀，ID 視窗不再把同一個 Enter 當成確認（用主迴圈幀號記下切換那一幀，ID 視窗忽略該幀的 Enter）。
- **決定 2（Esc 提示）**：左下角 `[Esc] 暫停` 從灰色小字改成有底色與金色外框的標籤，每局前 6 秒外框脈動；toast 上移 44 px 讓位。
- **決定 5（跳字）**：加分跳字字級 34 → 58、`COMBO` 18 → 28，上飄距離與疊放間距同步加大。

`EDITED-UNVERIFIED`：本節是依 commit 內容整理，沒有重跑實機驗證。重現方式：Enter 用附錄 B 的指令（`wait:3;key:ENTER;wait:1;shot:after_enter`，預期出現 ID 輸入視窗）；Esc 標籤與跳字直接進關卡一看。

決定 5 裡「你是否會想念左下角那則『擦彈 x3』文字」這點，v2 的事件 log 預設包含擦彈一行（見 V2 計畫 §4.3），所以這則文字說明會以 log 行的形式回來。

### 8.2 試玩回饋與 v2 計畫

使用者試玩後提出 HUD 與教學的改版想法，先做了互動 mock（`task_stage1-v2-html-mocks/`，未進版控），逐項確認後寫成 V2 計畫：血條改 6 格、事件 log 取代 toast、飄移條、GPS 拆成進度條與雷達、追捕改成畫面中間圓圈、教學第 1 步改成中央橫條。V2 計畫尚未動工；本批另決定 Stage 2（計分規則與程式同步）不併入。

### 8.3 `ec625ef`：飄移集氣加快

試玩回饋「飄移想要再集快一點」。三階門檻由 0.55 / 1.25 / 2.0 秒改成 **0.40 / 0.90 / 1.40 秒**（約快 28%）。改動：`assets/config/game_config.json` 的 `drift.tier1_blue_sec`、`tier2_orange_sec`、`tier3_pink_sec`，`GameConfig.hpp` 與 `ConfigLoader.cpp` 的預設值同步，`tests/test_core_sim.cpp` 新增三階邊界檢查；`tools/capture_game.ps1` 新增 `SHIFT` 鍵與 `hold:<KEY>[+<KEY>...],<秒>[,<截圖名>]`（同時按住多鍵、按住中截圖）。

- `VERIFIED`：單元測試 19 個、172 個斷言全過（`ec625ef` 之前是 163 個斷言）。
- `VERIFIED`：實機（教學、F1 面板開著、`hold:SHIFT+D+W`）0.3 s 顯示 `Drift Charge: None`、1.1 s 顯示 `SUPER ORANGE` 與橘色火花、1.7 s 顯示 `ULTRA PINK!` 與粉紅火花。舊門檻在 1.1 s 與 1.7 s 只會是藍與橘。截圖在 `build/verify/drift/`（`drift_0p3.png`、`drift_1p1.png`、`drift_1p7.png`）。
- `UNVERIFIED`：0.6 s 的階名沒有單獨截圖（單元測試涵蓋 0.5 s 與 0.8 s 為藍）；「快多少剛好」是手感問題，要使用者玩過才知道。

**觀察**：按住飄移時車會被帶到路面最右邊，正是使用者說的「甩尾會換車道」。原因是飄移時轉向速率比平常高（`steerRate` 3.05 對 2.55），不是離心力。這是教學飄移要改成「固定左彎道、不飄就撞右牆」的出發點，留到下一階段（V2 計畫 §7）。

---

## 9. Stage 1 v2 實作進度（2026-12-01 起）

計畫在 [`FEEDBACK_STAGE1_V2_PLAN.md`](FEEDBACK_STAGE1_V2_PLAN.md)，基準是 `f483d34`（plan 與本報告 §8 的 docs commit，程式碼基準仍是 `ec625ef`）。本節隨每一項完成逐項補寫。下面每個宣稱都附指令與輸出行；沒驗證的標 `UNVERIFIED` 並附確認方法。程式部分已在 `71e8ce9` commit（見 §9.8），本節與 plan 在其後的 `docs:` commit。

### 9.1 Step 0 基準線與 §4.1 純邏輯與測試

**Step 0（基準線）**

- `VERIFIED`：分支 `feat/feedback-stage1`、HEAD 為 docs commit `f483d34`；`gta_tests.exe` 輸出 `test cases: 19 | 19 passed`、`assertions: 172 | 172 passed`。
- `VERIFIED`：`uv run python -I tools/check_charset.py .` 輸出 `字集 have 498 need 422 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`：改動前截圖已存 `build/verify/v2/before/`（教學第 1 步兩張、遊玩三張）。

**§4.1 做了什麼**

- 新檔 `src/sim/EventLog.hpp`：事件 log 佇列（最多 5 行、存活 4.5 秒、最後 0.6 秒淡出、小標最多 3 個、四種分類色加五種小標色）。
- `PursuitSystem.hpp`：新增 `pursuitBearingDeg`（追捕圓圈的三角方位角）與 `pursuitCloseTier`（距離分級）。
- `ScoringRules.hpp`：新增 `hpSlots`（紅 3 固定、綠 0 到 3、還能撞幾次）。
- `CarPhysics.hpp`：新增 `kPlayerStartSpeedKmh = 42.0f`，`CarState` 預設值與 `main.cpp` 的起步車速都改用它。
- `TutorialSystem.hpp`：新增 `TutorialBand`（1.1 / 1.2 各跑 In → Wait → Ok → Out → Gap，共十段），教學第 1 步由它單一驅動。`kTutorialTargetSpeedKmh` 由寫死的 60 改成起步 + 12 = 54。`notifyTutorialSpeed` 只在 1.1 的 Wait 判定；`notifyTutorialSteer` 只在 1.2 開始後記錄、不再回傳「完成」；`tickTutorial` 在 1.2 的 Gap 結束時進第 2 步並回傳 `true`；第 1 步完成不再設 `clearSec`（`getTutorialClearedLabel(LaneSwitch)` 改回傳空字串）。`reachedSpeed` 移除。
- `main.cpp` 只改兩處接線：起步車速用常數；教學每個步長依序呼叫 `tickTutorial` → `notifyTutorialSpeed` → `notifyTutorialSteer`，音效改由 `tickTutorial` 的回傳值觸發。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 23 | 23 passed | 0 failed`、`assertions: 898 | 898 passed | 0 failed`；`ctest` 輸出 `100% tests passed, 0 tests failed out of 1`。測試從 19 個增加到 23 個：新增事件 log、方位角與分級、血條格數、橫條時間軸四個，`testFourStepInteractiveTutorial` 與 `testTutorialClearBanner` 依新規則改寫，`testTutorialHudVisibility` 改用橫條跑完第 1 步。
- `VERIFIED`（鑑別力）：暫時把 `notifyTutorialSpeed` 的 Wait 階段限制拿掉，測試失敗（`test_core_sim.cpp:245: CHECK( (n >= 41) ) is NOT correct!`，也就是淡入期間不得提前判定）；暫時讓 `notifyTutorialSteer` 達標就直接進第 2 步，測試失敗（`:302` 與 `:309` 的 `CHECK( (c.step == TutorialStep::LaneSwitch) )`）。兩個突變都已還原（`cmp` 與備份檔相同），還原後重建、23 個全過。
- `VERIFIED`（與 mock 對照）：headless Edge 跑 mock 的 `#autotest=tut`，`document.title` 的階段序列為 `11in → 11wait → 11ok → 11out → gap1 → 12in → 12wait → 12ok → 12out → gap2 → s2`，與 sim 的十段一致；各段時間約 0.70 / 0.85 / 0.40 / 0.40 秒，與 `kBand*` 常數相符。
- `VERIFIED`（實機）：`tools/capture_game.ps1` 啟動遊戲，在 1.2 開始之後按 A、D，`build/verify/v2/item1/u_montage.png` 三張依序為：A / D 之後立即、約 +1 秒、約 +2.4 秒；前兩張仍是「教學 1/4」且沒有「教學 1/4 完成！」橫幅，第三張才是「教學 2/4」並出現 GPS。時間是腳本的等待秒數，不是遊戲內量測，準度約 0.2 秒。另外第一輪（A / D 在 1.1 期間按）`item1/t05_step2.png` 九秒後仍在 1/4，確認 1.1 期間的 A / D 不算。
- `VERIFIED`：`check_charset.py` 輸出不變（`字集 have 498 need 422 缺 0`、`字型 cmap 6979 缺 0`）；README 第 13 行的測試數 19 改成 23。
- `VERIFIED`（殘留的寫死數字）：`grep -n "42.0f\|60.0f" src/main.cpp src/sim/TutorialSystem.hpp` 剩下的都與車速無關：`main.cpp:1646` 是 `[Esc]` 標籤的 y 位移 `H - 42.0f`，其餘 `60.0f` 是座標、`zRel` 與障礙生成位置；`GameConfig.hpp:33` 的 `accelRate = 42.0f` 是加速度，不是起步車速，沒動。

**已知限制與要使用者知道的事**

1. **§4.1c 與 §4.7 是一組，不能只留一半。** §4.7（畫橫條）還沒做，現在橫條在背後跑、畫面上看不到，左側舊面板仍寫「按住 [W] 加速到 54 km/h，再用 [A] [D] 左右換道」，所以玩家在 1.1 期間按的 A / D 會被靜靜吃掉，教學比 `ec625ef` 更難懂。要砍 §4.7 就必須連 §4.1c 一起還原。這一點我已補進 plan §0 與 §4.1。
2. **`hudVisibilityForStep` 還沒改**（車速與分數由第 1 步改到第 2 步）。依 plan §5 它留在 §4.7，所以 §4.1 的測試沒有 `speedometer == false` 這條，這條與 `testTutorialHudVisibility` 第 1 步檢查的翻轉都在 §4.7 補。狀態：`NOT-DONE`，已記在 plan §4.1「動工時的順序註記」。
3. **`getHudUnlockNote(DriftBoost)`（「出現：上方 GPS 小地圖」）現在不會顯示**，因為它掛在第 1 步已經不出現的完成橫幅上。實機的第三張圖確認第 2 步進場沒有這句。留到 §4.7 處理。
4. 教學跑在關卡一時車速表仍是紅色並顯示速限 30（`item1/t03_after_ad.png` 可見）；這是 §4.7 的項目，尚未動。
5. 事件 log、方位角與分級、血條格數這三組函式目前**只有單元測試用到**，`main.cpp` 還沒呼叫，畫面沒有任何變化，等 §4.2、§4.3、§4.6 接上。
6. `UNVERIFIED`：第 1 步進第 2 步時的音效（`audio.playPowerup()`）改由 `tickTutorial` 的回傳值觸發，我沒有聽到。確認方法：進教學完成 1.1 與 1.2，聽進第 2 步那一刻有沒有提示音。

### 9.2 §4.2 狀態面板與血條

**做了什麼**

- 新檔 `src/sim/HpBarAnim.hpp`：血條動態的狀態與計算（被扣的格閃白 0.17 秒、面板左右抖動 0.28 秒且位移在 ±7 px 內、全畫面邊緣紅暈 0.26 秒、撿到護盾時新亮起的格做金色擴散外框 0.75 秒兩輪、「可撞 N 次」的文字分級）。**觸發方式是每幀比較 `runStats` 的 hp 與 shield 前後差**（`hpBarObserve`），不在各個撞擊或撿拾的呼叫端加通知。原因：那些呼叫端 §4.3 才會改，這樣兩項不互相踩；開局與重開時 `hpBarReset`，第一次觀察只記起點，不會因為上一局的格數誤閃。
- `main.cpp`：左上面板改成 270×94，內容為「耐久度」、右對齊的「可撞 N 次」（N ≤ 1 變紅「最後一次」、N = 0 變紅「失敗」）、6 格血條（左 3 綠為護盾、右 3 紅為耐久，亮格靠右填，綠先消）、「大聲公 [Space] xN」。`[H] 說明`、`[M] 音`、模式與 ID 從遊玩畫面拿掉。教學期間標題改「教學練習（不扣血）」、不畫血格與「可撞」。`unlockGlow` 的外框矩形改成 270×94。
- 搬走的資訊：暫停選單（`drawHelpOverlay` 新增選用參數 `sessionLine`，只有遊戲中暫停才傳）加一行 `模式：… ｜ ID：… ｜ 音效：開啟／靜音 (按 M)`；結算畫面在按鈕上方加一行 `模式：… ｜ ID：…`。`H`、`M` 的按鍵功能沒動。
- 字集：新字「失敗」之前不在 `ui_charset.txt`，用 `check_charset.py --fix` 補進（字型本來就有）。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 24 | 24 passed | 0 failed`、`assertions: 943 | 943 passed | 0 failed`；`ctest` 輸出 `100% tests passed`。新增的 `testHpBarAnim` 涵蓋亮格靠右填、閃白與抖動與紅暈的起訖時間、綠先於紅的被扣格編號、撿盾時新亮格編號與外框進度、抖動位移上限 7 px、重開不誤閃、文字分級。過程中一次失敗是浮點殘值（0.28 − 0.10 − 0.08 − 0.10 不等於 0），屬測試寫法，已改成多推進一點。README 測試數改成 24。
- `VERIFIED`：`check_charset.py` 先報 `字集 have 498 need 424 缺 2 失敗`，`--fix` 後輸出 `字集 have 500 need 424 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`（實機，`build/verify/v2/item2/`）：`panel_sheet.png`（面板放大 3 倍的七個狀態）顯示——開局為綠 1 亮 2 空、紅 3 亮、「可撞 4 次」（`v1_start`）；硬撞瞬間被扣的綠格是白色、左側邊緣有紅暈、面板左移約 5 px（`v2_hit_flash`）；撞後綠區全為虛線空格、「可撞 3 次」（`v3`）；撿盾後第 2 格亮綠、外圈有金色擴散框（`v5`）；再撞三次紅格由左往右消失，剩 1 格時為紅字「最後一次」（`v6`）、0 格時為紅字「失敗」（`v8`）。`v7_pause.png` 暫停選單有 `模式：正常防禦 ｜ ID：完全法克 ｜ 音效：開啟 (按 M)`；`v9_result.png` 結算畫面有 `模式：正常防禦 ｜ ID：完全法克`；`t_step3_panel.png` 教學第 3 步面板為「教學練習（不扣血）」加大聲公一行；`final_play_clean.png` 是還原臨時按鍵之後的乾淨版本，遊玩畫面沒有 `[H]` `[M]`、模式、ID。
- **這批截圖怎麼來的**：HUD 沒有調 hp 的入口，所以我暫時在 `main.cpp` 加了三個測試用按鍵（`5` 硬撞一次、`6` 護盾 +1、`7` 教學跳第 3 步，都標 `TEMP-VERIFY`），截完後用備份檔還原，`grep -c "TEMP-VERIFY" src/main.cpp` 輸出 `0`、`cmp src/main.cpp <備份>` 無差異，還原後重建並重跑測試與字集。`final_play_clean.png` 即來自還原後的建置。

**沒有驗證到的**

- `UNVERIFIED`：真實碰撞與真實撿乖乖的流程。臨時按鍵直接呼叫 `resolveHardImpact` 或改 `shield`，沒有走碰撞偵測。因為動態是觀察 `runStats` 的變化，和觸發來源無關，我預期一樣會動，但沒親眼看。確認方法：遊玩一局撞一次公車與撿一次綠色乖乖，看那一格有沒有閃白與金框。
- `UNVERIFIED`：動畫的「手感」。靜態截圖只抓到單一幀（閃白、紅暈、抖動各抓到一幀，位移 −5 px 在預期範圍內但不是量到整段曲線）。確認方法：實際玩並撞一次，看 0.3 秒內的整體感覺。
- `UNVERIFIED`：教學第 3 步進場時 `unlockGlow` 外框是否已改成 270×94。只改了程式，我的截圖在進場後 2.5 秒才拍，外框只持續 1.5 秒。確認方法：臨時跳到第 3 步後 0.5 秒內截圖。
- 教學面板在標題與大聲公行之間會留一塊空白（原本放血格的位置）。這是 plan §4.2 的決定，不是 bug，若你覺得空白難看，可以改成把大聲公行上移。

### 9.3 §4.3 事件 log 取代 toast

**做了什麼**

- `main.cpp`：`pushToast`、`toastText`、`toastTtl` 與畫 toast 的區塊整組移除，改成 `EventLog`（§4.1a）。新增 `drawEventLog`：容器 (16,490) 440×178，最新的在最下面、底緣 y = 668（在 `[Esc]` 標籤上方）；每行高 30、行距 4，底色 `rgba(15,23,42,.86)`，左側 4 px 分類色條，主文字字級 20 白色，小標靠右、字級 20、依類別著色、彼此相距 12 px；新行從左滑入 26 px、0.16 秒；存活與淡出交給 `logRowAlpha`。`logTick` 在固定步長裡推進。
- `EventLog.hpp`：`LogKind` 多了飄移三階（藍、橘、粉）各自的色條，照 mock 的做法；其餘四類不變。
- `CarPhysics.hpp`：新增 `driftReleaseSpeedBonusKmh`（12 / 18 / 28）與 `driftReleasePushBackM`（6 / 9.5 / 14），物理裡原本寫死的 12 / 18 / 28 改讀它，`main.cpp` 的校警退距也讀它，log 與之後的飄移條效果字都用同一份數字。
- 呼叫端處理（共 19 處 `logEvent`）：照 plan §4.3 的表，另有下列我自己決定的處理，請你過目：
  1. **「護盾抵擋」文字拿掉。** 主文字只寫「撞上X」，由綠色小標「護盾 -1」和紅色小標「耐久 -1」區分。原因：用字型實際量過，「撞上併排違停貨車（突開車門） 護盾抵擋」需要 467 px、「撞上刷地小車車（彩蛋極硬） 護盾抵擋」需要 446 px，一行可用只有約 416 px，會和右側小標重疊；mock 示意用的是「公車」這種短名稱。
  2. **正式關卡保留一行「出發 Stage N：關卡名」**（資訊色）。plan 表只寫了教學歡迎訊息要刪，沒提這一支，我保留，因為它是進場時唯一說明關卡名稱的地方。教學不出。
  3. **擦彈新增一行**（`擦彈 xN` ＋ 金色 `+分數`），照 plan 的「新增」列。
  4. **撿乖乖與完美紅燈停讓在護盾已滿（3 格）時**，小標寫「護盾已滿」，不寫「護盾 +1」（原本的 toast 在已滿時也會寫 +1，是不實的）。
  5. **飄移加速的「校警退 N m」小標只在有校警追捕時出現**（沒有校警時 `pushBackPolice` 沒有作用，寫了會騙人）。
  6. **彈幕與軟障礙的小標用實際差值**：彈幕「車速 -N km/h」取前後車速差（車速太低時扣不到 12 就寫實際值，扣 0 就不顯示小標）；軟障礙分數取前後分數差，分數被夾在 0 而沒扣到時不顯示分數小標。
  7. **文字資訊的損失**：原 toast 的「紅燈前方減速停讓可獲 +1000 獎勵」「超速測速照相後校警開始逼近」「惡棍連擊的『校警通緝上升』」「獲得大聲公：按 [Space] 震飛路障並逼退校警」這些說明性的句子沒有帶進 log（log 一行放不下）。尤其紅燈提示現在只寫「前方斑馬線紅燈：減速停讓」，不再提 +1000 的獎勵；這些資訊本來就在暫停選單的說明裡。若你希望保留，可以把獎勵數字放進紅燈那行的小標。
- 字集：新字「擋」先補進 `ui_charset.txt`（`--fix`），後來「護盾抵擋」拿掉，這個字不再被用到，留在字集裡無害。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 25 | 25 passed | 0 failed`、`assertions: 957 | 957 passed | 0 failed`；`ctest` 輸出 `100% tests passed`。新增 `testDriftReleaseValues`：三階的加速量與退距、以及三階各放開一次時物理實際增加的車速與函式相符。README 測試數改成 25。
- `VERIFIED`：`grep -n "pushToast\|toastText\|toastTtl\|toastY" src/main.cpp` 無輸出。
- `VERIFIED`：`check_charset.py` 輸出 `字集 have 501 need 410 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`（版面不溢出）：用 `NotoSansTC-Bold.ttf` 在字級 20、字距 1 量了每一種 log 行的最壞情況，原本會溢出的兩種（見上）已修，其餘最長是飄移加速（橘）405 px、「繁華都市（公館 / 羅斯福路）」那一關的出發訊息 423 px（量測時用的關卡編號是假設的，字寬不受影響）（超過可用 416，但仍在 440 的底色內、沒有小標可重疊）。
- `VERIFIED`（實機，`build/verify/v2/item3/`，三局）：`log_sheet.png`、`log_sheet2.png`、`log_sheet3.png` 看到的列有：出發（資訊色）、超速測速照相（紅條，`罰單 +1`、`-$1800`）、擦彈 x1 到 x3（金條，`+150`、`+300`）、獲得大聲公（`x2`）、大聲公發動（`清空彈幕`）、飄移加速（粉）（粉色條，`+28 km/h`，沒有校警所以沒有「校警退」）、獲得綠色乖乖（綠條，`護盾 +1`）、撞到台大三態校貓／低頭族行人／保育類台灣藍鵲（紅條，`-500 分`、`-$2400`／`-$1200`）、成功甩開追捕校警（金條，`+800`）。同時確認最多 5 行、最舊的那行逐漸淡出、新行有滑入、log 底緣在 `[Esc]` 標籤上方不擋它。
- **三局都在 10 到 20 秒內結束**（超速引來校警後被攔停或熄火），所以下列事件沒有出現過。

**沒有驗證到的**

- `UNVERIFIED`：撞硬障礙（公車、貨車）的兩種列（護盾 -1／耐久 -1）、前方斑馬線紅燈提示、完美紅燈停讓、闖紅燈、被彈幕擊中、惡棍連擊、無敵撞飛、教學「練習模式：無傷」、飄移加速的「校警退 N m」小標、無敵鳴笛。這幾支呼叫端我只確認編譯通過與文字寬度，沒有在實機看過。確認方法：遊玩關卡一，撞一次公車（有護盾與沒護盾各一次）、停讓一次紅燈、被彈幕打一次；教學第 3 步後放開飄移（有校警時）。
- `UNVERIFIED`：玩家車在左車道時，log 會蓋住一部分車（第一局 `r5.png` 看得到）。原本 toast 在左下也會蓋到，但 log 最多 5 行比單行 toast 高；若你覺得礙事，可以把 log 底色透明度調低，或最多行數改小（`kLogMaxRows` 是單一常數）。

### 9.4 §4.4 飄移條

**做了什麼**

- 新檔 `src/sim/DriftBar.hpp`（無 raylib 依賴）：三段寬度（正比於各階所需秒數，扣掉兩個 2 px 間隙後總寬 200）、各段填滿程度、顯示狀態（放開後淡出 0.12 秒並維持最後的進度與階）、效果字、條的左緣 x（以車的畫面 x 置中，右緣夾在 1076、左緣夾在 16）。
- `main.cpp`：`drawDriftBar` 畫三段條（邊框為該階顏色、底為該色 alpha 0.2、填色為實色、粉色集滿時外發光）與正下方一行效果字；位置是車子錨點（`roadGeo.projectWithLUT(car.laneX, 1.15f, …)`）的 x 與 y + 21。「是否正在集氣」直接讀 `car.driftTimer > 0`，沒有在 `main.cpp` 重複 `CarPhysics` 的條件。
- 效果字：未達藍階「繼續按住集氣」；達到某階「放開：+N km/h  校警退 M m」，數字取自 §4.3 新增的 `driftReleaseSpeedBonusKmh` / `driftReleasePushBackM`。**沒有校警追捕時不寫「校警退」**（與 log 同一規則；plan 寫的是一律顯示，我改了，因為沒有校警時放開並沒有退到誰）。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 26 | 26 passed | 0 failed`、`assertions: 991 | 991 passed | 0 failed`；`ctest` 通過。新增 `testDriftBar`：三段寬度比例（預設門檻 0.40 : 0.50 : 0.50，改成舊門檻 0.55 / 1.25 / 2.0 後自動重新分段、總寬仍是 200）、各段填滿、淡出期間進度不變、效果字四種情況、位置夾限。README 測試數改成 26。
- `VERIFIED`：`check_charset.py` 輸出 `字集 have 501 need 410 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`（實機，`build/verify/v2/item4/bar_sheet.png`，教學中 `hold:SHIFT+D+W`）：0.3 s 藍段約 75%、效果字「繼續按住集氣」（灰白）；0.6 s 藍段滿、橘段約 40%、「放開：+12 km/h」（藍）；1.1 s 橘段滿、粉段部分、「放開：+18 km/h」（橘）；1.7 s 粉段滿並有粉色外發光、「放開：+28 km/h」（粉）；放開後立刻截圖條仍在、0.5 秒後消失。車在最右車道時（1.1 s 那張）條的右緣約 1075，沒有壓到右下的車速表。plan 原本標 `UNVERIFIED` 的 0.6 s 階名，這次也看到了（藍）。

**沒有驗證到的**

- `UNVERIFIED`：有校警追捕時的效果字（「校警退 N m」）。確認方法：在關卡一被追捕時飄移，看效果字有沒有帶「校警退」。
- `UNVERIFIED`：追捕圓圈（§4.6）出現後，圓圈與車下飄移條會不會互相擋。圓圈中心 (640,360)、半徑約 64，條在車下 (約 y 676)，兩者座標不重疊，但要等 §4.6 做完一起看。
- `UNVERIFIED`：放開瞬間淡出的 0.12 秒手感，靜態截圖只能看到「還在」與「已消失」兩點。
- `UNVERIFIED`：條「跟著車左右移動」。這組截圖裡 `Shift+D` 很快把車推到最右，條在 0.3 s 約 x = 870、0.6 s 起被右緣夾在約 876，看不到完整的跟隨過程。確認方法：從中間車道按 `Shift+A` 往左飄移，看條有沒有跟著車往左移，以及車在最左車道時條的左緣有沒有被夾在 16。

### 9.5 §4.5 GPS 拆成進度條與雷達

**做了什麼**

- 新檔 `src/sim/GpsLayout.hpp`（無 raylib 依賴）：進度比例、藍點 x、前方 56 m 括弧線長度（不超出終點）、障礙小色點 x、雷達的 x 與 y 換算。
- `main.cpp`：`drawTopGpsMinimap` 與 `gpsRect` 拆掉，換成 `drawGpsProgressBar`（中上 (W/2 − 200, 14) 400×44：置中的「已跑 / 目標 m」、粉色已跑軌道、藍點、藍點右方的前方 56 m 白色細線、軌道下方的硬／軟／道具小色點、金色終點旗、「起」「終」標）與 `drawGpsRadar`（右欄 (W − 196, 118) 180×434：標題「4 線道 GPS」、三條車道線、障礙點半徑比舊版各加 1、玩家藍點半徑 7）。兩塊共用 `drawGpsFrame`（平常 `#ec4899` 邊、有校警追捕時 `#ef4444` 邊）。**雷達上不再畫校警點**（由 §4.6 的圓圈負責）。教學期間只畫雷達、不畫進度條；`unlockGlow` 的外框改框雷達。
- 舊的追捕條與後視鏡（`drawPursuitRadarAndMirror`）這一項沒動，仍在畫面中間偏上 (460,116)，§4.6 會換掉；新進度條在 y 14 到 58、新雷達在最右欄，三者座標不重疊。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 27 | 27 passed | 0 failed`、`assertions: 1016 | 1016 passed | 0 failed`；`ctest` 通過。新增 `testGpsLayout`（進度夾限、藍點 36 到 364、前方 56 m 線長 40.8 px 且接近終點被截斷、雷達 laneX 與 zRel 的映射與端點）。README 測試數改成 27。
- `VERIFIED`：`check_charset.py` 先報 `字集 have 501 need 410 缺 1 起`，`--fix` 後輸出 `字集 have 502 need 410 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`（座標，`build/verify/v2/item5/g3_moving.png`）：用邊框色 `#ec4899` 量外接框，進度條 `(440, 14)` 到 `(839, 57)`、雷達 `(1084, 118)` 到 `(1263, 551)`，與 mock 的 (440,14) 400×44、(1084,118) 180×434 完全一致（誤差 0 px）。
- `VERIFIED`（實機）：關卡一遊玩中看到「252 / 450 m」、粉色已跑與藍點位置約 56%、前方 56 m 白色細線、軌道下方的紅與橘小色點、終點旗與「起」「終」；右欄雷達有標題、車道線、紅與橘的障礙點與玩家藍點。教學第 2 步（`g6_tutorial_step2.png`）只有雷達、沒有進度條。教學第 3 步有校警時（`g7_tutorial_step3.png`）雷達邊框是紅色（頂邊 180 個像素全是 `#ef4444`、沒有粉色）。
- 順帶看到：`g3_moving.png` 的 log 有「撞上併排違停貨車（突開車門）」加綠色「護盾 -1」一行，最長的障礙名稱沒有溢出（§4.3 的硬撞列原本是 `UNVERIFIED`，這裡看到了護盾那一種）。

**沒有驗證到的**

- `UNVERIFIED`：正式關卡有校警追捕時**進度條**的邊框是否轉紅。兩塊面板共用同一個 `drawGpsFrame`，雷達已確認會轉紅（教學第 3 步），預期進度條一樣；但正式關卡的三局都沒撐到校警出現的畫面。確認方法：關卡一高速行駛引來校警，量進度條頂邊像素是否為 `#ef4444`。
- `UNVERIFIED`：道具（金色）小點與雷達上的道具點，這幾局沒看到道具進入前方 56 m。確認方法：遊玩時觀察乖乖或大聲公出現前方時進度條與雷達有沒有金色點。
- 與 plan 的差異：無。限制照 plan 寫明——障礙是依時間在前方約 60 m 才生成，進度條只看得到前方 56 m 那一小段，不是整關。

### 9.6 §4.6 追捕圓圈與後視鏡

**做了什麼**

- 新素材 `assets/sprites/obs_police_front.png`（184×136、RGBA、透明底）與產生腳本 `tools/make_police_front.py`（PIL，照 mock 的 SVG 形狀畫：藍車身、白車頂、深色擋風玻璃、紅藍警示燈、兩顆大燈、散熱格、白保險桿、兩輪；4 倍超取樣再縮小）。這是程式畫的簡化版，之後有手繪檔用同一個檔名覆蓋即可。**素材與腳本目前是未追蹤檔，commit 時要一起加。**
- `PursuitSystem.hpp`：新增 `wrapDeg360`、`shortestAngleDiffDeg`（範圍 [−180, 180)）、`easeBearingDeg`（沿最短弧指數趨近，rate 14 約 0.1 秒追上），供三角形平滑轉動用。
- `main.cpp`：`drawPursuitRadarAndMirror` 換成 `drawPursuitRingAndMirror`。圓圈中心在畫面正中央、半徑 64、邊線 3 px 加 1 px 黑色細邊；紅三角 24×22、尖端離圓心 R + 25、底邊貼在圓外 3 px，加約 3 px 黑色陰影；距離字級 26，一位小數、攔截階段寫「攔截！」，位置在圓心沿該角度外推 R + 36（靠右字從該點往右寫、靠左字右對齊、上下兩側置中）；邊線與距離字依 `pursuitCloseTier` 變色（> 20 m 灰白、8 到 20 m 橘、≤ 8 m 紅），≤ 8 m 整組以 0.5 秒週期在不透明度 1 與 0.6 之間閃爍。角度每幀依 `pursuitBearingDeg` 算目標、`easeBearingDeg` 平滑，追捕開始的第一幀直接對準目標。舊追捕條（含「36 m 甩開」提示）整段拿掉。
- 後視鏡：矩形 (W/2 − 84, 64) 168×62，只在「後方逼近且小於 28 m」顯示，鏡中改用警車正面素材（取不到時退回舊素材 `obs_police_pursuit.png`），縮放算式沿用 `92 × 68 × clamp(1 − d/28, 0.25, 0.95)`。

**一個需要你知道的調整（plan 沒寫）：操作提示橫幅移位**

- 圓圈的距離字與三角落在畫面中央偏下（y 約 425 到 475），而遊戲原本有兩條提示橫幅正好畫在 y = 425：「按 [Space 空白鍵] 發射大聲公擊退校警！」（校警 12 m 內）與「即將熄火！快按 [W] 加速」。第一輪截圖（`item6/ring_sheet2.png`）看到橫幅蓋住 8.8 m 的距離字與側邊的三角。
- 我把這兩條橫幅改放在圓圈上方、後視鏡下方（y = 178 到 222，文字 y = 188），圓圈本身的位置沒動（你確認過的）。第二輪截圖（`ring_sheet4.png`）看到不再重疊。紅燈提示（y 234 到 270）沒動，它和圓圈上緣（攔截階段三角在 y 約 271）不重疊。若你想換別的位置，改 `main.cpp` 該段的 178 與 188 兩個數字即可。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 28 | 28 passed | 0 failed`、`assertions: 1031 | 1031 passed | 0 failed`；`ctest` 通過。新增 `testBearingEase`（包角、最短角差、一個步長的位移量、跨 0° 走短邊、約 0.1 秒追上 75%、0.5 秒後幾乎重合、dt 為 0 不動）。README 測試數改成 28。
- `VERIFIED`：`check_charset.py` 輸出 `字集 have 502 need 410 缺 0`、`字型 cmap 6979 缺 0`；`grep` 確認 `drawPursuitRadarAndMirror` 與「36 m 甩開」已無殘留。
- `VERIFIED`（實機，`build/verify/v2/item6/ring_sheet*.png`）：後方逼近 20.0 m 灰白圈、三角在正下方、字在下方；14.4 m 橘圈與橘字；8.8 m 仍是橘色且不閃、7.3 m（≤ 8 m）起轉紅並閃爍；並排超車 9.8 → 7.3 → 5.0 → 2.7 → 0.4 m 時三角由下方轉到左下、再轉到左側（校警在左車道），字跟著在左側且靠右對齊；攔截時三角在正上方、字變「攔截！」；後視鏡在 d < 28 m 的後方逼近階段出現、鏡中是正面警車，並排後消失；進度條（y 14 到 58）、後視鏡（y 64 到 126）、圓圈三者沒有重疊。
- 驗證用的校警是臨時按鍵（`8` = 加通緝值，標 `TEMP-VERIFY`，截完已用 `grep -c` 確認為 0 並比對還原），不是用真實超速引來的；追捕本身走正式的 `stepPursuit`。

**沒有驗證到的**

- `UNVERIFIED`：校警在**右側**時（三角轉到右側、字靠左對齊從該點往右寫）。實機只看到校警在左側。確認方法：玩家在左車道時引來校警並排，看右側的字有沒有被切到畫面或壓到圓圈。
- `UNVERIFIED`：閃爍與三角轉動的手感（靜態截圖只能看到幾個瞬間）。確認方法：實際玩，看三角由下轉到側邊那段是不是約 0.1 秒追上、閃爍是否太刺眼。
- `UNVERIFIED`：新素材缺檔時退回舊素材的路徑。確認方法：暫時改名 `obs_police_front.png`，看後視鏡是否仍有圖。
- `UNVERIFIED`：圓圈壓在路中央，會不會干擾看前方障礙（mock README 標的待確認項）。確認方法：高速遊玩時校警進入 8 m 內，看圓圈內的障礙是否仍看得清楚。
- §4.4 留下的 `UNVERIFIED`（圓圈與飄移條會不會互擋）現在有答案：圓圈與字最低約 y 475，飄移條在車下約 y 676，座標不重疊。

### 9.7 §4.7 教學 1.1 / 1.2 中央橫條

**做了什麼**

- `main.cpp`：新增 `drawTutorialBand`。全寬、y = 280、高 128、黑底 alpha 0.5；上緣金色小標「教學 1.1 / 4」或「教學 1.2 / 4」（字級 20、y + 12）；主文字字級 40、字距 1，1.1 是「按 [W] 加速」、1.2 是「按 [A] / [D] 換車道」；鍵帽寬 46、高 44、3 px 邊框、圓角 9、字級 34、前後各留 6 px。W 鍵帽在玩家按住 W 或 ↑ 時亮綠，A、D 在 1.2 期間「按過」就一直亮綠；達標後（Ok、Out）主文字轉綠。不透明度、階段與判定全部來自 §4.1c 的 `TutorialBand`，這裡只負責畫。第 1 步不再畫左側舊橫幅；第 2 到 4 步與自由練習的左側橫幅原封不動。
- `TutorialSystem.hpp`：`hudVisibilityForStep` 改成第 1 步五項全部隱藏、第 2 步起車速表、分數、GPS 一起出現，狀態面板與追捕圓圈、後視鏡維持第 3 步起。`getHudUnlockNote` 的第 2 步說明刪除（它掛在已經不存在的第 1 步完成橫幅上），第 3 步的說明文字由「追捕距離條」改成「畫面中央的追捕圓圈」。
- 車速表：教學期間不變紅、不顯示「速限」那一行（教學跑在關卡一、速限 30，但起步車速 42 就已超過，而教學不開測速照相）；面板大小不變。正式關卡不受影響。
- `[Esc]` 標籤：教學中在整個第 1 步脈動、第 2 步起停止；正式關卡維持每局前 6 秒。

**關閉了 §9.1 列的已知限制**

- 限制 1（橫條邏輯與畫橫條是一組）：橫條現在畫出來了，1.1 期間按 A / D 不算有明確的畫面說明（1.2 才出現「按 A / D」）。
- 限制 2（`hudVisibilityForStep` 沒改）：已改；`testTutorialHudVisibility` 的第 1 步檢查翻成全隱藏、第 2 步新增三項；§4.1c 的耦合測試補上「1.2 的 Ok、Out、Gap 期間車速表、分數、GPS 都不可見，Gap 結束那一刻車速表才出現」。
- 限制 3（第 2 步進場沒有 GPS 說明）：說明已刪，改由三個元件各自的金色提示外框提醒（`b10_step2.png` 看得到三個金框）。
- 限制 4（教學車速表紅色）：已修。

**驗證**

- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 28 | 28 passed | 0 failed`、`assertions: 1335 | 1335 passed | 0 failed`；`ctest` 通過。
- `VERIFIED`：`check_charset.py` 先報 `字集 have 502 need 413 缺 3 圈圓央`，`--fix` 後輸出 `字集 have 505 need 413 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`（實機，`build/verify/v2/item7/`）：`band_sheet.png` 與 `band_sheet2.png` 依序看到——1.1 淡入中、等待（白字、鍵帽白框）、按住 W（鍵帽亮綠、字轉綠）、達標；1.2 等待、只按 A（A 亮綠、D 白框）、A 與 D 都按（兩個亮綠、字轉綠）；第 2 步（車速表綠字無速限行、分數、GPS 雷達、各一圈金色提示外框、左側舊橫幅「教學 2/4」）。第 1 步全程畫面上只有橫條與左下 `[Esc]` 標籤。`band_zoom.png` 放大確認鍵帽、小標、字距。
- `VERIFIED`（座標）：在 `b02_wait.png` 最左與最右各取一排像素，橫條上緣在 y = 280、下緣在 y = 408，亮度由 36 降到 18（α 0.5），與 plan 的 y = 280、高 128、黑 α 0.5 一致。
- `VERIFIED`（車速表）：`speed_cmp.png` 並排——正式關卡 115 km/h 是紅字紅框並有「速限：30 km/h」；教學第 2 步 43 km/h 是綠字藍框、沒有速限行。
- `VERIFIED`（與 mock 的階段序列）：同 §9.1，mock 的 `#autotest=tut` 與 sim 的十段一致。

**沒有驗證到的**

- `UNVERIFIED`：`[Esc]` 標籤在第 1 步脈動、第 2 步起停止。這是每幀的 `sin` 脈動，靜態截圖看不出。確認方法：進教學看標籤外框，第 1 步應該明暗閃動、進第 2 步後穩定。
- ~~`UNVERIFIED`：教學第 3 步進場說明~~ 已於 §9.9 用最終版截圖驗證。
- `UNVERIFIED`：橫條淡入淡出、轉綠的動畫手感（0.7、0.85、0.4、0.4 秒是你在 mock 調的值，實機只抓到各階段的靜態畫面）。
- 未動的（plan §7 明列不在這批）：教學第 2 到 4 步的橫幅、固定左彎道的飄移教學、Stage 2 計分規則同步。

### 9.8 整體狀態與 commit 建議

**狀態**：plan 的 §4.1 到 §4.7 全部做完。使用者 2026-12-01 看過實作中的取捨後回覆「1 到 9 都 OK，10 照你建議處理」，所以 §9.3、§9.4、§9.6、§9.7 與 §9.9 列的取捨（log 不寫「護盾抵擋」、保留「出發」那一行、「校警退」只在有校警時顯示、提示橫幅移到 y = 178、護盾已滿寫「護盾已滿」、說明句不進 log、刪第 2 步解鎖說明、教學面板留白、第 1 步不畫飄移條與 log）都視為已確認。**程式、測試、素材與字集已 commit 為 `71e8ce9`**（一個 `feat:` commit，14 個檔案）；plan 與本報告在之後的 `docs:` commit。最終檢查：`gta_tests.exe` 輸出 `test cases: 28 | 28 passed`、`assertions: 1335 | 1335 passed`（起點是 19 個、172 個）；`check_charset.py` 輸出 `字集 have 505 need 413 缺 0`；`grep` 確認 `pushToast`、`toastText`、`drawTopGpsMinimap`、`drawPursuitRadarAndMirror`、`TEMP-VERIFY` 在 `src/main.cpp` 無殘留。分支仍是 `feat/feedback-stage1`，沒有 merge、沒有 push。

**工作目錄裡的變更**

- 已追蹤、已修改：`README.md`（測試數 28）、`assets/fonts/ui_charset.txt`（補了「失敗」「擋」「起」「圈」「圓」「央」）、`docs/FEEDBACK_STAGE1_REPORT.md`、`docs/FEEDBACK_STAGE1_V2_PLAN.md`、`src/main.cpp`、`src/sim/CarPhysics.hpp`、`PursuitSystem.hpp`、`ScoringRules.hpp`、`TutorialSystem.hpp`、`tests/test_core_sim.cpp`。
- 原本未追蹤的 `src/sim/EventLog.hpp`、`HpBarAnim.hpp`、`DriftBar.hpp`、`GpsLayout.hpp`、`assets/sprites/obs_police_front.png`、`tools/make_police_front.py` 已隨 `71e8ce9` 一起加入版控。
- 未追蹤、依使用者決定不進版控：`task_stage1-v2-html-mocks/`。

**commit 怎麼切（已採用）**：七項全擠在 `main.cpp`、`tests/test_core_sim.cpp` 與 `TutorialSystem.hpp` 裡，而且 §4.1c 與 §4.7 是一組，硬依項目拆成七個 commit 要逐 hunk 挑選（`git add -p`），容易挑錯。我建議：**一個 `feat:` commit 放程式、測試、素材與字集**，另一個 `docs:` commit 放 plan 與報告。若你想拆細，我可以照 plan 的項目順序用 `git add -p` 切，但那要額外時間，也需要你確認每一刀。

**所有 `UNVERIFIED` 的總清單**（確認方法都在各小節）：

- 真實碰撞／撿乖乖時血條的閃白與金框（§9.2）；硬撞的護盾那一種 log 列已在 §9.5 的截圖看到，耐久那一種、紅燈提示、完美停讓、闖紅燈、被彈幕擊中、惡棍連擊、無敵撞飛、「練習模式：無傷」仍未看過（§9.3）。
- 有校警追捕時的飄移條效果字（「校警退 N m」）與條「跟著車左右移動」（§9.4）。
- 正式關卡有校警時進度條邊框轉紅（§9.5）。
- 校警在右側時圓圈的字靠左對齊、閃爍與三角轉動的手感、新素材缺檔的退回路徑、圓圈壓在路中央會不會礙事（§9.6）。
- `[Esc]` 標籤脈動、橫條動畫手感、第 1 步進第 2 步的提示音（§9.7、§9.1）；教學第 3 步進場說明已在 §9.9 驗證。
- 與 mock 並排比對座標與字級：只做了 GPS 與橫條邊界，其餘項目沒做（§9.9）。
- 所有「動畫手感」類項目都只看過靜態畫面，沒有在真實瀏覽器或實機連續觀察。

### 9.9 收尾補記：最終版整合畫面與兩處補強

整合畫面的證據都要拍在最後一次改動之後，而 §4.2 到 §4.6 的截圖是更早的版本，所以最後又做了兩處補強並用最終建置重拍。

- **補強 1（第 1 步只能有橫條與 `[Esc]`）**：原本飄移條與事件 log 沒看教學步驟，第 1 步期間按 Shift 飄移，車下會冒出飄移條、log 也會多一行。現在第 1 步兩者都不畫（`main.cpp` 的 `tutorialStep1` 條件）。`VERIFIED`：`build/verify/v2/final/h1_step1_drift.png` 是第 1 步按住 `Shift+D+W` 的最終版畫面，有藍色火花，但沒有飄移條、沒有 log，只有橫條與 `[Esc]` 標籤。
- **補強 2（驗證最終版整合畫面）**：
  - `VERIFIED`：`final/f1_tutorial_step3.png`（教學進第 3 步）左側橫幅第二行是「出現：左上耐久度與護盾、畫面中央的追捕圓圈」（§9.7 原標 `UNVERIFIED`，現在看到了）；狀態面板為「教學練習（不扣血）」加大聲公行並有金色提示外框；右欄雷達、右下車速表（綠字、無速限行）、log 一行「飄移加速（藍） +12 km/h」同時出現且互不重疊。
  - `VERIFIED`：`final/f2_normal_play.png`（正式關卡，最終版）狀態面板（綠 2 亮、紅 3 亮、「可撞 5 次」）、中上進度條（「279 / 450 m」）、右欄雷達、左下 log（三行，最舊的在淡出）、`[Esc]` 標籤、紅字車速表加速限行同時出現，沒有互相壓到。這張剛好是測速照相觸發的瞬間（畫面泛白），不影響版面判讀。
- `VERIFIED`：改動後 `gta_tests.exe` 仍輸出 `test cases: 28 | 28 passed`、`assertions: 1335 | 1335 passed`。

**mock 對照的實際範圍（要寫清楚）**

plan §2.5 要求每一項都和 mock 的同一狀態並排比對座標與字級。實際做到的只有：GPS 進度條與雷達（用邊框色量外接框，誤差 0 px，§9.5）、教學橫條的上下緣（y = 280 與 408，§9.7）。**狀態面板、事件 log、飄移條、追捕圓圈、後視鏡、橫條裡的鍵帽與文字**我只依 plan 的數字寫程式並看了實機截圖，**沒有**和 mock 截圖並排比對座標與字級。所以「與 mock 一致」只能說 GPS 與橫條邊界已驗證，其餘是 `UNVERIFIED`。確認方法：用 `shot.sh`（headless Edge 加 mock 的網址 hash，例如 `#tab=play`、`#tab=tutorial&demo=a11`）拍同一狀態，裁同一個區域，與 `build/verify/v2/` 的實機截圖並排看座標與字級。

### 9.10 與 art/mistria-style 的整合（2026-12-01）

另一台機器的 `art/mistria-style`（tip `19156b2`：天空色帶、選關 thumb、遠景剪影）經使用者同意，用 `git bundle` 加 `rsync` 傳入，**整合在新分支 `integrate/stage1-mistria`（合併 commit `745933c`），`feat/feedback-stage1` 沒有動**，也沒有 push、沒有進 main。

- `VERIFIED`（傳檔）：bundle 大小 5058130 bytes、sha256 為 `c7d68087ed3387d1fc8006bab1bd537af11920be8bc74878a57e7116314ba6ec`，與對方回報一致；`git bundle verify` 輸出 `The bundle records a complete history.`。收檔資料夾在 repo 之外，用完可直接刪除。
- `VERIFIED`（合併）：`main.cpp`、`game_config.json`、`ConfigLoader.cpp`、`GameConfig.hpp`、`DebugPanel` 都自動合併；唯一衝突是 `tests/test_core_sim.cpp` 最後的「All N tests」計數字串，兩邊的測試註冊都保留，核對後 `TEST_CASE` 與備援 `main()` 的呼叫都是 33 個。
- `VERIFIED`：`gta_tests.exe` 輸出 `test cases: 33 | 33 passed | 0 failed`、`assertions: 1521 | 1521 passed | 0 failed`；`ctest` 通過。
- `VERIFIED`：`check_charset.py` 先報 `字集 have 505 need 416 缺 3 序程製`（對方的 ImGui 除錯面板勾選框「Use Skyline (程序繪製)」用到），`--fix` 後輸出 `字集 have 508 need 416 缺 0`、`字型 cmap 6979 缺 0`。
- `VERIFIED`（實機，`build/verify/v2/merge/`）：選關畫面四張 thumb 是新的色帶加遠景場景；四關進關後天空色帶與遠景剪影出現，並與本分支的 HUD（狀態面板、進度條、雷達、log、`[Esc]`）同時顯示、沒有互相壓到。順帶看到關卡四的硬撞列「撞上併排違停貨車（突開車門）」加綠色「護盾 -1」，長名稱沒有溢出。
- `UNVERIFIED`：遠景視差捲動（按住 W 時遠景是否隨前進平移）。靜態截圖看不出。確認方法：進關按住 W 數秒，看遠景剪影是否緩慢橫移。
- 提醒：對方的 `tools/gen_sky_bands.py`、`gen_skyline.py` 會整份重寫 `assets/config/game_config.json`，合併後不要隨手重跑。

**進 main**：使用者 2026-12-01 看過整合後的畫面（「看起來還行，可直接進 main」），`main` 以 fast-forward 從 `0cf0cc8` 前進到 `823a3fa`（沒有新的合併 commit），沒有 push（此 repo 沒有 remote）。demo 之後需要修改的地方，由使用者指示另開分支處理。`feat/feedback-stage1`、`integrate/stage1-mistria`、`art/mistria-style`、`mistria-main` 這四個分支都保留，沒有刪。同日已依使用者指示刪除 bundle 傳輸檔（本機收檔資料夾已刪，對方那台已請對方刪除）。
