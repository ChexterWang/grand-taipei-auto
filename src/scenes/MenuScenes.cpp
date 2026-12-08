#include "scenes/MenuScenes.hpp"
#include "scenes/CutsceneScene.hpp"
#include "scenes/PlayScene.hpp"
#include "core/Easing.hpp"
#include "render/HudRenderer.hpp"
#include "render/RoadRenderer.hpp"
#include "render/SpriteRenderer.hpp"
#include <imgui.h>
#include <raylib.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace gta::scenes {

namespace {
/// 依像素寬度對 UTF-8 文字自動換行並繪製；回傳繪製的行數。
int drawWrappedText(const Font& font, const std::string& text, Vector2 pos, float fontSize,
                    float spacing, float maxW, Color color) {
    const float lineH = fontSize * 1.45f;
    std::string line;
    int lines = 0;
    auto flush = [&]() {
        DrawTextEx(font, line.c_str(), Vector2{pos.x, pos.y + lineH * static_cast<float>(lines)}, fontSize, spacing, color);
        ++lines;
        line.clear();
    };
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const size_t n = (c < 0x80) ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        const std::string ch = text.substr(i, n);
        i += n;
        if (ch == "\n") { flush(); continue; }
        if (!line.empty() && MeasureTextEx(font, (line + ch).c_str(), fontSize, spacing).x > maxW) flush();
        line += ch;
    }
    if (!line.empty()) flush();
    return lines;
}
} // namespace

// =============================================================================
// TitleScene
// =============================================================================
void TitleScene::update(float) {
    if (IsKeyPressed(KEY_ENTER)) ctx_.scenes.requestTransition(std::make_unique<IdInputScene>(ctx_));
    else if (IsKeyPressed(KEY_T)) ctx_.scenes.requestTransition(std::make_unique<PlayScene>(ctx_, true));
    else if (IsKeyPressed(KEY_L)) ctx_.scenes.requestTransition(std::make_unique<LeaderboardScene>(ctx_));
    else if (IsKeyPressed(KEY_H)) ctx_.scenes.requestTransition(std::make_unique<HelpScene>(ctx_));
}

void TitleScene::render() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, ctx_.bgParams().menu, W, H, static_cast<float>(GetTime()), ctx_.virtualMousePos());

    DrawTextEx(ctx_.assets.uiFont(), "Grand Taipei Auto", Vector2{82, 92}, 66, 2, WHITE);
    DrawTextEx(ctx_.assets.uiFont(), "台大交通大亂鬥 — 純 C++17 完整版 (M4.5)", Vector2{84, 174}, 26, 1, Color{56, 189, 248, 255});
    DrawTextEx(ctx_.assets.uiFont(), "C1 連續彎道・並排校警超車・互動教學模式・雙模式排行榜", Vector2{84, 214}, 20, 1, Color{203, 213, 225, 255});

    if (const auto* heroCar = ctx_.assets.getTexture("assets/sprites/car_player_idle.png", false)) {
        DrawTexturePro(*heroCar,
                       Rectangle{0, 0, static_cast<float>(heroCar->width), static_cast<float>(heroCar->height)},
                       Rectangle{120, 295, 400, 300}, Vector2{0, 0}, 0.0f, WHITE);
    }

    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{810, 195, 360, 66}, "開始遊戲 [Enter]", Color{2, 132, 199, 255}, SKYBLUE, WHITE, 25)) {
        ctx_.scenes.requestTransition(std::make_unique<IdInputScene>(ctx_));
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{810, 279, 360, 62}, "教學與練習模式 [T]", Color{6, 95, 70, 245}, Color{52, 211, 153, 255}, WHITE, 23)) {
        ctx_.scenes.requestTransition(std::make_unique<PlayScene>(ctx_, true));
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{810, 359, 360, 60}, "排行榜 (Top 10) [L]", Color{30, 41, 59, 240}, GOLD, GOLD, 22)) {
        ctx_.scenes.requestTransition(std::make_unique<LeaderboardScene>(ctx_));
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{810, 437, 360, 58}, "操作與道具說明 [H]", Color{30, 41, 59, 240}, SKYBLUE, WHITE, 21)) {
        ctx_.scenes.requestTransition(std::make_unique<HelpScene>(ctx_));
    }
    DrawTextEx(ctx_.assets.uiFont(),
               TextFormat("駕駛員 ID：%s ｜ 音效：%s (按 M)", ctx_.playerIdBuf, ctx_.audio.isMuted() ? "靜音" : "開啟"),
               Vector2{810, 518}, 18, 1, Color{148, 163, 184, 255});
}

