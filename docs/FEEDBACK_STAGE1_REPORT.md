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
