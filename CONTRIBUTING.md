# 協作指南

本專案使用 Git 與 GitHub 協作：https://github.com/ChexterWang/grand-taipei-auto

## 一次性設定（每人只做一次）

1. 安裝 Git：https://git-scm.com
2. 設定名字和 email：
   ```
   git config --global user.name "你的名字"
   git config --global user.email "你的GitHub email"
   ```
3. 請專案擁有者到 GitHub repo 的 Settings → Collaborators 把你加進來，並接受邀請信，才能 push。

## 1. clone：第一次把專案抓下來

```
git clone https://github.com/ChexterWang/grand-taipei-auto.git
cd grand-taipei-auto
```

第一次 push 時會跳出瀏覽器，登入 GitHub 授權即可。

## 2. branch：每個人在自己的分支上做事

不要直接改 `main`。每做一個功能，就開一個新分支：

```
git checkout -b feature/你的功能名稱
```

- 查看目前分支：`git branch`
- 切換分支：`git checkout 分支名`

## 3. 修改後：commit 再 push

```
git add .
git commit -m "說明你改了什麼"
git push -u origin feature/你的功能名稱
```

`-u` 只有該分支第一次 push 時需要，之後直接 `git push`。

## 4. 合併回 main：用 Pull Request

1. push 之後，到 GitHub 頁面按 **Compare & pull request**。
2. 寫簡短說明後送出。
3. 有人看過後按 **Merge**。

## 5. pull：同步別人的更新

```
git checkout main
git pull
git checkout feature/你的功能名稱
git merge main
```

## 每天的流程

```
git checkout main
git pull                       # 先同步
git checkout -b feature/xxx    # 開新分支（已有分支就切過去）
# （改程式）
git add .
git commit -m "..."
git push -u origin feature/xxx
# 然後到 GitHub 開 Pull Request
```

## 注意事項

- 開始工作前先 `git pull`，減少衝突。
- commit 要小而勤，訊息寫清楚。
- 遇到 conflict 時，git 會在檔案中標出 `<<<<<<<` 與 `>>>>>>>`。手動留下正確的版本、刪掉標記，再 `git add` 與 `git commit`。不確定時先問組員。
- 不要 push 金鑰或密碼，也不要用 `git push --force`。