// =============================================================================
// HelpScene
// =============================================================================
void HelpScene::update(float) {
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_H)) {
        ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
    }
}

void HelpScene::render() {
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, ctx_.bgParams().menu, ctx_.viewportW(), ctx_.viewportH(), static_cast<float>(GetTime()), ctx_.virtualMousePos());
    bool closeHelp = false, retMenu = false, unusedRestart = false;
    render::drawHelpOverlay(ctx_.assets, ctx_.viewportW(), ctx_.viewportH(), ctx_.virtualMousePos(), false, closeHelp, retMenu, unusedRestart);
    if (closeHelp || retMenu) {
        ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
    }
}

// =============================================================================
// IdInputScene (Preserves teammate's same-frame Enter guard!)
// =============================================================================
void IdInputScene::update(float) {}

void IdInputScene::render() {
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, ctx_.bgParams().menu, ctx_.viewportW(), ctx_.viewportH(), static_cast<float>(GetTime()), ctx_.virtualMousePos());
    DrawTextEx(ctx_.assets.uiFont(), "Grand Taipei Auto", Vector2{82, 92}, 66, 2, WHITE);
}

void IdInputScene::renderImGui() {
    const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5f - 210.0f, displaySize.y * 0.5f - 100.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(420, 185), ImGuiCond_Always);
    if (ImGui::Begin("輸入駕駛員 ID", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("請輸入暱稱（將記錄至排行榜 leaderboard.json）：");
        ImGui::InputText("##DriverID", ctx_.playerIdBuf, sizeof(ctx_.playerIdBuf));
        ImGui::Spacing();
        if (ImGui::Button("確認並進入選關", ImVec2(210, 38)) ||
            (IsKeyPressed(KEY_ENTER) && ctx_.frameNo != openedFrame_)) {
            if (std::strlen(ctx_.playerIdBuf) == 0) {
                std::strncpy(ctx_.playerIdBuf, "無名車神", sizeof(ctx_.playerIdBuf) - 1);
            }
            ctx_.profile.lastPlayerId = ctx_.playerIdBuf;
            if (!ctx_.hasSeenOpeningCutscene && ctx_.cfg.findCutscene("opening")) {
                ctx_.hasSeenOpeningCutscene = true;
                ctx_.scenes.requestTransition(std::make_unique<CutsceneScene>(
                    ctx_, "opening", [&ctx = ctx_]() { return std::make_unique<MapSelectScene>(ctx); }));
            } else {
                ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("返回", ImVec2(120, 38)) || IsKeyPressed(KEY_ESCAPE)) {
            ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
        }
    }
    ImGui::End();
}

// =============================================================================
// LeaderboardScene
// =============================================================================
void LeaderboardScene::update(float) {
    const int n = std::max(1, static_cast<int>(ctx_.cfg.stages.size()));
    if (IsKeyPressed(KEY_RIGHT)) ctx_.leaderboardStageIdx = (ctx_.leaderboardStageIdx + 1) % n;
    if (IsKeyPressed(KEY_LEFT))  ctx_.leaderboardStageIdx = (ctx_.leaderboardStageIdx + n - 1) % n;
    if (IsKeyPressed(KEY_ESCAPE)) ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
}

void LeaderboardScene::render() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, ctx_.bgParams().menu, W, H, static_cast<float>(GetTime()), ctx_.virtualMousePos());

    const auto& st = ctx_.stageAt(ctx_.leaderboardStageIdx);
    const int n = std::max(1, static_cast<int>(ctx_.cfg.stages.size()));
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("排行榜 >> Stage %d：%s", st.order, st.name.c_str()), Vector2{64, 42}, 34, 1, GOLD);
    DrawTextEx(ctx_.assets.uiFont(), "使用鍵盤左右鍵切換查看不同地圖排名", Vector2{64, 86}, 18, 1, Color{148, 163, 184, 255});

    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{740, 42, 150, 48}, "< 上一地圖", Color{30, 41, 59, 240}, SKYBLUE, WHITE, 19)) {
        ctx_.leaderboardStageIdx = (ctx_.leaderboardStageIdx + n - 1) % n;
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{904, 42, 150, 48}, "下一地圖 >", Color{30, 41, 59, 240}, SKYBLUE, WHITE, 19)) {
        ctx_.leaderboardStageIdx = (ctx_.leaderboardStageIdx + 1) % n;
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{1070, 42, 146, 48}, "回主選單", Color{190, 18, 60, 240}, Color{251, 113, 133, 255}, WHITE, 19)) {
        ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
    }

    const auto it = ctx_.profile.boards.find(st.id);
    float rowY = 132.0f;
    if (it != ctx_.profile.boards.end()) {
        for (size_t i = 0; i < it->second.size() && i < 10; ++i) {
            const auto& row = it->second[i];
            const Color bg = (i == 0) ? Color{6, 78, 59, 220} : Color{15, 23, 42, 220};
            DrawRectangleRounded(Rectangle{64, rowY, W - 128, 48}, 0.16f, 6, bg);
            DrawRectangleRoundedLinesEx(Rectangle{64, rowY, W - 128, 48}, 0.16f, 6, 1.5f, i == 0 ? GOLD : Color{71, 85, 105, 255});
            DrawTextEx(ctx_.assets.uiFont(), TextFormat("#%zu", i + 1), Vector2{84, rowY + 11}, 24, 1, i == 0 ? GOLD : LIGHTGRAY);
            DrawTextEx(ctx_.assets.uiFont(), row.playerId.c_str(), Vector2{156, rowY + 12}, 22, 1, WHITE);
            DrawTextEx(ctx_.assets.uiFont(), row.mode.c_str(), Vector2{390, rowY + 13}, 18, 1, row.mode == "VILLAIN" ? Color{251, 113, 133, 255} : Color{52, 211, 153, 255});
            DrawTextEx(ctx_.assets.uiFont(), row.title.c_str(), Vector2{520, rowY + 12}, 20, 1, Color{203, 213, 225, 255});
            DrawTextEx(ctx_.assets.uiFont(), TextFormat("%d", row.score), Vector2{W - 210, rowY + 11}, 24, 1, GOLD);
            rowY += 54.0f;
        }
    }
}

// =============================================================================
// MapSelectScene (Preserves teammate's synced SkyBands + Skyline card thumbs!)
// =============================================================================
void MapSelectScene::update(float) {
    if (IsKeyPressed(KEY_ESCAPE)) {
        ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
    } else if (IsKeyPressed(KEY_O) && ctx_.cfg.findCutscene("opening")) {
        ctx_.scenes.requestTransition(std::make_unique<CutsceneScene>(
            ctx_, "opening", [&ctx = ctx_]() { return std::make_unique<MapSelectScene>(ctx); }));
    }
}

void MapSelectScene::render() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    const auto bg = ctx_.bgParams();
    const auto bgLayout = ctx_.bgLayout();
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, bg.menu, W, H, static_cast<float>(GetTime()), ctx_.virtualMousePos());

    DrawTextEx(ctx_.assets.uiFont(), "選擇關卡與駕駛模式", Vector2{56, 34}, 34, 1, WHITE);
    if (ctx_.cfg.findCutscene("opening") &&
        render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{610, 34, 194, 44}, "前情提要 [O]", Color{30, 58, 138, 235}, SKYBLUE, WHITE, 18)) {
        ctx_.scenes.requestTransition(std::make_unique<CutsceneScene>(
            ctx_, "opening", [&ctx = ctx_]() { return std::make_unique<MapSelectScene>(ctx); }));
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{820, 34, 240, 44}, "解鎖全部測試關卡", Color{120, 53, 15, 230}, GOLD, GOLD, 18)) {
        ctx_.profile.unlockedMaxStageIdx = std::max(0, static_cast<int>(ctx_.cfg.stages.size()) - 1);
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{1076, 34, 148, 44}, "回首頁", Color{51, 65, 85, 240}, LIGHTGRAY, WHITE, 18)) {
        ctx_.scenes.requestTransition(std::make_unique<TitleScene>(ctx_));
    }

    const bool isNorm = (ctx_.selectedMode == sim::GameMode::Normal);
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{56, 98, 560, 86},
                         "正常模式（防禦駕駛）：紅燈停讓 +1000、擦彈高分、撞人罰款",
                         isNorm ? Color{6, 78, 59, 245} : Color{15, 23, 42, 220},
                         isNorm ? Color{52, 211, 153, 255} : DARKGRAY, WHITE, 19)) {
        ctx_.selectedMode = sim::GameMode::Normal;
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{640, 98, 584, 86},
                         "惡棍模式（馬路三寶）：撞飛賺賞金連擊、引發校警追捕彈幕！",
                         !isNorm ? Color{136, 19, 55, 245} : Color{15, 23, 42, 220},
                         !isNorm ? Color{251, 113, 133, 255} : DARKGRAY, WHITE, 19)) {
        ctx_.selectedMode = sim::GameMode::Villain;
    }

    const float cardW = 278.0f, cardH = 440.0f;
    for (int i = 0; i < static_cast<int>(ctx_.cfg.stages.size()) && i < 4; ++i) {
        const auto& st = ctx_.cfg.stages[static_cast<size_t>(i)];
        const bool unlocked = (i <= ctx_.profile.unlockedMaxStageIdx);
        const Rectangle r{56.0f + i * (cardW + 18.0f), 214.0f, cardW, cardH};
        const bool hover = unlocked && CheckCollisionPointRec(ctx_.virtualMousePos(), r);

        DrawRectangleRounded(r, 0.08f, 8, unlocked ? Color{15, 23, 42, 235} : Color{15, 23, 42, 140});
        DrawRectangleRoundedLinesEx(r, 0.08f, 8, hover ? 3.0f : 2.0f, unlocked ? (hover ? GOLD : SKYBLUE) : DARKGRAY);

        const render::RectF thumb = bgLayout.cardThumbRect({r.x, r.y, r.width, r.height});
        const bool thumbFromBands = bg.sky && !st.skyBands.empty();
        const Texture2D* thumbTex = (!thumbFromBands && bg.sky && !st.cardThumbImage.empty())
            ? ctx_.assets.getTexture(st.cardThumbImage, false) : nullptr;
        if (thumbFromBands) {
            render::drawStageThumbScene(st, thumb, unlocked, bg.skyline ? ctx_.cfg.findSkyline(st.sideTheme) : nullptr);
        } else if (thumbTex) {
            DrawTexturePro(*thumbTex,
                           Rectangle{0, 0, static_cast<float>(thumbTex->width), static_cast<float>(thumbTex->height)},
                           Rectangle{std::floor(thumb.x), std::floor(thumb.y), std::floor(thumb.w), thumb.h},
                           Vector2{0, 0}, 0.0f, unlocked ? WHITE : Fade(GRAY, 0.5f));
        } else {
            DrawRectangleGradientV(static_cast<int>(r.x + 14), static_cast<int>(r.y + 84),
                                   static_cast<int>(r.width - 28), 140,
                                   assets::parseHexColor(st.skyTopHex),
                                   assets::parseHexColor(st.skyBotHex));
        }

        DrawTextEx(ctx_.assets.uiFont(), TextFormat("STAGE %d", st.order), Vector2{r.x + 16, r.y + 16}, 18, 1, GOLD);
        DrawTextEx(ctx_.assets.uiFont(), st.name.c_str(), Vector2{r.x + 16, r.y + 44}, 20, 1, unlocked ? WHITE : GRAY);
        DrawTextEx(ctx_.assets.uiFont(), st.vehicleTheme.c_str(), Vector2{r.x + 16, r.y + 244}, 18, 1, SKYBLUE);
        DrawTextEx(ctx_.assets.uiFont(),
                   st.speedLimitKmh >= 900.0f ? "速限：無限制" : TextFormat("速限：%.0f km/h", st.speedLimitKmh),
                   Vector2{r.x + 16, r.y + 280}, 18, 1, LIGHTGRAY);
        DrawTextEx(ctx_.assets.uiFont(), TextFormat("通關距離：%.0f m", st.targetDistanceM),
                   Vector2{r.x + 16, r.y + 312}, 18, 1, LIGHTGRAY);
        DrawTextEx(ctx_.assets.uiFont(), unlocked ? "點擊出發 >>" : "需先通過前一關",
                   Vector2{r.x + 16, r.y + 392}, 22, 1, unlocked ? Color{74, 222, 128, 255} : Color{248, 113, 113, 255});

        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            ctx_.selectedStageIdx = i;
            ctx_.scenes.requestTransition(std::make_unique<StageStandbyScene>(ctx_));
        }
    }
}

// =============================================================================
// StageStandbyScene (3s black-screen standby with center Tips / Meme slot)
// =============================================================================
void StageStandbyScene::onEnter() {
    elapsed_  = 0.0f;
    const auto& st = ctx_.stageAt(ctx_.selectedStageIdx);
    duration_ = std::max(0.5f, st.standbySec);
}

void StageStandbyScene::update(float dt) {
    elapsed_ += dt;
    if (IsKeyPressed(KEY_ESCAPE)) {
        ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
        return;
    }
    if (elapsed_ >= duration_) {
        ctx_.scenes.requestTransition(std::make_unique<TransitionScene>(ctx_));
    }
}

void StageStandbyScene::render() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), BLACK);

    const auto& st = ctx_.stageAt(ctx_.selectedStageIdx);
    const float remain = std::max(0.0f, duration_ - elapsed_);
    const float progress = std::clamp(elapsed_ / duration_, 0.0f, 1.0f);

    const std::string stageTitle = TextFormat("STAGE %d — %s", st.order, st.name.c_str());
    const Vector2 titleSz = MeasureTextEx(ctx_.assets.uiFont(), stageTitle.c_str(), 26, 1.0f);
    DrawTextEx(ctx_.assets.uiFont(), stageTitle.c_str(), Vector2{(W - titleSz.x) * 0.5f, 44.0f}, 26, 1.0f, GOLD);

    // Center reserved area for Tips or Meme image (800 x 400)
    const Rectangle slot{W * 0.5f - 400.0f, 108.0f, 800.0f, 410.0f};
    DrawRectangleRounded(slot, 0.04f, 8, Color{12, 16, 26, 255});
    DrawRectangleRoundedLinesEx(slot, 0.04f, 8, 2.0f, Color{51, 65, 85, 255});

    const Texture2D* memeTex = !st.standbyMemeImage.empty()
        ? ctx_.assets.getTexture(st.standbyMemeImage, false) : nullptr;
    if (memeTex && memeTex->id != 0) {
        const float pad = 16.0f;
        const float maxW = slot.width - pad * 2.0f;
        const float maxH = slot.height - pad * 2.0f;
        const float texAspect = static_cast<float>(memeTex->width) / static_cast<float>(memeTex->height);
        float drawW = maxW, drawH = maxW / texAspect;
        if (drawH > maxH) { drawH = maxH; drawW = maxH * texAspect; }
        const Rectangle dst{slot.x + (slot.width - drawW) * 0.5f, slot.y + (slot.height - drawH) * 0.5f, drawW, drawH};
        DrawTexturePro(*memeTex,
                       Rectangle{0, 0, static_cast<float>(memeTex->width), static_cast<float>(memeTex->height)},
                       dst, Vector2{0, 0}, 0.0f, WHITE);
    } else {
        // Fallback Tips / Meme card using stage tip text until dedicated meme images are supplied
        const char* badge = "TIPS / MEME";
        DrawTextEx(ctx_.assets.uiFont(), badge, Vector2{slot.x + 28.0f, slot.y + 24.0f}, 18, 1.0f, SKYBLUE);
        DrawTextEx(ctx_.assets.uiFont(), st.tip.headline.c_str(), Vector2{slot.x + 28.0f, slot.y + 72.0f}, 30, 1.0f, GOLD);
        drawWrappedText(ctx_.assets.uiFont(), st.tip.memeText, Vector2{slot.x + 28.0f, slot.y + 138.0f}, 24, 1.0f, slot.width - 56.0f, WHITE);
        if (!st.boss.name.empty()) {
            DrawTextEx(ctx_.assets.uiFont(),
                       TextFormat("前方偵測到不明黑影反應：%s", st.boss.threatText.c_str()),
                       Vector2{slot.x + 28.0f, slot.y + 336.0f}, 20, 1.0f, Color{251, 113, 133, 255});
        }
    }

    // 3-second standby countdown bar
    const Rectangle barBg{W * 0.5f - 280.0f, 566.0f, 560.0f, 14.0f};
    DrawRectangleRounded(barBg, 0.5f, 6, Color{30, 41, 59, 255});
    DrawRectangleRounded(Rectangle{barBg.x, barBg.y, barBg.width * progress, barBg.height}, 0.5f, 6, SKYBLUE);

    const std::string status = TextFormat("即將進入關卡情報... %.1fs（[Esc] 返回選關）", remain);
    const Vector2 stSz = MeasureTextEx(ctx_.assets.uiFont(), status.c_str(), 20, 1.0f);
    DrawTextEx(ctx_.assets.uiFont(), status.c_str(), Vector2{(W - stSz.x) * 0.5f, 596.0f}, 20, 1.0f, LIGHTGRAY);
}

// =============================================================================
// TransitionScene (Preserves teammate's manual [Space] start & [Esc] back!)
// =============================================================================
void TransitionScene::update(float dt) {
    loadingElapsed_ += dt;
    if (IsKeyPressed(KEY_ESCAPE)) {
        ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
    } else if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
        ctx_.scenes.requestTransition(std::make_unique<PlayScene>(ctx_, false));
    }
}

void TransitionScene::render() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, ctx_.bgParams().menu, W, H, static_cast<float>(GetTime()), ctx_.virtualMousePos());

    const auto& st = ctx_.stageAt(ctx_.selectedStageIdx);
    const float animT = core::easeOutCubic(std::clamp(loadingElapsed_ / 3.0f, 0.0f, 1.0f));
    const float slideX = (1.0f - animT) * -45.0f;

    DrawRectangleRounded(Rectangle{110, 100, W - 220, H - 200}, 0.06f, 8, Color{15, 23, 42, 240});
    DrawRectangleRoundedLinesEx(Rectangle{110, 100, W - 220, H - 200}, 0.06f, 8, 2.5f, SKYBLUE);

    render::drawPortraitFramed(ctx_.assets, st.tip.portraitPath, Rectangle{146, 136, 320, 390}, slideX);
    DrawTextEx(ctx_.assets.uiFont(), st.tip.speaker.c_str(), Vector2{152, 540}, 22, 1, SKYBLUE);

    DrawTextEx(ctx_.assets.uiFont(), TextFormat("NEXT STAGE %d", st.order), Vector2{505, 146}, 20, 1, GOLD);
    DrawTextEx(ctx_.assets.uiFont(), st.name.c_str(), Vector2{505, 180}, 36, 1, WHITE);
    DrawTextEx(ctx_.assets.uiFont(),
               st.speedLimitKmh >= 900.0f ? "本區速限：無限制（純粹求生）" : TextFormat("本區速限：%.0f km/h", st.speedLimitKmh),
               Vector2{505, 236}, 24, 1, Color{251, 113, 133, 255});

    // Tip box (left-center) + Boss Black Silhouette preview box (right)
    const bool hasBoss = !st.boss.name.empty();
    const float tipW = hasBoss ? 410.0f : 620.0f;
    DrawRectangleRounded(Rectangle{505, 286, tipW, 178}, 0.08f, 6, Color{30, 41, 59, 230});
    DrawRectangleRoundedLinesEx(Rectangle{505, 286, tipW, 178}, 0.08f, 6, 1.5f, GOLD);
    DrawTextEx(ctx_.assets.uiFont(), st.tip.headline.c_str(), Vector2{525, 304}, 22, 1, GOLD);
    drawWrappedText(ctx_.assets.uiFont(), st.tip.memeText, Vector2{525, 348}, 18, 1, tipW - 40.0f, WHITE);

    if (hasBoss) {
        const Rectangle bossBox{932, 286, 193, 178};
        const float auraPulse = 0.55f + 0.35f * std::sin(static_cast<float>(GetTime()) * 5.0f);
        DrawRectangleRounded(bossBox, 0.08f, 6, Color{20, 12, 34, 240});
        DrawRectangleRoundedLinesEx(bossBox, 0.08f, 6, 2.0f, Fade(Color{192, 132, 252, 255}, auraPulse));
        DrawCircle(static_cast<int>(bossBox.x + bossBox.width * 0.5f),
                   static_cast<int>(bossBox.y + 84.0f), 54.0f, Fade(Color{126, 34, 206, 255}, 0.25f * auraPulse));

        const Texture2D* bossTex = !st.boss.spritePath.empty()
            ? ctx_.assets.getTexture(st.boss.spritePath, false) : nullptr;
        if (bossTex && bossTex->id != 0) {
            const float pad = 14.0f;
            const float maxW = bossBox.width - pad * 2.0f;
            const float maxH = 114.0f;
            const float aspect = static_cast<float>(bossTex->width) / static_cast<float>(bossTex->height);
            float dw = maxW, dh = maxW / aspect;
            if (dh > maxH) { dh = maxH; dw = maxH * aspect; }
            const Rectangle dst{bossBox.x + (bossBox.width - dw) * 0.5f, bossBox.y + 24.0f + (maxH - dh) * 0.5f, dw, dh};
            const Color tint = st.boss.silhouetteInIntro ? BLACK : WHITE;
            DrawTexturePro(*bossTex,
                           Rectangle{0, 0, static_cast<float>(bossTex->width), static_cast<float>(bossTex->height)},
                           dst, Vector2{0, 0}, 0.0f, tint);
        } else {
            // Fallback black runner/boss silhouette until sprite asset is placed
            const float cx = bossBox.x + bossBox.width * 0.5f;
            const float cy = bossBox.y + 78.0f;
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy - 26.0f), 16.0f, BLACK);
            DrawRectangleRounded(Rectangle{cx - 18.0f, cy - 8.0f, 36.0f, 44.0f}, 0.3f, 4, BLACK);
            DrawTextEx(ctx_.assets.uiFont(), "???", Vector2{cx - 16.0f, cy - 34.0f}, 18, 1, Fade(PURPLE, 0.85f));
        }

        DrawTextEx(ctx_.assets.uiFont(), "BOSS", Vector2{bossBox.x + 12.0f, bossBox.y + 8.0f}, 14, 1, Color{216, 180, 254, 255});
        DrawTextEx(ctx_.assets.uiFont(), st.boss.name.c_str(), Vector2{bossBox.x + 12.0f, bossBox.y + 144.0f}, 18, 1, Color{251, 113, 133, 255});
    }

    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{505, 500, 200, 54}, "返回選關 [Esc]", Color{51, 65, 85, 240}, LIGHTGRAY, WHITE, 20)) {
        ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{890, 500, 235, 54}, "出發 [Space]", SKYBLUE, WHITE, BLACK, 22)) {
        ctx_.scenes.requestTransition(std::make_unique<PlayScene>(ctx_, false));
    }
    const float startPulse = 0.7f + 0.3f * std::sin(static_cast<float>(GetTime()) * 4.0f);
    DrawTextEx(ctx_.assets.uiFont(), "按 [Space] 開始", Vector2{505, 574}, 20, 1, Fade(WHITE, startPulse));
}

// =============================================================================
// ResultScene (Preserves teammate's Mode/ID line!)
// =============================================================================
void ResultScene::update(float) {}

void ResultScene::render() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    render::drawMenuParallaxBg(ctx_.assets, ctx_.cfg.background, ctx_.bgParams().menu, W, H, static_cast<float>(GetTime()), ctx_.virtualMousePos());

    const auto& st = ctx_.stageAt(ctx_.selectedStageIdx);
    const auto& rs = ctx_.lastRunStats;
    const bool isWin = (rs.outcome == sim::RunOutcome::Completed);

    DrawRectangleRounded(Rectangle{160, 60, W - 320, H - 120}, 0.05f, 8, Color{15, 23, 42, 245});
    DrawRectangleRoundedLinesEx(Rectangle{160, 60, W - 320, H - 120}, 0.05f, 8, 3.0f,
                                isWin ? Color{52, 211, 153, 255} : Color{251, 113, 133, 255});

    DrawTextEx(ctx_.assets.uiFont(), sim::outcomeHeadline(rs.outcome).c_str(),
               Vector2{196, 84}, 26, 1, isWin ? Color{52, 211, 153, 255} : Color{251, 113, 133, 255});
    DrawTextEx(ctx_.assets.uiFont(), sim::outcomeDetail(rs.outcome).c_str(), Vector2{196, 120}, 18, 1, LIGHTGRAY);
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("交通違規與事故鑑定報告 — Stage %d：%s", st.order, st.name.c_str()),
               Vector2{196, 158}, 28, 1, WHITE);
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("綜合駕駛稱號：%s", ctx_.lastTitleBadge.c_str()), Vector2{196, 202}, 24, 1, GOLD);

    DrawTextEx(ctx_.assets.uiFont(), TextFormat("最終積分：%d", rs.score), Vector2{196, 256}, 24, 1, SKYBLUE);
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("行駛時間 / 距離：%.1f s / %.0f m", rs.elapsedSec, rs.distanceM), Vector2{196, 296}, 22, 1, WHITE);
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("超速與違規罰單：%d 張 ($%d)", rs.tickets, rs.finesNtd), Vector2{196, 336}, 22, 1, Color{251, 113, 133, 255});
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("極限擦彈 (Graze)：%d 次", rs.grazeCount), Vector2{196, 376}, 22, 1, GOLD);
    DrawTextEx(ctx_.assets.uiFont(), TextFormat("腳踏車 / 行人傷亡：%d 人 ｜ 保育類動物傷亡：%d 隻", rs.softCasualties, rs.animalCasualties),
               Vector2{196, 416}, 22, 1, ORANGE);

    if (rs.animalCasualties > 0) {
        DrawTextEx(ctx_.assets.uiFont(), "特別備註：因保育類動物傷亡數大於 0，動保團體已介入調查！", Vector2{196, 466}, 20, 1, YELLOW);
    }
    DrawTextEx(ctx_.assets.uiFont(),
               TextFormat("模式：%s ｜ ID：%s", rs.mode == sim::GameMode::Villain ? "惡棍三寶" : "正常防禦", ctx_.playerIdBuf),
               Vector2{196, 508}, 18, 1, Color{148, 163, 184, 255});

    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{196, 548, 210, 56}, "回關卡選擇", Color{51, 65, 85, 240}, LIGHTGRAY, WHITE, 22)) {
        ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
    }
    if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{430, 548, 210, 56}, "再挑戰一次", SKYBLUE, WHITE, BLACK, 22)) {
        ctx_.scenes.requestTransition(std::make_unique<StageStandbyScene>(ctx_));
    }
    if (isWin && ctx_.selectedStageIdx < static_cast<int>(ctx_.cfg.stages.size()) - 1) {
        if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{664, 548, 240, 56}, "挑戰下一關 >>", Color{16, 185, 129, 255}, WHITE, BLACK, 22)) {
            ctx_.selectedStageIdx++;
            ctx_.scenes.requestTransition(std::make_unique<StageStandbyScene>(ctx_));
        }
    }
}

} // namespace gta::scenes
