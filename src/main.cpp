#include <raylib.h>
#include <rlImGui.h>
#include <imgui.h>
#include <entt/entt.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "assets/AssetManager.hpp"
#include "audio/AudioManager.hpp"
#include "config/ConfigLoader.hpp"
#include "config/GameConfig.hpp"
#include "config/LeaderboardIO.hpp"
#include "core/Easing.hpp"
#include "core/FixedTimestep.hpp"
#include "core/Utf8Codepoints.hpp"
#include "render/BackgroundLayout.hpp"
#include "render/ParticleSystem.hpp"
#include "render/ScorePopup.hpp"
#include "render/SpriteRenderer.hpp"
#include "sim/CarPhysics.hpp"
#include "sim/CollisionSystem.hpp"
#include "sim/MovementAI.hpp"
#include "sim/Projection.hpp"
#include "sim/PursuitSystem.hpp"
#include "sim/ScoringRules.hpp"
#include "sim/TrackSystem.hpp"
#include "sim/TutorialSystem.hpp"
#include "ui/DebugPanel.hpp"

namespace {

enum class AppScene {
    TitleMenu,
    HelpScreen,
    IdInput,
    Leaderboard,
    MapSelect,
    TransitionLoading,
    Playing,
    EndingBanner,
    ResultReport
};

struct TransformRoad {
    float laneX  = 0.0f;
    float zRel   = 50.0f;
    float speedZ = 0.0f;
};

struct ObstacleComp {
    std::string defId;
    bool isHard            = false;
    bool isProtectedAnimal = false;
    bool grazed            = false;
    bool hit               = false;
    std::string state      = "idle";
    gta::sim::ObstacleMotionState motion{};
};

struct PowerupComp {
    std::string type;
};

struct CrosswalkComp {
    bool resolved = false;
};

struct BulletComp {
    float laneX = 0.0f;
    float zRel  = 50.0f;
    float vx    = 0.0f;
    float vz    = 14.0f;
    Color color = Color{244, 63, 94, 255};
};

struct RoadsidePropComp {
    std::string themeId;
};

struct DrawableSortItem {
    entt::entity entity;
    float zRel;
    int kind; // 0=prop, 1=obstacle, 2=powerup, 3=crosswalk
};

std::string readFileUtf8(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

bool uiButton(const Font& font, Rectangle rect, const char* label, Color bg, Color border, Color textCol = WHITE, float fontSize = 22.0f) {
    const Vector2 mouse = GetMousePosition();
    const bool hover = CheckCollisionPointRec(mouse, rect);
    const Color fill = hover ? ColorBrightness(bg, 0.22f) : bg;
    DrawRectangleRounded(rect, 0.18f, 8, fill);
    DrawRectangleRoundedLinesEx(rect, 0.18f, 8, hover ? 3.0f : 2.0f, hover ? YELLOW : border);
    const Vector2 sz = MeasureTextEx(font, label, fontSize, 1.0f);
    DrawTextEx(font, label,
               Vector2{rect.x + (rect.width - sz.x) * 0.5f, rect.y + (rect.height - sz.y) * 0.5f},
               fontSize, 1.0f, textCol);
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

void loadStageTrack(gta::sim::TrackSystem& track, const gta::config::StageDef& stage) {
    std::vector<gta::sim::TrackSegment> segs;
    for (const auto& s : stage.trackSegments) {
        segs.push_back(gta::sim::TrackSegment{s.lengthM, s.curvature});
    }
    if (segs.empty()) {
        segs.push_back(gta::sim::TrackSegment{150.0f, stage.curveIntensity});
    }
    track.setSegments(std::move(segs));
}

/// 每幀組一次：有效開關 = 設定檔 background.enable_* AND Debug 面板勾選。
struct BackgroundParams {
    bool sky    = false;
    bool ground = false;
    bool menu   = false;
};

void drawMenuParallaxBg(gta::assets::AssetManager& assets, const gta::config::BackgroundConfig& bgCfg,
                        bool useMenuImage, float W, float H, float timeSec) {
    const Texture2D* bgTex = (useMenuImage && !bgCfg.menuImage.empty())
        ? assets.getTexture(bgCfg.menuImage, false) : nullptr;
    Color gridCol{56, 189, 248, 48};
    if (bgTex) {
        DrawTexturePro(*bgTex, Rectangle{0, 0, static_cast<float>(bgTex->width), static_cast<float>(bgTex->height)},
                       Rectangle{0, 0, W, H}, Vector2{0, 0}, 0.0f, WHITE);
        gridCol.a = 28;   // 網格保留當疊層但調淡
    } else {
        DrawRectangleGradientV(0, 0, static_cast<int>(W), static_cast<int>(H), Color{9, 13, 22, 255}, Color{30, 41, 59, 255});
    }
    const Vector2 m = GetMousePosition();
    const float ox = -((m.x / W) - 0.5f) * 36.0f;
    const float oy = -((m.y / H) - 0.5f) * 18.0f;
    for (int i = -6; i <= 6; ++i) {
        DrawLineEx(Vector2{W * 0.5f + ox + i * 38.0f, 340.0f + oy},
                   Vector2{W * 0.5f + ox * 1.8f + i * 260.0f, H}, 1.5f, gridCol);
    }
    for (int j = 0; j < 10; ++j) {
        const float phase = std::fmod(static_cast<float>(j) / 10.0f + timeSec * 0.18f, 1.0f);
        const float y = 340.0f + oy + std::pow(phase, 1.8f) * (H - 340.0f);
        DrawLineEx(Vector2{0.0f, y}, Vector2{W, y}, 1.5f, gridCol);
    }
}

void drawOutRunRoadLUT(
    gta::assets::AssetManager& assets,
    const gta::render::BackgroundLayout& layout,
    const BackgroundParams& bg,
    const gta::sim::RoadGeometry& geo,
    const gta::config::StageDef& stage,
    float distanceM,
    const gta::sim::RoadCurveLUT& lut,
    bool showFinishLine,
    float finishZRel
) {
    const int W = static_cast<int>(geo.viewportW);
    const int H = static_cast<int>(geo.viewportH);
    const int horizonY = static_cast<int>(geo.horizonY);

    const Texture2D* sky = (bg.sky && !stage.skyImage.empty())
        ? assets.getTexture(stage.skyImage, false,
                            gta::assets::TexFilter::Bilinear, gta::assets::TexWrap::Repeat)
        : nullptr;
    if (sky) {
        const auto win = layout.skyWindow(static_cast<float>(sky->width), static_cast<float>(sky->height),
                                          distanceM, lut.offsetAtP(0.0f),
                                          stage.skyScrollRate, stage.skyParallaxFactor);
        // tiled 時 src.x + src.w 可能 > texW：紋理為 REPEAT，一次繪製即可
        DrawTexturePro(*sky,
                       Rectangle{win.src.x, win.src.y, win.src.w, win.src.h},
                       Rectangle{win.dst.x, win.dst.y, win.dst.w, win.dst.h},
                       Vector2{0, 0}, 0.0f, WHITE);
    } else {
        DrawRectangleGradientV(0, 0, W, horizonY,
                               gta::assets::parseHexColor(stage.skyTopHex),
                               gta::assets::parseHexColor(stage.skyBotHex));
    }

    const Color groundCol = (stage.sideTheme == "desert_storm")
        ? Color{92, 64, 40, 255}
        : Color{28, 38, 46, 255};
    DrawRectangle(0, horizonY, W, H - horizonY, groundCol);

    const Color roadColA = gta::assets::parseHexColor(stage.roadHex);
    const Color roadColB = Color{38, 43, 52, 255};
    constexpr int kStrips = 56;

    for (int i = 0; i < kStrips; ++i) {
        const float p0 = static_cast<float>(i) / static_cast<float>(kStrips);   // band 仍需 p0 → zRelFromP(p0)
        const auto strip = gta::render::roadStrip(geo, lut, i, kStrips);
        const float y0 = strip.yTop,  y1 = strip.yBot;
        const float rw0 = strip.rwTop, rw1 = strip.rwBot;
        const float cx0 = strip.cxTop, cx1 = strip.cxBot;

        const float worldZ = distanceM + geo.zRelFromP(p0);
        const int band = static_cast<int>(std::floor(worldZ * 0.28f)) & 1;
        const Color curbCol = (band == 0) ? Color{220, 38, 38, 255} : Color{241, 245, 249, 255};
        const Color asphaltCol = (band == 0) ? roadColA : roadColB;

        auto drawTrap = [](float x0L, float x0R, float yTop, float x1L, float x1R, float yBot, Color col) {
            DrawTriangle(Vector2{x0L, yTop}, Vector2{x1L, yBot}, Vector2{x1R, yBot}, col);
            DrawTriangle(Vector2{x0L, yTop}, Vector2{x1R, yBot}, Vector2{x0R, yTop}, col);
        };

        drawTrap(cx0 - rw0 * 0.54f, cx0 + rw0 * 0.54f, y0, cx1 - rw1 * 0.54f, cx1 + rw1 * 0.54f, y1, curbCol);
        drawTrap(cx0 - rw0 * 0.50f, cx0 + rw0 * 0.50f, y0, cx1 - rw1 * 0.50f, cx1 + rw1 * 0.50f, y1, asphaltCol);
        drawTrap(cx0 - 3.0f, cx0 + 3.0f, y0, cx1 - 3.0f, cx1 + 3.0f, y1, Color{250, 204, 21, 255});

        if (band == 0) {
            drawTrap(cx0 - rw0 * 0.25f - 2.0f, cx0 - rw0 * 0.25f + 2.0f, y0,
                     cx1 - rw1 * 0.25f - 2.0f, cx1 - rw1 * 0.25f + 2.0f, y1, Color{226, 232, 240, 255});
            drawTrap(cx0 + rw0 * 0.25f - 2.0f, cx0 + rw0 * 0.25f + 2.0f, y0,
                     cx1 + rw1 * 0.25f - 2.0f, cx1 + rw1 * 0.25f + 2.0f, y1, Color{226, 232, 240, 255});
        }
    }

    // Checkered Finish Line when approaching target distance!
    if (showFinishLine && finishZRel > 0.6f && finishZRel < 60.0f) {
        const auto fp = geo.projectWithLUT(0.0f, finishZRel, lut);
        const int cols = 12;
        const float cellW = fp.roadW / static_cast<float>(cols);
        const float cellH = std::max(6.0f, 18.0f * fp.scale);
        for (int r = 0; r < 2; ++r) {
            for (int c = 0; c < cols; ++c) {
                const Color col = ((r + c) % 2 == 0) ? WHITE : Color{15, 23, 42, 255};
                DrawRectangle(static_cast<int>(fp.screenX - fp.roadW * 0.5f + c * cellW),
                              static_cast<int>(fp.screenY - (2 - r) * cellH),
                              static_cast<int>(cellW + 1.0f),
                              static_cast<int>(cellH + 1.0f), col);
            }
        }
    }
}

/// GPS 小地圖的範圍；繪製與教學解鎖提示外框共用，避免兩處各寫一份數字。
Rectangle gpsRect(float viewportW) {
    const float w = 290.0f;
    return Rectangle{viewportW * 0.5f - w * 0.5f, 14.0f, w, 96.0f};
}

void drawTopGpsMinimap(
    const gta::assets::AssetManager& assets,
    const entt::registry& registry,
    const gta::sim::CarState& car,
    const gta::sim::PursuitState& pursuit,
    const gta::config::StageDef& stage,
    bool isTutorial,
    float viewportW
) {
    const Rectangle gpsR = gpsRect(viewportW);
    const float gpsW = gpsR.width;
    const float gpsH = gpsR.height;
    const float gpsX = gpsR.x;
    const float gpsY = gpsR.y;

    DrawRectangle(static_cast<int>(gpsX), static_cast<int>(gpsY), static_cast<int>(gpsW), static_cast<int>(gpsH), Color{15, 23, 42, 228});
    DrawRectangleLines(static_cast<int>(gpsX), static_cast<int>(gpsY), static_cast<int>(gpsW), static_cast<int>(gpsH),
                       pursuit.active ? RED : Color{244, 114, 182, 255});

    DrawTextEx(assets.uiFont(),
               isTutorial ? "4 線道 GPS（教學練習場）"
                          : TextFormat("4 線道 GPS (%.0f / %.0f m)", car.distanceM, stage.targetDistanceM),
               Vector2{gpsX + 34.0f, gpsY + 4.0f}, 16, 1, Color{203, 213, 225, 255});

    for (int l = 1; l < 4; ++l) {
        const float lx = gpsX + static_cast<float>(l) * (gpsW * 0.25f);
        DrawLine(static_cast<int>(lx), static_cast<int>(gpsY + 24), static_cast<int>(lx), static_cast<int>(gpsY + gpsH - 6), Color{148, 163, 184, 80});
    }

    for (auto e : registry.view<const TransformRoad, const ObstacleComp>()) {
        const auto& tr = registry.get<const TransformRoad>(e);
        const auto& ob = registry.get<const ObstacleComp>(e);
        if (tr.zRel > 0.0f && tr.zRel < 56.0f) {
            const float mx = gpsX + ((tr.laneX + 2.0f) / 4.0f) * gpsW;
            const float my = gpsY + gpsH - 12.0f - (tr.zRel / 56.0f) * (gpsH - 36.0f);
            DrawCircle(static_cast<int>(mx), static_cast<int>(my), ob.isHard ? 5.0f : 3.5f, ob.isHard ? RED : ORANGE);
        }
    }
    for (auto e : registry.view<const TransformRoad, const PowerupComp>()) {
        const auto& tr = registry.get<const TransformRoad>(e);
        if (tr.zRel > 0.0f && tr.zRel < 56.0f) {
            const float mx = gpsX + ((tr.laneX + 2.0f) / 4.0f) * gpsW;
            const float my = gpsY + gpsH - 12.0f - (tr.zRel / 56.0f) * (gpsH - 36.0f);
            DrawCircle(static_cast<int>(mx), static_cast<int>(my), 4.5f, GOLD);
        }
    }

    const float px = gpsX + ((car.laneX + 2.0f) / 4.0f) * gpsW;
    DrawCircle(static_cast<int>(px), static_cast<int>(gpsY + gpsH - 12.0f), 5.5f, SKYBLUE);

    if (pursuit.active) {
        const float polX = gpsX + ((pursuit.policeLaneX + 2.0f) / 4.0f) * gpsW;
        const Color siren = (static_cast<int>(pursuit.sirenPhase) % 2 == 0) ? RED : BLUE;
        DrawCircle(static_cast<int>(polX), static_cast<int>(gpsY + gpsH - 4.0f), 5.0f, siren);
    }
}

/// Top Pursuit Radar Bar + Rearview Mirror HUD so the player clearly sees how close the police are!
void drawPursuitRadarAndMirror(
    gta::assets::AssetManager& assets,
    const gta::sim::PursuitState& pursuit,
    float viewportW
) {
    if (!pursuit.active) return;

    const float barW = 360.0f;
    const float barH = 44.0f;
    const float barX = viewportW * 0.5f - barW * 0.5f;
    const float barY = 116.0f;
    const Color sirenCol = (static_cast<int>(pursuit.sirenPhase) % 2 == 0) ? RED : Color{56, 189, 248, 255};

    DrawRectangleRounded(Rectangle{barX, barY, barW, barH}, 0.2f, 6, Color{15, 23, 42, 232});
    DrawRectangleRoundedLinesEx(Rectangle{barX, barY, barW, barH}, 0.2f, 6, 2.0f, sirenCol);

    const char* phaseLabel = (pursuit.phase == gta::sim::PursuitPhase::Intercepting)
        ? "校警切入前方攔截中！"
        : (pursuit.phase == gta::sim::PursuitPhase::Overtaking
               ? TextFormat("校警並排超車！距離 %.1f m", pursuit.distanceBehindM)
               : TextFormat("校警後方逼近：%.1f m（36m 甩開）", pursuit.distanceBehindM));
    DrawTextEx(assets.uiFont(), phaseLabel, Vector2{barX + 14.0f, barY + 4.0f}, 17, 1, sirenCol);

    // Distance progress bar (0m = caught on right, 36m = escaped on left)
    const float trackX = barX + 14.0f;
    const float trackY = barY + 27.0f;
    const float trackW = barW - 28.0f;
    DrawRectangle(static_cast<int>(trackX), static_cast<int>(trackY), static_cast<int>(trackW), 10, Color{51, 65, 85, 255});
    const float closeness = 1.0f - std::clamp(pursuit.distanceBehindM / 36.0f, 0.0f, 1.0f);
    DrawRectangle(static_cast<int>(trackX), static_cast<int>(trackY), static_cast<int>(trackW * closeness), 10,
                  closeness > 0.75f ? RED : ORANGE);
    // Police icon moving right toward Player icon at right end
    DrawCircle(static_cast<int>(trackX + trackW * closeness), static_cast<int>(trackY + 5.0f), 6.0f, sirenCol);
    DrawCircle(static_cast<int>(trackX + trackW), static_cast<int>(trackY + 5.0f), 6.0f, Color{74, 222, 128, 255});

    // Rearview Mirror mini-window when police is Chasing behind (8m..28m)
    if (pursuit.phase == gta::sim::PursuitPhase::Chasing && pursuit.distanceBehindM < 28.0f) {
        const Rectangle mir{viewportW * 0.5f - 84.0f, barY + 50.0f, 168.0f, 62.0f};
        DrawRectangleRounded(mir, 0.2f, 6, Color{15, 23, 42, 225});
        DrawRectangleRoundedLinesEx(mir, 0.2f, 6, 2.0f, sirenCol);
        DrawTextEx(assets.uiFont(), "後視鏡", Vector2{mir.x + 8.0f, mir.y + 4.0f}, 14, 1, LIGHTGRAY);

        if (const Texture2D* polTex = assets.getTexture("assets/sprites/obs_police_pursuit.png", false)) {
            const float mScale = std::clamp(1.0f - (pursuit.distanceBehindM / 28.0f), 0.25f, 0.95f);
            const float dw = 92.0f * mScale;
            const float dh = 68.0f * mScale;
            DrawTexturePro(*polTex,
                           Rectangle{0, 0, static_cast<float>(polTex->width), static_cast<float>(polTex->height)},
                           Rectangle{mir.x + mir.width * 0.5f - dw * 0.5f, mir.y + mir.height - dh + 4.0f, dw, dh},
                           Vector2{0, 0}, 0.0f, WHITE);
        }
    }
}

/// Visual Help & Controls Overlay (used both from Title Menu [H] and In-Game Pause [H]/[Esc]).
void drawHelpOverlay(
    gta::assets::AssetManager& assets,
    float W,
    float H,
    bool isInGamePause,
    bool& outClose,
    bool& outReturnToMenu,
    bool& outRestart // 只有 isInGamePause 時才可能為 true
) {
    outClose = false;
    outReturnToMenu = false;
    outRestart = false;

    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Color{9, 13, 22, 228});
    const Rectangle panel{90.0f, 44.0f, W - 180.0f, H - 88.0f};
    DrawRectangleRounded(panel, 0.04f, 8, Color{15, 23, 42, 248});
    DrawRectangleRoundedLinesEx(panel, 0.04f, 8, 2.5f, SKYBLUE);

    DrawTextEx(assets.uiFont(),
               isInGamePause ? "遊戲暫停 — 操作與道具說明" : "操作說明、道具圖鑑與通關規則",
               Vector2{panel.x + 32, panel.y + 24}, 32, 1, GOLD);

    // Left column: Keybinds & 4 End Conditions
    DrawTextEx(assets.uiFont(), "【基本操作鍵位】", Vector2{panel.x + 32, panel.y + 78}, 22, 1, SKYBLUE);
    DrawTextEx(assets.uiFont(), "• A / D 或 ← / →：平滑切換 4 線道（帶車身側傾）", Vector2{panel.x + 36, panel.y + 112}, 19, 1, WHITE);
    DrawTextEx(assets.uiFont(), "• W / S 或 ↑ / ↓：加速 / 煞車（紅燈斑馬線前停讓 +1000）", Vector2{panel.x + 36, panel.y + 142}, 19, 1, WHITE);
    DrawTextEx(assets.uiFont(), "• Shift + A/D：飄移集氣（藍→橘→粉紅火花放開加速！）", Vector2{panel.x + 36, panel.y + 172}, 19, 1, Color{250, 204, 21, 255});
    DrawTextEx(assets.uiFont(), "• Space 空白鍵：發射「大聲公」震飛路障、清彈幕並逼退校警！", Vector2{panel.x + 36, panel.y + 202}, 19, 1, Color{74, 222, 128, 255});
    DrawTextEx(assets.uiFont(), "• H / Esc：暫停並查閱本說明 ｜ M：靜音 ｜ F1：調參面板", Vector2{panel.x + 36, panel.y + 232}, 19, 1, LIGHTGRAY);

    DrawTextEx(assets.uiFont(), "【4 種明確的通關與結束條件】", Vector2{panel.x + 32, panel.y + 286}, 22, 1, SKYBLUE);
    DrawTextEx(assets.uiFont(), "1. COMPLETED（通關）：衝過終點黑白格線，自動解鎖下一關！", Vector2{panel.x + 36, panel.y + 320}, 19, 1, Color{74, 222, 128, 255});
    DrawTextEx(assets.uiFont(), "2. CAUGHT（遭攔停）：校警從後並排超車並切到正前方攔下。", Vector2{panel.x + 36, panel.y + 350}, 19, 1, Color{251, 113, 133, 255});
    DrawTextEx(assets.uiFont(), "3. CRASHED（損毀）：連續撞擊公車／貨車導致 HP 歸零。", Vector2{panel.x + 36, panel.y + 380}, 19, 1, ORANGE);
    DrawTextEx(assets.uiFont(), "4. STALLED（熄火）：非紅燈狀態停車超過 2.5 秒警告倒數。", Vector2{panel.x + 36, panel.y + 410}, 19, 1, YELLOW);

    // Right column: Visual Item & Pursuer Gallery using real Nano Banana sprites
    const float rx = panel.x + 630.0f;
    DrawTextEx(assets.uiFont(), "【道具與追捕者識別】", Vector2{rx, panel.y + 78}, 22, 1, SKYBLUE);

    auto drawIconRow = [&](const char* path, float y, const char* title, const char* desc, Color col) {
        DrawRectangleRounded(Rectangle{rx, y, 430, 86}, 0.14f, 6, Color{30, 41, 59, 220});
        if (const Texture2D* tex = assets.getTexture(path, false)) {
            const float sc = std::min(68.0f / static_cast<float>(tex->width), 68.0f / static_cast<float>(tex->height));
            const float dw = static_cast<float>(tex->width) * sc;
            const float dh = static_cast<float>(tex->height) * sc;
            DrawTexturePro(*tex, Rectangle{0, 0, static_cast<float>(tex->width), static_cast<float>(tex->height)},
                           Rectangle{rx + 12 + (68 - dw) * 0.5f, y + 9 + (68 - dh) * 0.5f, dw, dh}, Vector2{0, 0}, 0.0f, WHITE);
        }
        DrawTextEx(assets.uiFont(), title, Vector2{rx + 92, y + 14}, 20, 1, col);
        DrawTextEx(assets.uiFont(), desc, Vector2{rx + 92, y + 46}, 17, 1, LIGHTGRAY);
    };

    drawIconRow("assets/sprites/item_megaphone.png", panel.y + 114, "大聲公（按 Space 發射）", "震飛前方違停、清空彈幕並擊退校警！", GOLD);
    drawIconRow("assets/sprites/item_guai_guai.png", panel.y + 212, "綠色乖乖（自動護盾 +1）", "抵銷一次公車／貨車致命撞擊", Color{74, 222, 128, 255});
    drawIconRow("assets/sprites/obs_police_pursuit.png", panel.y + 310, "追捕校警（超車攔截者）", "超速或惡棍連撞會引來追捕，需甩開！", Color{251, 113, 133, 255});

    // Bottom buttons
    if (uiButton(assets.uiFont(), Rectangle{panel.x + 32, panel.y + panel.height - 76, 260, 52},
                 isInGamePause ? "繼續遊戲 [H / Esc]" : "返回主選單 [Esc]", Color{2, 132, 199, 255}, SKYBLUE, WHITE, 21)) {
        outClose = true;
    }
    if (isInGamePause) {
        if (uiButton(assets.uiFont(), Rectangle{panel.x + 314, panel.y + panel.height - 76, 220, 52},
                     "重新開始", Color{180, 83, 9, 245}, GOLD, WHITE, 21)) {
            outRestart = true;
        }
        if (uiButton(assets.uiFont(), Rectangle{panel.x + 554, panel.y + panel.height - 76, 220, 52},
                     "放棄並回選關", Color{190, 18, 60, 240}, Color{251, 113, 133, 255}, WHITE, 20)) {
            outReturnToMenu = true;
        }
    }
}

// Dear ImGui 1.92+ 起，AddFontDefault() 會依 (style.FontSizeBase * FontScaleMain *
// FontScaleDpi * io.DisplayFramebufferScale) 是否 >= 15px 決定載入 bitmap 或 vector
// 內建字型，並在第 2 幀重算一次做一致性檢查。
// 本專案在 rlImGuiSetup() 之後把 io.FontDefault 換成 18px 的 CJK 字型，使
// style.FontSizeBase 從「未設定（預設 13px）」變成 18px，啟發式結果由 false 翻成
// true，因此 Debug 版會觸發：
//   Assertion ... "AddFontDefault() font selection heuristic parameters changed ..."
// 官方建議（imgui.h:3834 註解）自行決定並明確呼叫 AddFontDefaultVector()/Bitmap()，
// 如此 Builder->LoadedFontDefaultAsVector 維持 -1，一致性檢查會被跳過。
// 數值完全沿用 rlImGui 預設行為，只把「啟發式」換成「明確指定」。
void loadImGuiDefaultFont() {
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.SizePixels = 13.0f;
#if !defined(__APPLE__)
    // 與 rlImGui 內部 GetDisplayScale() 等價（raylib 5.5 只有 GetWindowScaleDPI）
    const float dpiScale = GetWindowScaleDPI().y;
    if (!IsWindowState(FLAG_WINDOW_HIGHDPI))
        cfg.SizePixels = ceilf(cfg.SizePixels * dpiScale);
    cfg.ExtraSizeScale = dpiScale;
#endif
    cfg.PixelSnapH = true;
    io.Fonts->AddFontDefaultVector(&cfg);   // 明確指定 vector 字型，跳過啟發式
}

} // namespace

int main() {
    spdlog::set_level(spdlog::level::info);
    spdlog::info("Starting Grand Taipei Auto M4 (Complete Experience + Tutorial + Overtake Pursuit)");

    gta::config::ConfigLoader configLoader("assets/config/game_config.json");
    gta::config::GameConfig cfg;
    std::string cfgErr;
    if (!configLoader.load(cfg, cfgErr)) {
        spdlog::warn("Config load fallback: {}", cfgErr);
    }

    gta::config::LeaderboardIO leaderboardIO("assets/config/leaderboard.json");
    gta::config::SaveProfile profile;
    leaderboardIO.loadOrSeedDefaults(profile);

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(cfg.viewport.width, cfg.viewport.height, cfg.title.c_str());
    SetTargetFPS(cfg.viewport.fps);
    SetExitKey(KEY_NULL); // Reserve Esc for Pause/Help & Back navigation!
    rlImGuiSetLoadFontsCallback(loadImGuiDefaultFont); // 取代 rlImGui 內建的 AddFontDefault() 啟發式
    rlImGuiSetup(true);

    gta::core::Utf8CodepointCollector cpCollector;
    cpCollector.addUtf8(configLoader.readRawText());
    cpCollector.addUtf8(readFileUtf8("assets/config/leaderboard.json"));
    cpCollector.addUtf8(readFileUtf8("assets/fonts/ui_charset.txt"));

    gta::assets::AssetManager assets;
    if (assets.loadCjkFont(cfg.font.primaryTtf, cfg.font.baseSize, cpCollector.toVector())) {
        spdlog::info("Verified CJK font loaded: {} ({} glyphs)", assets.activeFontPath(), cpCollector.count());
        ImGuiIO& io = ImGui::GetIO();
        ImFont* cjkImFont = io.Fonts->AddFontFromFileTTF(
            assets.activeFontPath().c_str(), 18.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull()
        );
        if (cjkImFont) io.FontDefault = cjkImFont;
    } else {
        spdlog::error("CJK font load failed! Check assets/fonts/NotoSansTC-Bold.ttf");
    }

    gta::audio::AudioManager audio;
    audio.init("assets/audio");

    gta::config::VisualEntitySpec policeVisual{};
    policeVisual.worldWidthLanes = 0.92f;
    policeVisual.hitboxHalfLane  = 0.35f;
    policeVisual.sprite.path     = "assets/sprites/obs_police_pursuit.png";
    policeVisual.sprite.frameW   = 320;
    policeVisual.sprite.frameH   = 240;

    gta::config::VisualEntitySpec guaiGuaiVisual{};
    guaiGuaiVisual.worldWidthLanes = 0.36f;
    guaiGuaiVisual.hitboxHalfLane  = 0.26f;
    guaiGuaiVisual.sprite.path     = "assets/sprites/item_guai_guai.png";
    guaiGuaiVisual.sprite.frameW   = 96;
    guaiGuaiVisual.sprite.frameH   = 96;

    gta::config::VisualEntitySpec megaphoneVisual{};
    megaphoneVisual.worldWidthLanes = 0.36f;
    megaphoneVisual.hitboxHalfLane  = 0.26f;
    megaphoneVisual.sprite.path     = "assets/sprites/item_megaphone.png";
    megaphoneVisual.sprite.frameW   = 96;
    megaphoneVisual.sprite.frameH   = 96;

    AppScene scene = AppScene::TitleMenu;
    int selectedStageIdx = 0;
    int lbStageIdx       = 0;
    gta::sim::GameMode selectedMode = gta::sim::GameMode::Normal;
    char playerIdBuf[48] = {};
    std::strncpy(playerIdBuf, profile.lastPlayerId.c_str(), sizeof(playerIdBuf) - 1);

    gta::core::FixedTimestep timestep(1.0 / 60.0);
    gta::sim::RoadGeometry roadGeo;
    gta::sim::TrackSystem track;
    gta::sim::CarState car;
    gta::sim::RunStats runStats;
    gta::sim::PursuitState pursuit;
    gta::sim::TutorialState tutorial;
    gta::render::ParticleSystem particles(256);
    gta::ui::M1DebugState debugUi;
    debugUi.visible = false;

    entt::registry registry;
    std::vector<BulletComp> bullets;

    bool isPausedHelp      = false;
    bool pendingRestart    = false; // 暫停選單按下「重新開始」後，下一幀 update 開頭才真正重開（不在繪製階段改場景）
    float endingBannerTimer = 0.0f;
    std::string lastTitleBadge;
    float loadingElapsed   = 0.0f; // loading 畫面已停留秒數；只驅動滑入動畫，不再自動發車
    float hotReloadTimer   = 0.0f;
    float spawnTimer       = 1.0f;
    float crosswalkTimer   = 11.0f;
    bool isRedLight        = false;
    float redLightTimer    = 0.0f;
    float propSpawnAccum   = 0.0f;
    float speedFlashTimer  = 0.0f;
    float speedCamCooldown = 0.0f;
    float stallTimer       = 0.0f;
    std::string toastText;
    float toastTtl         = 0.0f;
    std::vector<gta::render::ScorePopup> scorePopups; // B1：加扣分浮動跳字
    float scoreBounceSec   = 0.0f;                    // B1：分數面板彈跳剩餘秒數
    bool scoreBounceNegative = false;                 // 最近一次是扣分（彈跳時閃紅而不是閃白）
    gta::sim::RoadCurveLUT frameCurveLUT{};

    auto pushToast = [&](const std::string& msg, float dur = 1.8f) {
        toastText = msg;
        toastTtl  = dur;
    };

    // B1：一次性加扣分事件的視覺回饋。delta 用「事件前後的實際分數差」（扣分被夾在 0 時會小於 500，為 0 則不顯示）。
    // 不要對每幀累積的距離分數呼叫，否則分數面板會一直彈。
    auto onScoreEvent = [&](int delta, int combo = 0) {
        if (delta == 0) return;
        const auto anchor = roadGeo.projectWithLUT(car.laneX, 1.15f, frameCurveLUT);
        gta::render::pushScorePopup(scorePopups, anchor.screenX, anchor.screenY - 110.0f, delta, combo);
        scoreBounceSec      = gta::render::kScoreBounceSec;
        scoreBounceNegative = (delta < 0);
    };

    auto getStage = [&](int idx) -> const gta::config::StageDef& {
        static const gta::config::StageDef kFallback{};
        if (cfg.stages.empty()) return kFallback;
        return cfg.stages[static_cast<size_t>(std::clamp(idx, 0, static_cast<int>(cfg.stages.size()) - 1))];
    };

    auto seedProps = [&](const gta::config::StageDef& st) {
        const auto* propDef = cfg.findRoadsideProp(st.sideTheme);
        const float spacing = propDef ? propDef->spacingM : 13.0f;
        const float offset  = propDef ? propDef->sideLaneOffset : 2.45f;
        for (float z = 6.0f; z <= 62.0f; z += spacing) {
            for (float side : {-1.0f, 1.0f}) {
                auto e = registry.create();
                registry.emplace<TransformRoad>(e, side * offset, z, 0.0f);
                registry.emplace<RoadsidePropComp>(e, st.sideTheme);
            }
        }
    };

    auto startStageRun = [&](bool asTutorial) {
        const auto& st = getStage(asTutorial ? 0 : selectedStageIdx);
        debugUi.selectedStageIdx = asTutorial ? 0 : selectedStageIdx;
        loadStageTrack(track, st);
        registry.clear();
        bullets.clear();

        car = gta::sim::CarState{};
        car.speedKmh = 42.0f;
        runStats = gta::sim::RunStats{};
        runStats.mode = asTutorial ? gta::sim::GameMode::Normal : selectedMode;
        pursuit = gta::sim::PursuitState{};

        if (asTutorial) {
            gta::sim::resetTutorial(tutorial);
            runStats.megaphoneCount = 2;
        } else {
            tutorial = gta::sim::TutorialState{};
        }

        isPausedHelp     = false;
        spawnTimer       = 1.2f;
        crosswalkTimer   = 11.5f;
        isRedLight       = false;
        redLightTimer    = 0.0f;
        propSpawnAccum   = 0.0f;
        speedFlashTimer  = 0.0f;
        speedCamCooldown = 1.5f;
        stallTimer       = 0.0f;
        scorePopups.clear();
        scoreBounceSec   = 0.0f;

        seedProps(st);
        frameCurveLUT = roadGeo.buildCurveLUT(track, car.distanceM, debugUi.manualCurveBias);
        scene = AppScene::Playing;
        pushToast(asTutorial ? "歡迎進入教學練習場（無敵不扣血）！"
                             : TextFormat("出發！Stage %d：%s", st.order, st.name.c_str()), 2.2f);
    };

    auto beginEndingSequence = [&](gta::sim::RunOutcome outcome) {
        runStats.outcome   = outcome;
        runStats.distanceM = car.distanceM;
        const bool isWin   = (outcome == gta::sim::RunOutcome::Completed);
        lastTitleBadge     = gta::sim::computeDrivingTitle(runStats, isWin);
        if (isWin) audio.playStageClear();
        else audio.playCrash();

        if (!tutorial.active) {
            const auto& st = getStage(selectedStageIdx);
            if (isWin && selectedStageIdx >= profile.unlockedMaxStageIdx &&
                selectedStageIdx < static_cast<int>(cfg.stages.size()) - 1) {
                profile.unlockedMaxStageIdx = selectedStageIdx + 1;
            }
            profile.lastPlayerId = (std::strlen(playerIdBuf) > 0) ? std::string(playerIdBuf) : "無名車神";
            gta::config::LeaderboardIO::recordScore(profile, st.id, gta::config::LeaderboardEntry{
                profile.lastPlayerId,
                selectedMode == gta::sim::GameMode::Villain ? "VILLAIN" : "NORMAL",
                runStats.score,
                lastTitleBadge
            });
            std::string saveErr;
            leaderboardIO.save(profile, saveErr);
        }

        endingBannerTimer = 1.65f;
        scorePopups.clear(); // 結局定格時不留半途的跳字與彈跳
        scoreBounceSec    = 0.0f;
        scene = AppScene::EndingBanner;
    };

    auto triggerMegaphone = [&]() {
        if (runStats.megaphoneCount <= 0) return;
        if (!tutorial.active) runStats.megaphoneCount--;
        audio.playMegaphone();
        car.shakeTimer = 0.22f;
        bullets.clear();

        std::vector<entt::entity> blasted;
        for (auto e : registry.view<const TransformRoad, const ObstacleComp>()) {
            const auto& tr = registry.get<const TransformRoad>(e);
            const auto& ob = registry.get<const ObstacleComp>(e);
            if (ob.isHard && tr.zRel > 0.0f && tr.zRel < 45.0f && std::abs(tr.laneX - car.laneX) < 0.95f) {
                blasted.push_back(e);
            }
        }
        for (auto e : blasted) registry.destroy(e);

        if (pursuit.active) {
            gta::sim::pushBackPolice(pursuit, 20.0f);
            pushToast("大聲公衝擊波！並排校警已被震飛退後 20m！", 2.2f);
            if (gta::sim::notifyTutorialMegaphoneHitPolice(tutorial)) {
                pursuit.active = false;
                pursuit.phase  = gta::sim::PursuitPhase::Inactive;
                audio.playPowerup(); // 完成改由教學橫幅顯示，不再用 toast 預告
            }
        } else {
            pushToast(blasted.empty() ? "大聲公發動！清空全畫面彈幕！" : "大聲公發動！前方違停已被震飛！", 2.0f);
        }
    };

    unsigned long long frameNo = 0;               // 主迴圈幀號：用來避免同一幀的按鍵被兩個畫面各處理一次
    unsigned long long idInputOpenedFrame = ~0ull; // 標題畫面切到 ID 輸入的那一幀

    while (!WindowShouldClose()) {
        ++frameNo;
        const float rawDt = GetFrameTime();
        const float W = static_cast<float>(cfg.viewport.width);
        const float H = static_cast<float>(cfg.viewport.height);
        const BackgroundParams bgParams{
            cfg.background.enableSkyImage    && debugUi.useSkyImage,
            cfg.background.enableGroundImage && debugUi.useGroundImage,
            cfg.background.enableMenuImage   && debugUi.useMenuImage};
        const auto bgLayout = gta::render::BackgroundLayout::from(roadGeo);

        if (IsKeyPressed(KEY_F1)) debugUi.visible = !debugUi.visible;
        if (IsKeyPressed(KEY_M) && scene != AppScene::IdInput) audio.toggleMute();

        hotReloadTimer += rawDt;
        if (hotReloadTimer >= 0.5f) {
            hotReloadTimer = 0.0f;
            std::string reloadErr;
            if (configLoader.pollHotReload(cfg, reloadErr)) {
                loadStageTrack(track, getStage(tutorial.active ? 0 : selectedStageIdx));
                debugUi.statusMsg = "Hot-reloaded game_config.json!";
            }
        }

        audio.updateGameplayLoops(scene == AppScene::Playing && !isPausedHelp, car.speedKmh, pursuit.active);

        // =====================================================================
        // SCENE UPDATE
        // =====================================================================
        if (pendingRestart) {
            pendingRestart = false;
            // 重新開始不經過 beginEndingSequence：不寫排行榜、不解鎖下一關；教學模式會回到教學第 1 步
            if (scene == AppScene::Playing) startStageRun(tutorial.active);
        }

        if (scene == AppScene::HelpScreen) {
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_H)) scene = AppScene::TitleMenu;
        } else if (scene == AppScene::TransitionLoading) {
            // 按鍵一律在 update 階段判斷（不要放到繪製階段，否則同一幀可能被重複處理）
            loadingElapsed += rawDt;
            if (IsKeyPressed(KEY_ESCAPE)) {
                scene = AppScene::MapSelect;
            } else if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
                startStageRun(false);
            }
        } else if (scene == AppScene::Leaderboard) {
            if (IsKeyPressed(KEY_RIGHT)) lbStageIdx = (lbStageIdx + 1) % static_cast<int>(cfg.stages.size());
            if (IsKeyPressed(KEY_LEFT))  lbStageIdx = (lbStageIdx + static_cast<int>(cfg.stages.size()) - 1) % static_cast<int>(cfg.stages.size());
            if (IsKeyPressed(KEY_ESCAPE)) scene = AppScene::TitleMenu;
        } else if (scene == AppScene::EndingBanner) {
            endingBannerTimer -= rawDt;
            if (endingBannerTimer <= 0.0f || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
                scene = AppScene::ResultReport;
            }
        } else if (scene == AppScene::Playing) {
            if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_ESCAPE)) {
                isPausedHelp = !isPausedHelp;
            }

            if (!isPausedHelp) {
                if (IsKeyPressed(KEY_SPACE)) triggerMegaphone();

                gta::sim::CarInput input{};
                if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  input.steer -= 1.0f;
                if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) input.steer += 1.0f;
                input.accel = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
                input.brake = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
                input.drift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

                const auto& stage = getStage(tutorial.active ? 0 : selectedStageIdx);
                const int steps = timestep.accumulate(rawDt);
                const float fdt = static_cast<float>(timestep.stepSeconds());
                bool runEnded = false;

                for (int s = 0; s < steps && !runEnded; ++s) {
                    runStats.elapsedSec += fdt;
                    if (runStats.invincibleTimer > 0.0f) runStats.invincibleTimer = std::max(0.0f, runStats.invincibleTimer - fdt);
                    if (speedFlashTimer > 0.0f) speedFlashTimer = std::max(0.0f, speedFlashTimer - fdt);
                    if (speedCamCooldown > 0.0f) speedCamCooldown = std::max(0.0f, speedCamCooldown - fdt);

                    debugUi.trackSample = track.sampleAt(car.distanceM);
                    const float localCurvature = debugUi.trackSample.curvature + debugUi.manualCurveBias;

                    // Tutorial scripted triggers
                    if (tutorial.active) {
                        gta::sim::tickTutorial(tutorial, fdt);
                        gta::sim::notifyTutorialSpeed(tutorial, car.speedKmh);
                        if (gta::sim::notifyTutorialSteer(tutorial, input.steer)) {
                            audio.playPowerup();
                        }
                        // 步驟物件等「完成」橫幅結束後才生成，避免校警／斑馬線比提示先出現
                        const bool stepIntroDone = (tutorial.clearSec <= 0.0f);
                        if (stepIntroDone && tutorial.step == gta::sim::TutorialStep::MegaphonePursuit && !tutorial.spawnedStepObj) {
                            tutorial.spawnedStepObj = true;
                            runStats.megaphoneCount = std::max(1, runStats.megaphoneCount);
                            gta::sim::forceOvertakingPursuit(pursuit, car.laneX);
                        }
                        if (tutorial.step == gta::sim::TutorialStep::MegaphonePursuit && pursuit.active) {
                            // Hold police in side-by-side Overtaking during tutorial so player can practice Space!
                            pursuit.distanceBehindM = std::clamp(pursuit.distanceBehindM, 3.5f, 6.5f);
                        }
                        if (stepIntroDone && tutorial.step == gta::sim::TutorialStep::RedLightYield && !tutorial.spawnedStepObj) {
                            tutorial.spawnedStepObj = true;
                            isRedLight    = true;
                            redLightTimer = 14.0f;
                            auto e = registry.create();
                            registry.emplace<TransformRoad>(e, 0.0f, 36.0f, 0.0f);
                            registry.emplace<CrosswalkComp>(e, false);
                        }
                    }

                    const float prevDist = car.distanceM;
                    if (runStats.invincibleTimer > 0.0f) input.accel = true;

                    const auto stepRes = gta::sim::stepCarPhysics(car, input, cfg.physics, localCurvature, fdt);
                    const float deltaDist = std::max(0.0f, car.distanceM - prevDist);

                    if (!tutorial.active && runStats.mode == gta::sim::GameMode::Normal && car.hitstopTimer <= 0.0f) {
                        runStats.score += static_cast<int>(car.speedKmh * fdt * 0.75f);
                    }

                    if (stepRes.releasedBoost != gta::sim::DriftTier::None) {
                        const int tier = static_cast<int>(stepRes.releasedBoost);
                        audio.playBoost(tier);
                        const float pushM = (tier == 3) ? 14.0f : (tier == 2 ? 9.5f : 6.0f);
                        gta::sim::pushBackPolice(pursuit, pushM);
                        pushToast(tier == 3 ? "ULTRA MINI-TURBO! 粉紅火花加速甩開校警！" : "MINI-TURBO 飄移加速！", 1.5f);
                        if (gta::sim::notifyTutorialDriftBoost(tutorial)) {
                            audio.playPowerup();
                        }
                    }

                    if (stepRes.emitDriftSparks) {
                        const auto tmpLut = roadGeo.buildCurveLUT(track, car.distanceM, debugUi.manualCurveBias);
                        const auto pProj = roadGeo.projectWithLUT(car.laneX, 1.15f, tmpLut);
                        Color sparkCol = SKYBLUE;
                        if (car.driftTier == gta::sim::DriftTier::Pink) sparkCol = Color{244, 114, 182, 255};
                        else if (car.driftTier == gta::sim::DriftTier::Orange) sparkCol = ORANGE;
                        particles.emitDriftSparks(pProj.screenX - 68.0f, pProj.screenY - 6.0f, sparkCol, input.steer);
                        particles.emitDriftSparks(pProj.screenX + 68.0f, pProj.screenY - 6.0f, sparkCol, input.steer);
                    }

                    // Speed Camera Check (disabled in Tutorial)
                    if (!tutorial.active && runStats.invincibleTimer <= 0.0f && speedCamCooldown <= 0.0f &&
                        car.speedKmh > stage.speedLimitKmh + 8.0f && GetRandomValue(0, 1000) < 10) {
                        speedCamCooldown = 4.0f;
                        speedFlashTimer  = 0.25f;
                        audio.playCamera();
                        runStats.tickets++;
                        const int fine = (runStats.mode == gta::sim::GameMode::Villain) ? 2400 : 1800;
                        runStats.finesNtd += fine;
                        gta::sim::addWantedHeat(pursuit, 24.0f);
                        pushToast(TextFormat("超速測速照相！罰單 +1 ($%d)，校警開始逼近！", fine), 2.0f);
                    }

                    // Red-Light Crosswalk Spawner (normal gameplay)
                    if (!tutorial.active) {
                        crosswalkTimer -= fdt;
                        if (crosswalkTimer <= 0.0f) {
                            crosswalkTimer = 19.0f;
                            isRedLight     = true;
                            redLightTimer  = 4.5f;
                            auto e = registry.create();
                            registry.emplace<TransformRoad>(e, 0.0f, 52.0f, 0.0f);
                            registry.emplace<CrosswalkComp>(e, false);
                            pushToast("前方斑馬線紅燈！減速停讓行人可獲 +1000 獎勵！", 2.2f);
                        }
                    }
                    if (isRedLight) {
                        redLightTimer -= fdt;
                        if (redLightTimer <= 0.0f) {
                            isRedLight = false;
                            pushToast("綠燈通行！", 1.2f);
                        }
                    }

                    // Campus Police 3-Phase Pursuit Step
                    const auto pRes = gta::sim::stepPursuit(
                        pursuit, car.speedKmh, car.laneX, stage.speedLimitKmh,
                        runStats.mode == gta::sim::GameMode::Villain, fdt
                    );
                    if (pRes.firePoliceShot && !tutorial.active) {
                        bullets.push_back(BulletComp{pursuit.policeLaneX, 34.0f, (car.laneX - pursuit.policeLaneX) * 0.4f, 15.0f, RED});
                    }
                    if (pRes.escapedPursuit && !tutorial.active) {
                        audio.playPowerup();
                        runStats.score += 800;
                        onScoreEvent(800);
                        pushToast("成功甩開追捕校警！逃脫獎勵 +800！", 2.0f);
                    }
                    if (pRes.caughtPlayer && !tutorial.active && runStats.invincibleTimer <= 0.0f) {
                        runStats.tickets++;
                        runStats.finesNtd += 3000;
                        beginEndingSequence(gta::sim::RunOutcome::Caught);
                        runEnded = true;
                        break;
                    }

                    // Roadside Parallax Props
                    const auto* propDef = cfg.findRoadsideProp(stage.sideTheme);
                    const float spacing = propDef ? propDef->spacingM : 13.0f;
                    const float sideOff = propDef ? propDef->sideLaneOffset : 2.45f;
                    propSpawnAccum += deltaDist;
                    if (propSpawnAccum >= spacing) {
                        propSpawnAccum -= spacing;
                        for (float side : {-1.0f, 1.0f}) {
                            auto e = registry.create();
                            registry.emplace<TransformRoad>(e, side * sideOff, 62.0f, 0.0f);
                            registry.emplace<RoadsidePropComp>(e, stage.sideTheme);
                        }
                    }

                    // Obstacles & Powerups Spawner (gentler in Tutorial FreePractice)
                    if (!tutorial.active || tutorial.step == gta::sim::TutorialStep::FreePractice) {
                        spawnTimer -= fdt;
                        if (spawnTimer <= 0.0f) {
                            spawnTimer = stage.spawnIntervalSec * (0.72f + 0.48f * static_cast<float>(GetRandomValue(0, 100)) / 100.0f);
                            const float lanes[4] = {-1.5f, -0.5f, 0.5f, 1.5f};
                            const float lx = lanes[GetRandomValue(0, 3)];
                            const int roll = GetRandomValue(0, 99);

                            if (roll < 18) {
                                auto e = registry.create();
                                registry.emplace<TransformRoad>(e, lx, 58.0f, 0.0f);
                                const int pPick = GetRandomValue(0, 99);
                                const std::string pType = (pPick < 45) ? "guai_guai" : (pPick < 85 ? "megaphone" : "ambulance_star");
                                registry.emplace<PowerupComp>(e, pType);
                            } else if (roll < 64) {
                                const int sPick = GetRandomValue(0, 3);
                                auto e = registry.create();
                                gta::sim::ObstacleMotionState m{};
                                m.laneX     = lx;
                                m.baseLaneX = lx;
                                m.zRel      = 60.0f;

                                ObstacleComp ob{};
                                ob.isHard = false;
                                if (sPick == 0) {
                                    ob.defId  = "ntu_bike";
                                    ob.state  = "idle";
                                    m.pattern = gta::sim::MotionPattern::BikeWeave;
                                    m.speedZ  = 5.5f;
                                } else if (sPick == 1) {
                                    ob.defId    = "jaywalker";
                                    ob.state    = "idle";
                                    m.pattern   = gta::sim::MotionPattern::CrossRoad;
                                    m.lateralVx = (GetRandomValue(0, 1) == 0 ? 1.0f : -1.0f) * 0.55f;
                                } else if (sPick == 2) {
                                    ob.defId             = "cat_three_state";
                                    ob.isProtectedAnimal = true;
                                    ob.state             = "calm";
                                    m.pattern            = gta::sim::MotionPattern::CrossRoad;
                                    m.lateralVx          = (GetRandomValue(0, 1) == 0 ? 1.0f : -1.0f) * 0.72f;
                                } else {
                                    ob.defId             = "blue_magpie";
                                    ob.isProtectedAnimal = true;
                                    ob.state             = "idle";
                                    m.pattern            = gta::sim::MotionPattern::MagpieSwoop;
                                    m.speedZ             = 3.0f;
                                }
                                ob.motion = m;
                                registry.emplace<TransformRoad>(e, lx, 60.0f, m.speedZ);
                                registry.emplace<ObstacleComp>(e, std::move(ob));
                            } else {
                                const bool isBus = (GetRandomValue(0, 1) == 0);
                                auto e = registry.create();
                                gta::sim::ObstacleMotionState m{};
                                m.laneX     = lx;
                                m.baseLaneX = lx;
                                m.zRel      = 62.0f;
                                m.pattern   = isBus ? gta::sim::MotionPattern::TrafficLane : gta::sim::MotionPattern::Static;
                                m.speedZ    = isBus ? 9.0f : 0.0f;
                                ObstacleComp ob{};
                                ob.defId  = isBus ? "campus_bus" : "illegal_truck";
                                ob.isHard = true;
                                ob.state  = "idle";
                                ob.motion = m;
                                registry.emplace<TransformRoad>(e, lx, 62.0f, m.speedZ);
                                registry.emplace<ObstacleComp>(e, std::move(ob));
                            }
                        }
                    }

                    // Update ECS Entities
                    std::vector<entt::entity> toDestroy;
                    for (auto e : registry.view<TransformRoad>()) {
                        auto& tr = registry.get<TransformRoad>(e);

                        if (auto* ob = registry.try_get<ObstacleComp>(e)) {
                            gta::sim::stepObstacleMotion(ob->motion, deltaDist, car.laneX, ob->state, fdt);
                            tr.laneX = ob->motion.laneX;
                            tr.zRel  = ob->motion.zRel;

                            const auto* def = cfg.findObstacle(ob->defId);
                            const float obsHalf = def ? def->visual.hitboxHalfLane : 0.35f;

                            if (!ob->hit) {
                                const auto outcome = gta::sim::evaluateObstacleContact(gta::sim::ObstacleContactInput{
                                    car.laneX, cfg.playerVisual.hitboxHalfLane,
                                    tr.laneX, obsHalf, tr.zRel, 0.36f, ob->grazed
                                });

                                if (outcome == gta::sim::ContactOutcome::Graze) {
                                    ob->grazed = true;
                                    audio.playGraze();
                                    runStats.grazeCount++;
                                    runStats.combo++;
                                    const int base = (runStats.mode == gta::sim::GameMode::Normal) ? 150 : 50;
                                    const int pts  = base * std::min(5, 1 + runStats.combo / 3);
                                    runStats.score += pts;
                                    const auto tmpLut = roadGeo.buildCurveLUT(track, car.distanceM, debugUi.manualCurveBias);
                                    const auto pProj = roadGeo.projectWithLUT(car.laneX, 1.15f, tmpLut);
                                    particles.emitGrazeBurst(pProj.screenX, pProj.screenY - 50.0f);
                                    // 擦彈改由浮動跳字顯示（含連擊數），不再用 toast，toast 留給規則訊息
                                    onScoreEvent(pts, runStats.combo);
                                } else if (outcome == gta::sim::ContactOutcome::Hit) {
                                    ob->hit = true;
                                    if (runStats.invincibleTimer > 0.0f || tutorial.active) {
                                        audio.playPowerup();
                                        pushToast(tutorial.active ? "練習模式無傷緩衝！" : "無敵鳴笛撞飛障礙！", 1.2f); // 原本寫「+400」但程式沒有加分；計分規則留待 Stage 2
                                        toDestroy.push_back(e);
                                    } else if (ob->isHard) {
                                        audio.playCrash();
                                        car.hitstopTimer = 0.075f;
                                        car.shakeTimer   = 0.25f;
                                        car.speedKmh     = std::max(18.0f, car.speedKmh * 0.45f);
                                        const auto imp = gta::sim::resolveHardImpact(runStats);
                                        pushToast(imp.shieldAbsorbed
                                                      ? "綠色乖乖護盾抵銷致命撞擊！"
                                                      : TextFormat("撞上%s！耐久度 -1（剩 %d）", def ? def->name.c_str() : "障礙", runStats.hp), 1.8f);
                                        toDestroy.push_back(e);
                                        if (imp.gameOver) {
                                            beginEndingSequence(gta::sim::RunOutcome::Crashed);
                                            runEnded = true;
                                            break;
                                        }
                                    } else {
                                        audio.playCrash();
                                        car.shakeTimer = 0.14f;
                                        car.speedKmh  *= (1.0f - (def ? def->speedLossPct : 0.18f));
                                        const int scoreBeforeImpact = runStats.score;
                                        const auto imp = gta::sim::resolveSoftImpact(runStats, ob->isProtectedAnimal, def ? def->bounty : 600);
                                        onScoreEvent(runStats.score - scoreBeforeImpact, runStats.mode == gta::sim::GameMode::Villain ? runStats.combo : 0);
                                        gta::sim::addWantedHeat(pursuit, imp.wantedHeat);
                                        if (runStats.mode == gta::sim::GameMode::Villain) {
                                            pushToast(TextFormat("惡棍連擊 x%d！賞金 +%d（校警通緝上升！）", runStats.combo, imp.scoreDelta), 1.6f);
                                        } else {
                                            pushToast(TextFormat("撞到%s！扣分 500 並賠償 $%d", def ? def->name.c_str() : "障礙", imp.fineDelta), 1.6f);
                                        }
                                    }
                                }
                            }

                            if (ob->defId == "cat_three_state") {
                                ob->state = gta::sim::updateThreeStateCatAI(ob->state, tr.zRel, ob->hit);
                            }
                        } else {
                            tr.zRel -= std::max(0.0f, deltaDist - tr.speedZ * fdt);

                            if (auto* pw = registry.try_get<PowerupComp>(e)) {
                                if (tr.zRel > 0.7f && tr.zRel < 2.2f && std::abs(tr.laneX - car.laneX) < 0.50f) {
                                    audio.playPowerup();
                                    if (pw->type == "guai_guai") {
                                        runStats.shield = std::min(3, runStats.shield + 1);
                                        pushToast("獲得綠色乖乖！護盾 +1", 1.6f);
                                    } else if (pw->type == "megaphone") {
                                        runStats.megaphoneCount = std::min(3, runStats.megaphoneCount + 1);
                                        pushToast("獲得大聲公！按 [Space] 震飛路障並逼退校警", 1.8f);
                                    } else {
                                        runStats.invincibleTimer = 7.0f;
                                        pushToast("無敵鳴笛星星啟動！7 秒無視速限與障礙！", 2.0f);
                                    }
                                    toDestroy.push_back(e);
                                }
                            } else if (auto* cw = registry.try_get<CrosswalkComp>(e)) {
                                if (!cw->resolved && tr.zRel < 7.0f && tr.zRel > 0.8f) {
                                    if (isRedLight && car.speedKmh < 12.0f) {
                                        cw->resolved = true;
                                        audio.playPowerup();
                                        if (gta::sim::notifyTutorialRedLightYield(tutorial)) {
                                            isRedLight = false;
                                        } else if (runStats.mode == gta::sim::GameMode::Normal) {
                                            runStats.score += 1000;
                                            onScoreEvent(1000);
                                            runStats.shield = std::min(3, runStats.shield + 1);
                                            pushToast("完美紅燈停讓行人！+1000 分並充能護盾！", 2.0f);
                                        }
                                    } else if (!tutorial.active && isRedLight && car.speedKmh > 32.0f && tr.zRel < 2.2f) {
                                        cw->resolved = true;
                                        audio.playCamera();
                                        runStats.tickets++;
                                        runStats.finesNtd += 3600;
                                        gta::sim::addWantedHeat(pursuit, 35.0f);
                                        pushToast("闖紅燈未禮讓行人！罰單 $3600，校警出動追捕！", 2.2f);
                                    }
                                }
                                // If player missed tutorial crosswalk, respawn one!
                                if (tutorial.active && tutorial.step == gta::sim::TutorialStep::RedLightYield && tr.zRel < -1.0f && !cw->resolved) {
                                    tutorial.spawnedStepObj = false;
                                }
                            }
                        }

                        if (tr.zRel < -2.0f) toDestroy.push_back(e);
                    }
                    for (auto e : toDestroy) {
                        if (registry.valid(e)) registry.destroy(e);
                    }
                    if (runEnded) break;

                    for (int i = static_cast<int>(bullets.size()) - 1; i >= 0; --i) {
                        auto& b = bullets[static_cast<size_t>(i)];
                        b.laneX += b.vx * fdt;
                        b.zRel  -= (deltaDist * 0.5f + b.vz * fdt);
                        if (b.zRel > 0.8f && b.zRel < 1.9f && std::abs(b.laneX - car.laneX) < 0.34f &&
                            runStats.invincibleTimer <= 0.0f && !tutorial.active) {
                            audio.playCrash();
                            car.speedKmh   = std::max(14.0f, car.speedKmh - 12.0f);
                            car.shakeTimer = 0.12f;
                            pushToast("遭到校警減速彈幕擊中！車速下降！", 1.2f);
                            bullets.erase(bullets.begin() + i);
                            continue;
                        }
                        if (b.zRel < -1.0f || std::abs(b.laneX) > 2.6f) {
                            bullets.erase(bullets.begin() + i);
                        }
                    }

                    // 2.5-second Stall Warning Countdown (replaces sudden instant stall!)
                    if (!tutorial.active && runStats.elapsedSec > 3.0f && car.speedKmh <= 0.8f && !input.accel && !isRedLight) {
                        stallTimer += fdt;
                        if (stallTimer >= 2.5f) {
                            beginEndingSequence(gta::sim::RunOutcome::Stalled);
                            runEnded = true;
                            break;
                        }
                    } else {
                        stallTimer = 0.0f;
                    }

                    // Stage Clear check (only in normal gameplay)
                    if (!tutorial.active && car.distanceM >= stage.targetDistanceM) {
                        beginEndingSequence(gta::sim::RunOutcome::Completed);
                        runEnded = true;
                        break;
                    }

                    particles.update(fdt);
                    gta::render::stepScorePopups(scorePopups, fdt);
                    if (scoreBounceSec > 0.0f) scoreBounceSec = std::max(0.0f, scoreBounceSec - fdt);
                    if (toastTtl > 0.0f) toastTtl = std::max(0.0f, toastTtl - fdt);
                }

                frameCurveLUT = roadGeo.buildCurveLUT(track, car.distanceM, debugUi.manualCurveBias);
            }
        }

        // =====================================================================
        // RENDERING
        // =====================================================================
        BeginDrawing();
        ClearBackground(Color{9, 13, 22, 255});

        if (scene == AppScene::TitleMenu || scene == AppScene::IdInput) {
            drawMenuParallaxBg(assets, cfg.background, bgParams.menu, W, H, static_cast<float>(GetTime()));

            DrawTextEx(assets.uiFont(), "Grand Taipei Auto", Vector2{82, 92}, 66, 2, WHITE);
            DrawTextEx(assets.uiFont(), "台大交通大亂鬥 — 純 C++17 完整版 (M4)", Vector2{84, 174}, 26, 1, Color{56, 189, 248, 255});
            DrawTextEx(assets.uiFont(), "C1 連續彎道・並排校警超車・互動教學模式・雙模式排行榜", Vector2{84, 214}, 20, 1, Color{203, 213, 225, 255});

            const auto* heroCar = assets.getTexture("assets/sprites/car_player_idle.png", false);
            if (heroCar) {
                DrawTexturePro(*heroCar,
                               Rectangle{0, 0, static_cast<float>(heroCar->width), static_cast<float>(heroCar->height)},
                               Rectangle{120, 295, 400, 300}, Vector2{0, 0}, 0.0f, WHITE);
            }

            if (scene == AppScene::TitleMenu) {
                if (uiButton(assets.uiFont(), Rectangle{810, 195, 360, 66}, "開始遊戲 [Enter]", Color{2, 132, 199, 255}, SKYBLUE, WHITE, 25) || IsKeyPressed(KEY_ENTER)) {
                    scene = AppScene::IdInput;
                    idInputOpenedFrame = frameNo; // 同一幀稍後的 ID 視窗要忽略這次 Enter，否則會直接跳過輸入 ID
                }
                if (uiButton(assets.uiFont(), Rectangle{810, 279, 360, 62}, "教學與練習模式 [T]", Color{6, 95, 70, 245}, Color{52, 211, 153, 255}, WHITE, 23) || IsKeyPressed(KEY_T)) {
                    startStageRun(true);
                }
                if (uiButton(assets.uiFont(), Rectangle{810, 359, 360, 60}, "排行榜 (Top 10) [L]", Color{30, 41, 59, 240}, GOLD, GOLD, 22) || IsKeyPressed(KEY_L)) {
                    scene = AppScene::Leaderboard;
                }
                if (uiButton(assets.uiFont(), Rectangle{810, 437, 360, 58}, "操作與道具說明 [H]", Color{30, 41, 59, 240}, SKYBLUE, WHITE, 21) || IsKeyPressed(KEY_H)) {
                    scene = AppScene::HelpScreen;
                }
                DrawTextEx(assets.uiFont(), TextFormat("駕駛員 ID：%s ｜ 音效：%s (按 M)", playerIdBuf, audio.isMuted() ? "靜音" : "開啟"),
                           Vector2{810, 518}, 18, 1, Color{148, 163, 184, 255});
            }
        } else if (scene == AppScene::HelpScreen) {
            drawMenuParallaxBg(assets, cfg.background, bgParams.menu, W, H, static_cast<float>(GetTime()));
            bool closeHelp = false, retMenu = false, unusedRestart = false;
            drawHelpOverlay(assets, W, H, false, closeHelp, retMenu, unusedRestart);
            if (closeHelp || retMenu) scene = AppScene::TitleMenu;
        } else if (scene == AppScene::Leaderboard) {
            drawMenuParallaxBg(assets, cfg.background, bgParams.menu, W, H, static_cast<float>(GetTime()));
            const auto& st = getStage(lbStageIdx);
            DrawTextEx(assets.uiFont(), TextFormat("排行榜 >> Stage %d：%s", st.order, st.name.c_str()),
                       Vector2{64, 42}, 34, 1, GOLD);
            DrawTextEx(assets.uiFont(), "使用鍵盤左右鍵切換查看不同地圖排名", Vector2{64, 86}, 18, 1, Color{148, 163, 184, 255});

            if (uiButton(assets.uiFont(), Rectangle{740, 42, 150, 48}, "< 上一地圖", Color{30, 41, 59, 240}, SKYBLUE, WHITE, 19)) {
                lbStageIdx = (lbStageIdx + static_cast<int>(cfg.stages.size()) - 1) % static_cast<int>(cfg.stages.size());
            }
            if (uiButton(assets.uiFont(), Rectangle{904, 42, 150, 48}, "下一地圖 >", Color{30, 41, 59, 240}, SKYBLUE, WHITE, 19)) {
                lbStageIdx = (lbStageIdx + 1) % static_cast<int>(cfg.stages.size());
            }
            if (uiButton(assets.uiFont(), Rectangle{1070, 42, 146, 48}, "回主選單", Color{190, 18, 60, 240}, Color{251, 113, 133, 255}, WHITE, 19)) {
                scene = AppScene::TitleMenu;
            }

            const auto it = profile.boards.find(st.id);
            float rowY = 132.0f;
            if (it != profile.boards.end() && !it->second.empty()) {
                for (size_t i = 0; i < it->second.size() && i < 10; ++i) {
                    const auto& row = it->second[i];
                    const Color bg = (i == 0) ? Color{6, 78, 59, 220} : Color{15, 23, 42, 220};
                    DrawRectangleRounded(Rectangle{64, rowY, W - 128, 48}, 0.16f, 6, bg);
                    DrawRectangleRoundedLinesEx(Rectangle{64, rowY, W - 128, 48}, 0.16f, 6, 1.5f, i == 0 ? GOLD : Color{71, 85, 105, 255});
                    DrawTextEx(assets.uiFont(), TextFormat("#%zu", i + 1), Vector2{84, rowY + 11}, 24, 1, i == 0 ? GOLD : LIGHTGRAY);
                    DrawTextEx(assets.uiFont(), row.playerId.c_str(), Vector2{156, rowY + 12}, 22, 1, WHITE);
                    DrawTextEx(assets.uiFont(), row.mode.c_str(), Vector2{390, rowY + 13}, 18, 1, row.mode == "VILLAIN" ? Color{251, 113, 133, 255} : Color{52, 211, 153, 255});
                    DrawTextEx(assets.uiFont(), row.title.c_str(), Vector2{520, rowY + 12}, 20, 1, Color{203, 213, 225, 255});
                    DrawTextEx(assets.uiFont(), TextFormat("%d", row.score), Vector2{W - 210, rowY + 11}, 24, 1, GOLD);
                    rowY += 54.0f;
                }
            }
        } else if (scene == AppScene::MapSelect) {
            drawMenuParallaxBg(assets, cfg.background, bgParams.menu, W, H, static_cast<float>(GetTime()));
            DrawTextEx(assets.uiFont(), "選擇關卡與駕駛模式", Vector2{56, 34}, 34, 1, WHITE);
            if (uiButton(assets.uiFont(), Rectangle{820, 34, 240, 44}, "解鎖全部測試關卡", Color{120, 53, 15, 230}, GOLD, GOLD, 18)) {
                profile.unlockedMaxStageIdx = static_cast<int>(cfg.stages.size()) - 1;
            }
            if (uiButton(assets.uiFont(), Rectangle{1076, 34, 148, 44}, "回首頁", Color{51, 65, 85, 240}, LIGHTGRAY, WHITE, 18)) {
                scene = AppScene::TitleMenu;
            }

            const bool isNorm = (selectedMode == gta::sim::GameMode::Normal);
            if (uiButton(assets.uiFont(), Rectangle{56, 98, 560, 86},
                         "正常模式（防禦駕駛）：紅燈停讓 +1000、擦彈高分、撞人罰款",
                         isNorm ? Color{6, 78, 59, 245} : Color{15, 23, 42, 220},
                         isNorm ? Color{52, 211, 153, 255} : DARKGRAY, WHITE, 19)) {
                selectedMode = gta::sim::GameMode::Normal;
            }
            if (uiButton(assets.uiFont(), Rectangle{640, 98, 584, 86},
                         "惡棍模式（馬路三寶）：撞飛賺賞金連擊、引發校警追捕彈幕！",
                         !isNorm ? Color{136, 19, 55, 245} : Color{15, 23, 42, 220},
                         !isNorm ? Color{251, 113, 133, 255} : DARKGRAY, WHITE, 19)) {
                selectedMode = gta::sim::GameMode::Villain;
            }

            const float cardW = 278.0f;
            const float cardH = 440.0f;
            for (int i = 0; i < static_cast<int>(cfg.stages.size()) && i < 4; ++i) {
                const auto& st = cfg.stages[static_cast<size_t>(i)];
                const bool unlocked = (i <= profile.unlockedMaxStageIdx);
                const Rectangle r{56.0f + i * (cardW + 18.0f), 214.0f, cardW, cardH};
                const bool hover = unlocked && CheckCollisionPointRec(GetMousePosition(), r);

                DrawRectangleRounded(r, 0.08f, 8, unlocked ? Color{15, 23, 42, 235} : Color{15, 23, 42, 140});
                DrawRectangleRoundedLinesEx(r, 0.08f, 8, hover ? 3.0f : 2.0f,
                                            unlocked ? (hover ? GOLD : SKYBLUE) : DARKGRAY);
                // 真實卡片 r = {56 + i*296, 214, 278, 440} → thumb 第 0 張 = {70, 298, 250, 140}
                const gta::render::RectF thumb = bgLayout.cardThumbRect({r.x, r.y, r.width, r.height});
                const Texture2D* thumbTex = (bgParams.sky && !st.cardThumbImage.empty())
                    ? assets.getTexture(st.cardThumbImage, false) : nullptr;
                if (thumbTex) {
                    DrawTexturePro(*thumbTex,
                                   Rectangle{0, 0, static_cast<float>(thumbTex->width), static_cast<float>(thumbTex->height)},
                                   Rectangle{std::floor(thumb.x), std::floor(thumb.y), std::floor(thumb.w), thumb.h},
                                   Vector2{0, 0}, 0.0f, unlocked ? WHITE : Fade(GRAY, 0.5f));
                } else {
                    DrawRectangleGradientV(static_cast<int>(r.x + 14), static_cast<int>(r.y + 84),
                                           static_cast<int>(r.width - 28), 140,
                                           gta::assets::parseHexColor(st.skyTopHex),
                                           gta::assets::parseHexColor(st.skyBotHex));
                }

                DrawTextEx(assets.uiFont(), TextFormat("STAGE %d", st.order), Vector2{r.x + 16, r.y + 16}, 18, 1, GOLD);
                DrawTextEx(assets.uiFont(), st.name.c_str(), Vector2{r.x + 16, r.y + 44}, 20, 1, unlocked ? WHITE : GRAY);
                DrawTextEx(assets.uiFont(), st.vehicleTheme.c_str(), Vector2{r.x + 16, r.y + 244}, 18, 1, SKYBLUE);
                DrawTextEx(assets.uiFont(),
                           st.speedLimitKmh >= 900.0f ? "速限：無限制" : TextFormat("速限：%.0f km/h", st.speedLimitKmh),
                           Vector2{r.x + 16, r.y + 280}, 18, 1, LIGHTGRAY);
                DrawTextEx(assets.uiFont(), TextFormat("通關距離：%.0f m", st.targetDistanceM),
                           Vector2{r.x + 16, r.y + 312}, 18, 1, LIGHTGRAY);
                DrawTextEx(assets.uiFont(), unlocked ? "點擊出發 >>" : "需先通過前一關",
                           Vector2{r.x + 16, r.y + 392}, 22, 1, unlocked ? Color{74, 222, 128, 255} : Color{248, 113, 113, 255});

                if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    selectedStageIdx = i;
                    loadingElapsed   = 0.0f;
                    scene = AppScene::TransitionLoading;
                }
            }
        } else if (scene == AppScene::TransitionLoading) {
            drawMenuParallaxBg(assets, cfg.background, bgParams.menu, W, H, static_cast<float>(GetTime()));
            const auto& st = getStage(selectedStageIdx);
            // 除以 3 秒：與改版前從 3.0 秒倒數進入時的滑入曲線完全相同
            const float animT = gta::core::easeOutCubic(std::clamp(loadingElapsed / 3.0f, 0.0f, 1.0f));
            const float slideX = (1.0f - animT) * -45.0f;

            DrawRectangleRounded(Rectangle{110, 100, W - 220, H - 200}, 0.06f, 8, Color{15, 23, 42, 240});
            DrawRectangleRoundedLinesEx(Rectangle{110, 100, W - 220, H - 200}, 0.06f, 8, 2.5f, SKYBLUE);

            gta::render::drawPortraitFramed(assets, st.tip.portraitPath, Rectangle{146, 136, 320, 390}, slideX);
            DrawTextEx(assets.uiFont(), st.tip.speaker.c_str(), Vector2{152, 540}, 22, 1, SKYBLUE);

            DrawTextEx(assets.uiFont(), TextFormat("NEXT STAGE %d", st.order), Vector2{505, 146}, 20, 1, GOLD);
            DrawTextEx(assets.uiFont(), st.name.c_str(), Vector2{505, 180}, 36, 1, WHITE);
            DrawTextEx(assets.uiFont(),
                       st.speedLimitKmh >= 900.0f ? "本區速限：無限制（純粹求生）" : TextFormat("本區速限：%.0f km/h", st.speedLimitKmh),
                       Vector2{505, 236}, 24, 1, Color{251, 113, 133, 255});

            DrawRectangleRounded(Rectangle{505, 286, 620, 178}, 0.08f, 6, Color{30, 41, 59, 230});
            DrawRectangleRoundedLinesEx(Rectangle{505, 286, 620, 178}, 0.08f, 6, 1.5f, GOLD);
            DrawTextEx(assets.uiFont(), st.tip.headline.c_str(), Vector2{525, 304}, 24, 1, GOLD);
            DrawTextEx(assets.uiFont(), st.tip.memeText.c_str(), Vector2{525, 352}, 20, 1, WHITE);

            if (uiButton(assets.uiFont(), Rectangle{505, 500, 200, 54}, "返回選關 [Esc]", Color{51, 65, 85, 240}, LIGHTGRAY, WHITE, 20)) {
                scene = AppScene::MapSelect;
            }
            if (uiButton(assets.uiFont(), Rectangle{890, 500, 235, 54}, "出發 [Space]", SKYBLUE, WHITE, BLACK, 22)) {
                startStageRun(false);
            }
            const float startPulse = 0.7f + 0.3f * std::sin(static_cast<float>(GetTime()) * 4.0f); // 0.4~1.0，最暗時仍看得到
            DrawTextEx(assets.uiFont(), "按 [Space] 開始", Vector2{505, 574}, 20, 1, Fade(WHITE, startPulse));
        } else if (scene == AppScene::Playing || scene == AppScene::EndingBanner) {
            const auto& stage = getStage(tutorial.active ? 0 : selectedStageIdx);
            const float shakeX = (scene == AppScene::Playing && car.shakeTimer > 0.0f) ? static_cast<float>(GetRandomValue(-8, 8)) : 0.0f;
            const float shakeY = (scene == AppScene::Playing && car.shakeTimer > 0.0f) ? static_cast<float>(GetRandomValue(-6, 6)) : 0.0f;

            Camera2D shakeCam{};
            shakeCam.offset = Vector2{shakeX, shakeY};
            shakeCam.zoom   = 1.0f;
            BeginMode2D(shakeCam);

            const float finishZRel = stage.targetDistanceM - car.distanceM;
            drawOutRunRoadLUT(assets, bgLayout, bgParams, roadGeo, stage, car.distanceM, frameCurveLUT, !tutorial.active, finishZRel);

            std::vector<DrawableSortItem> drawList;
            drawList.reserve(128);
            for (auto e : registry.view<const TransformRoad, const CrosswalkComp>()) {
                const float z = registry.get<const TransformRoad>(e).zRel;
                if (z > 0.5f && z <= 62.0f) drawList.push_back({e, z, 3});
            }
            for (auto e : registry.view<const TransformRoad, const ObstacleComp>()) {
                const float z = registry.get<const TransformRoad>(e).zRel;
                if (z > 0.5f && z <= 62.0f) drawList.push_back({e, z, 1});
            }
            for (auto e : registry.view<const TransformRoad, const PowerupComp>()) {
                const float z = registry.get<const TransformRoad>(e).zRel;
                if (z > 0.5f && z <= 62.0f) drawList.push_back({e, z, 2});
            }
            if (debugUi.enableRoadProps) {
                for (auto e : registry.view<const TransformRoad, const RoadsidePropComp>()) {
                    const float z = registry.get<const TransformRoad>(e).zRel;
                    if (z > 0.6f && z <= 62.0f) drawList.push_back({e, z, 0});
                }
            }
            std::sort(drawList.begin(), drawList.end(),
                      [](const DrawableSortItem& a, const DrawableSortItem& b) { return a.zRel > b.zRel; });

            for (const auto& item : drawList) {
                const auto& tr = registry.get<const TransformRoad>(item.entity);
                const auto proj = roadGeo.projectWithLUT(tr.laneX, tr.zRel, frameCurveLUT);

                if (item.kind == 3) {
                    for (int k = -4; k <= 4; ++k) {
                        DrawRectangle(static_cast<int>(proj.screenX + k * (proj.roadW / 9.0f) - 10.0f * proj.scale),
                                      static_cast<int>(proj.screenY - 14.0f * proj.scale),
                                      static_cast<int>(20.0f * proj.scale),
                                      static_cast<int>(28.0f * proj.scale),
                                      isRedLight ? Color{255, 220, 220, 235} : Color{255, 255, 255, 210});
                    }
                } else if (item.kind == 0) {
                    const auto& prop = registry.get<const RoadsidePropComp>(item.entity);
                    if (const auto* propDef = cfg.findRoadsideProp(prop.themeId)) {
                        gta::render::SpriteDrawOptions opts;
                        opts.drawGroundShadow = true;
                        gta::render::drawRoadSprite(assets, propDef->visual, proj, opts);
                    }
                } else if (item.kind == 2) {
                    const auto& pw = registry.get<const PowerupComp>(item.entity);
                    gta::render::SpriteDrawOptions opts;
                    opts.drawGroundShadow = true;
                    if (pw.type == "guai_guai") {
                        opts.fallbackColor = GREEN;
                        gta::render::drawRoadSprite(assets, guaiGuaiVisual, proj, opts);
                    } else if (pw.type == "megaphone") {
                        opts.fallbackColor = GOLD;
                        gta::render::drawRoadSprite(assets, megaphoneVisual, proj, opts);
                    } else {
                        DrawCircle(static_cast<int>(proj.screenX), static_cast<int>(proj.screenY - 24 * proj.scale),
                                   std::max(8.0f, 22.0f * proj.scale), Color{56, 189, 248, 255});
                        DrawCircleLines(static_cast<int>(proj.screenX), static_cast<int>(proj.screenY - 24 * proj.scale),
                                        std::max(10.0f, 26.0f * proj.scale), WHITE);
                    }
                } else {
                    const auto& ob = registry.get<const ObstacleComp>(item.entity);
                    if (const auto* def = cfg.findObstacle(ob.defId)) {
                        gta::render::SpriteDrawOptions opts;
                        opts.stateName       = ob.state;
                        opts.fallbackColor   = gta::assets::parseHexColor(def->colorHex);
                        opts.debugLabel      = def->name;
                        opts.showDebugBounds = debugUi.showDebugBounds;
                        gta::render::drawRoadSprite(assets, def->visual, proj, opts);
                    }
                }
            }

            for (const auto& b : bullets) {
                if (b.zRel > 0.5f && b.zRel < 60.0f) {
                    const auto bp = roadGeo.projectWithLUT(b.laneX, b.zRel, frameCurveLUT);
                    const float r = std::max(5.0f, 13.0f * bp.scale);
                    DrawCircle(static_cast<int>(bp.screenX), static_cast<int>(bp.screenY - 16 * bp.scale), r, b.color);
                    DrawCircle(static_cast<int>(bp.screenX), static_cast<int>(bp.screenY - 16 * bp.scale), r * 0.45f, WHITE);
                }
            }

            // Draw Intercepting Police Car IN FRONT of player if ahead (zRel > 1.15)
            const bool policeAhead = pursuit.active &&
                (pursuit.phase == gta::sim::PursuitPhase::Intercepting ||
                 (pursuit.phase == gta::sim::PursuitPhase::Overtaking && pursuit.policeRenderZRel > 1.15f));
            if (policeAhead) {
                const auto polProj = roadGeo.projectWithLUT(pursuit.policeLaneX, pursuit.policeRenderZRel, frameCurveLUT);
                gta::render::SpriteDrawOptions polOpts;
                polOpts.drawGroundShadow = true;
                gta::render::drawRoadSprite(assets, policeVisual, polProj, polOpts);
                // Flashing siren halo above roof
                const Color sCol = (static_cast<int>(pursuit.sirenPhase) % 2 == 0) ? RED : BLUE;
                DrawCircle(static_cast<int>(polProj.screenX), static_cast<int>(polProj.screenY - 165 * polProj.scale), 14 * polProj.scale, Fade(sCol, 0.7f));
            }

            // Draw Player Panda AE86
            {
                const auto pProj = roadGeo.projectWithLUT(car.laneX, 1.15f, frameCurveLUT);
                gta::render::SpriteDrawOptions pOpts;
                pOpts.stateName       = "idle";
                pOpts.rotationDeg     = car.bodyRollDeg;
                pOpts.tint            = (runStats.invincibleTimer > 0.0f) ? Color{254, 240, 138, 255} : WHITE;
                pOpts.showDebugBounds = debugUi.showDebugBounds;
                gta::render::drawRoadSprite(assets, cfg.playerVisual, pProj, pOpts);
            }

            // Draw Overtaking Police Car pulling up alongside behind player (zRel <= 1.15)
            if (pursuit.active && pursuit.phase == gta::sim::PursuitPhase::Overtaking && !policeAhead) {
                const auto polProj = roadGeo.projectWithLUT(pursuit.policeLaneX, pursuit.policeRenderZRel, frameCurveLUT);
                gta::render::SpriteDrawOptions polOpts;
                polOpts.drawGroundShadow = true;
                gta::render::drawRoadSprite(assets, policeVisual, polProj, polOpts);
                const Color sCol = (static_cast<int>(pursuit.sirenPhase) % 2 == 0) ? RED : BLUE;
                DrawCircle(static_cast<int>(polProj.screenX), static_cast<int>(polProj.screenY - 165 * polProj.scale), 14 * polProj.scale, Fade(sCol, 0.7f));
            }

            particles.draw();
            EndMode2D();

            if (stage.visibilityFog > 0.01f) {
                const Color fogCol = (stage.sideTheme == "desert_storm")
                    ? Color{180, 110, 45, static_cast<unsigned char>(stage.visibilityFog * 255)}
                    : Color{200, 220, 235, static_cast<unsigned char>(stage.visibilityFog * 180)};
                DrawRectangle(0, 0, cfg.viewport.width, cfg.viewport.height, fogCol);
            }
            if (speedFlashTimer > 0.0f) {
                DrawRectangle(0, 0, cfg.viewport.width, cfg.viewport.height, Fade(WHITE, speedFlashTimer * 2.5f));
            }
            if (pursuit.active) {
                const Color sirenGlow = (static_cast<int>(pursuit.sirenPhase) % 2 == 0) ? Fade(RED, 0.14f) : Fade(BLUE, 0.14f);
                DrawRectangleLinesEx(Rectangle{0, 0, W, H}, 10.0f, sirenGlow);
            }

            // B1：加扣分浮動跳字（畫在 EndMode2D 之後，畫面震動時文字不會跟著抖）
            if (scene == AppScene::Playing) {
                for (const auto& p : scorePopups) {
                    const bool neg   = (p.delta < 0);
                    const float a    = gta::render::scorePopupAlpha(p);
                    const float rise = gta::render::scorePopupRise(p);
                    const Color col  = neg ? Color{248, 113, 113, 255} : Color{250, 204, 21, 255};
                    const char* txt  = neg ? TextFormat("%d", p.delta) : TextFormat("+%d", p.delta);
                    const float size = 58.0f; // 原本 34，使用者覺得可以再大一點
                    const Vector2 tsz = MeasureTextEx(assets.uiFont(), txt, size, 1.0f);
                    const float px = p.x - tsz.x * 0.5f;
                    const float py = p.y - 100.0f * rise - static_cast<float>(p.stackIdx) * 64.0f;
                    DrawTextEx(assets.uiFont(), txt, Vector2{px + 3.0f, py + 3.0f}, size, 1.0f, Fade(BLACK, 0.75f * a));
                    DrawTextEx(assets.uiFont(), txt, Vector2{px, py}, size, 1.0f, Fade(col, a));
                    if (p.combo >= 2) {
                        const char* cmb = TextFormat("COMBO x%d", p.combo);
                        const Vector2 csz = MeasureTextEx(assets.uiFont(), cmb, 28.0f, 1.0f);
                        const float cx = p.x - csz.x * 0.5f;
                        DrawTextEx(assets.uiFont(), cmb, Vector2{cx + 2.0f, py + 62.0f}, 28.0f, 1.0f, Fade(BLACK, 0.75f * a));
                        DrawTextEx(assets.uiFont(), cmb, Vector2{cx, py + 60.0f}, 28.0f, 1.0f, Fade(WHITE, a));
                    }
                }
            }

            // C5：教學中依步驟逐一顯示 HUD 元件，正式關卡全部顯示。
            // 新出現的元件在前 1.5 秒畫一圈金色脈動外框，讓玩家知道是新來的。
            // （左下角的 [Esc] 暫停提示、教學橫幅與 toast 不受這裡管轄，永遠顯示）
            const auto hud    = gta::sim::hudVisibilityFor(tutorial);
            const auto hudNew = gta::sim::hudNewlyUnlocked(tutorial);
            const bool showUnlockGlow = tutorial.active && tutorial.stepTimer < 1.5f;
            auto unlockGlow = [&](bool isNew, Rectangle r) {
                if (!(showUnlockGlow && isNew)) return;
                const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 9.0f);
                DrawRectangleLinesEx(Rectangle{r.x - 4, r.y - 4, r.width + 8, r.height + 8}, 4.0f,
                                     Fade(GOLD, 0.35f + 0.65f * pulse));
            };

            // HUD Top-Left
            if (hud.statusPanel) {
                DrawRectangle(16, 14, 368, 122, Color{15, 23, 42, 225});
                DrawRectangleLines(16, 14, 368, 122, Color{74, 222, 128, 255});
                DrawTextEx(assets.uiFont(),
                           tutorial.active ? "教學練習模式（無傷不扣血）"
                                           : TextFormat("耐久度 HP：%d / %d ｜ 乖乖護盾：%d", runStats.hp, runStats.maxHp, runStats.shield),
                           Vector2{28, 22}, 20, 1, WHITE);
                DrawTextEx(assets.uiFont(),
                           TextFormat("大聲公 [Space] x%d ｜ [H] 說明 ｜ [M] %s", runStats.megaphoneCount, audio.isMuted() ? "靜" : "音"),
                           Vector2{28, 54}, 19, 1, GOLD);
                DrawTextEx(assets.uiFont(),
                           TextFormat("模式：%s ｜ ID：%s", runStats.mode == gta::sim::GameMode::Villain ? "惡棍三寶" : "正常防禦", playerIdBuf),
                           Vector2{28, 88}, 18, 1, runStats.mode == gta::sim::GameMode::Villain ? Color{251, 113, 133, 255} : Color{52, 211, 153, 255});
                unlockGlow(hudNew.statusPanel, Rectangle{16, 14, 368, 122});
            }

            if (hud.gps) {
                drawTopGpsMinimap(assets, registry, car, pursuit, stage, tutorial.active, W);
                unlockGlow(hudNew.gps, gpsRect(W));
            }
            if (hud.pursuitRadar) drawPursuitRadarAndMirror(assets, pursuit, W);

            // HUD Top-Right
            if (hud.scorePanel) {
                DrawRectangle(static_cast<int>(W - 310), 14, 294, 92, Color{15, 23, 42, 225});
                DrawRectangleLines(static_cast<int>(W - 310), 14, 294, 92, GOLD);
                // B1：加扣分時分數放大彈跳並閃色（加分閃白、扣分閃紅），之後回到金色
                const float bounce     = gta::render::scoreBounceScale(scoreBounceSec);
                const float flash      = (scoreBounceSec > 0.0f) ? (scoreBounceSec / gta::render::kScoreBounceSec) : 0.0f;
                const Color flashTo    = scoreBounceNegative ? Color{248, 113, 113, 255} : WHITE;
                const Color scoreColor = Color{
                    static_cast<unsigned char>(GOLD.r + (flashTo.r - GOLD.r) * flash),
                    static_cast<unsigned char>(GOLD.g + (flashTo.g - GOLD.g) * flash),
                    static_cast<unsigned char>(GOLD.b + (flashTo.b - GOLD.b) * flash), 255};
                const float scoreSize  = 26.0f * bounce;
                DrawTextEx(assets.uiFont(), TextFormat("SCORE: %d", runStats.score),
                           Vector2{W - 294, 24 - (scoreSize - 26.0f) * 0.5f}, scoreSize, 1, scoreColor);
                DrawTextEx(assets.uiFont(), TextFormat("罰單：%d 張 ($%d)", runStats.tickets, runStats.finesNtd),
                           Vector2{W - 294, 62}, 19, 1, Color{251, 113, 133, 255});
                unlockGlow(hudNew.scorePanel, Rectangle{W - 310, 14, 294, 92});
            }

            // Contextual Action Prompts (above car!)
            // 教學模式由教學橫幅負責說明，這裡不再重複同一句提示
            if (scene == AppScene::Playing && !isPausedHelp && !tutorial.active) {
                if (pursuit.active && pursuit.distanceBehindM <= 12.0f) {
                    const bool flash = (static_cast<int>(GetTime() * 8.0) % 2 == 0);
                    const char* prompt = (runStats.megaphoneCount > 0)
                        ? "按 [Space 空白鍵] 發射大聲公擊退校警！"
                        : "按住 [Shift + A/D] 飄移集氣加速甩開校警！";
                    DrawRectangleRounded(Rectangle{W * 0.5f - 245, 425, 490, 44}, 0.2f, 6, flash ? Color{180, 83, 9, 240} : Color{15, 23, 42, 235});
                    DrawRectangleRoundedLinesEx(Rectangle{W * 0.5f - 245, 425, 490, 44}, 0.2f, 6, 2.5f, GOLD);
                    DrawTextEx(assets.uiFont(), prompt, Vector2{W * 0.5f - 216, 435}, 21, 1, WHITE);
                } else if (stallTimer > 0.15f) {
                    DrawRectangleRounded(Rectangle{W * 0.5f - 200, 425, 400, 44}, 0.2f, 6, Color{153, 27, 27, 240});
                    DrawTextEx(assets.uiFont(), TextFormat("即將熄火！快按 [W] 加速 (%.1f s)", std::max(0.0f, 2.5f - stallTimer)),
                               Vector2{W * 0.5f - 172, 435}, 21, 1, YELLOW);
                } else if (isRedLight) {
                    DrawRectangle(static_cast<int>(W * 0.5f - 155), 234, 310, 36, Color{153, 27, 27, 230});
                    DrawTextEx(assets.uiFont(), "前方紅燈！按 [S] 減速禮讓行人", Vector2{W * 0.5f - 135, 241}, 20, 1, YELLOW);
                }
            }

            // Tutorial Mission Banner
            if (tutorial.active && scene == AppScene::Playing) {
                const bool showCleared = (tutorial.clearSec > 0.0f);
                if (showCleared) {
                    // 剛完成一步：只顯示「完成」，等倒數結束才換成下一步說明
                    DrawRectangleRounded(Rectangle{16, 150, 480, 108}, 0.1f, 6, Color{20, 83, 45, 240});
                    DrawRectangleRoundedLinesEx(Rectangle{16, 150, 480, 108}, 0.1f, 6, 2.5f, Color{134, 239, 172, 255});
                    // 這一步若有新 HUD 元件出現，第二行用一句話介紹它（此時 tutorial.step 已是剛進入的那一步）
                    const std::string unlockNote = gta::sim::getHudUnlockNote(tutorial.step);
                    DrawTextEx(assets.uiFont(), gta::sim::getTutorialClearedLabel(tutorial.clearedStep).c_str(),
                               Vector2{28, unlockNote.empty() ? 182.0f : 166.0f}, 30, 1, Color{134, 239, 172, 255});
                    if (!unlockNote.empty()) {
                        DrawTextEx(assets.uiFont(), unlockNote.c_str(), Vector2{28, 214}, 19, 1, Color{254, 240, 138, 255});
                    }
                } else {
                    const auto tp = gta::sim::getTutorialPrompt(tutorial);
                    DrawRectangleRounded(Rectangle{16, 150, 480, 108}, 0.1f, 6, Color{6, 78, 59, 235});
                    DrawRectangleRoundedLinesEx(Rectangle{16, 150, 480, 108}, 0.1f, 6, 2.0f, Color{52, 211, 153, 255});
                    DrawTextEx(assets.uiFont(), TextFormat("[%s] %s", tp.stepBadge.c_str(), tp.title.c_str()),
                               Vector2{28, 160}, 21, 1, GOLD);
                    DrawTextEx(assets.uiFont(), tp.instruction.c_str(), Vector2{28, 194}, 18, 1, WHITE);
                }

                if (tutorial.step == gta::sim::TutorialStep::FreePractice && !showCleared) {
                    if (uiButton(assets.uiFont(), Rectangle{16, 268, 220, 42}, "前往正式選關 >>", Color{2, 132, 199, 255}, SKYBLUE, WHITE, 19)) {
                        tutorial.active = false;
                        scene = AppScene::MapSelect;
                    }
                }
            }

            // Bottom-Right Speedometer
            const float spX = W - 196.0f;
            const float spY = H - 148.0f;
            const bool overspeed = (car.speedKmh > stage.speedLimitKmh);
            if (hud.speedometer) {
                DrawRectangle(static_cast<int>(spX), static_cast<int>(spY), 180, 132, Color{15, 23, 42, 228});
                DrawRectangleLinesEx(Rectangle{spX, spY, 180, 132}, 3.0f, overspeed ? RED : SKYBLUE);
                DrawTextEx(assets.uiFont(), TextFormat("%.0f km/h", car.speedKmh),
                           Vector2{spX + 24.0f, spY + 26.0f}, 34, 1, overspeed ? Color{248, 113, 113, 255} : Color{74, 222, 128, 255});
                DrawTextEx(assets.uiFont(),
                           stage.speedLimitKmh >= 900.0f ? "速限：無限制" : TextFormat("速限：%.0f km/h", stage.speedLimitKmh),
                           Vector2{spX + 22.0f, spY + 88.0f}, 19, 1, GOLD);
                unlockGlow(hudNew.speedometer, Rectangle{spX, spY, 180, 132});
            }

            // toast 往上移 44px，把左下角最底下留給 [Esc] 暫停提示
            const int toastY = static_cast<int>(H) - 100;
            if (toastTtl > 0.0f && scene == AppScene::Playing) {
                DrawRectangle(16, toastY, 560, 44, Color{15, 23, 42, 232});
                DrawRectangleLines(16, toastY, 560, 44, GOLD);
                DrawTextEx(assets.uiFont(), toastText.c_str(), Vector2{28, static_cast<float>(toastY) + 10.0f}, 20, 1, GOLD);
            }

            // 常駐的暫停提示：不屬於任何會被教學隱藏的 HUD 群組（C5），新手一開始就看得到怎麼暫停離開
            if (scene == AppScene::Playing && !isPausedHelp) {
                // 做成有底色與外框的小標籤，不再是一行灰色小字；每局前 6 秒外框會脈動吸引注意
                const Rectangle escTag{16, H - 42.0f, 132, 32};
                const bool attract = runStats.elapsedSec < 6.0f;
                const float pulse  = attract ? (0.55f + 0.45f * std::sin(static_cast<float>(GetTime()) * 7.0f)) : 0.85f;
                DrawRectangleRounded(escTag, 0.3f, 6, Color{15, 23, 42, 225});
                DrawRectangleRoundedLinesEx(escTag, 0.3f, 6, 2.0f, Fade(GOLD, pulse));
                DrawTextEx(assets.uiFont(), "[Esc] 暫停", Vector2{escTag.x + 12.0f, escTag.y + 6.0f}, 20, 1, WHITE);
            }

            // Dramatic 1.65s Freeze-Frame Ending Banner!
            if (scene == AppScene::EndingBanner) {
                const bool isWin = (runStats.outcome == gta::sim::RunOutcome::Completed);
                DrawRectangle(0, static_cast<int>(H * 0.5f - 82), static_cast<int>(W), 164, Color{9, 13, 22, 230});
                DrawLineEx(Vector2{0, H * 0.5f - 82}, Vector2{W, H * 0.5f - 82}, 4.0f, isWin ? Color{52, 211, 153, 255} : RED);
                DrawLineEx(Vector2{0, H * 0.5f + 82}, Vector2{W, H * 0.5f + 82}, 4.0f, isWin ? Color{52, 211, 153, 255} : RED);

                const std::string hl = gta::sim::outcomeHeadline(runStats.outcome);
                const std::string dt = gta::sim::outcomeDetail(runStats.outcome);
                const Vector2 hlSz = MeasureTextEx(assets.uiFont(), hl.c_str(), 44, 1.5f);
                const Vector2 dtSz = MeasureTextEx(assets.uiFont(), dt.c_str(), 21, 1.0f);
                DrawTextEx(assets.uiFont(), hl.c_str(), Vector2{(W - hlSz.x) * 0.5f, H * 0.5f - 48}, 44, 1.5f, isWin ? GOLD : Color{251, 113, 133, 255});
                DrawTextEx(assets.uiFont(), dt.c_str(), Vector2{(W - dtSz.x) * 0.5f, H * 0.5f + 18}, 21, 1.0f, WHITE);
            }

            // In-Game Pause / Help Overlay
            if (scene == AppScene::Playing && isPausedHelp) {
                bool closeHelp = false, retMenu = false, restartRun = false;
                drawHelpOverlay(assets, W, H, true, closeHelp, retMenu, restartRun);
                if (closeHelp) isPausedHelp = false;
                if (restartRun) pendingRestart = true;
                if (retMenu) {
                    isPausedHelp = false;
                    tutorial.active = false;
                    scene = AppScene::MapSelect;
                }
            }
        } else if (scene == AppScene::ResultReport) {
            drawMenuParallaxBg(assets, cfg.background, bgParams.menu, W, H, static_cast<float>(GetTime()));
            const auto& st = getStage(selectedStageIdx);
            const bool isWin = (runStats.outcome == gta::sim::RunOutcome::Completed);

            DrawRectangleRounded(Rectangle{160, 60, W - 320, H - 120}, 0.05f, 8, Color{15, 23, 42, 245});
            DrawRectangleRoundedLinesEx(Rectangle{160, 60, W - 320, H - 120}, 0.05f, 8, 3.0f, isWin ? Color{52, 211, 153, 255} : Color{251, 113, 133, 255});

            DrawTextEx(assets.uiFont(), gta::sim::outcomeHeadline(runStats.outcome).c_str(),
                       Vector2{196, 84}, 26, 1, isWin ? Color{52, 211, 153, 255} : Color{251, 113, 133, 255});
            DrawTextEx(assets.uiFont(), gta::sim::outcomeDetail(runStats.outcome).c_str(),
                       Vector2{196, 120}, 18, 1, LIGHTGRAY);

            DrawTextEx(assets.uiFont(), TextFormat("交通違規與事故鑑定報告 — Stage %d：%s", st.order, st.name.c_str()),
                       Vector2{196, 158}, 28, 1, WHITE);
            DrawTextEx(assets.uiFont(), TextFormat("綜合駕駛稱號：%s", lastTitleBadge.c_str()), Vector2{196, 202}, 24, 1, GOLD);

            DrawTextEx(assets.uiFont(), TextFormat("最終積分：%d", runStats.score), Vector2{196, 256}, 24, 1, SKYBLUE);
            DrawTextEx(assets.uiFont(), TextFormat("行駛時間 / 距離：%.1f s / %.0f m", runStats.elapsedSec, runStats.distanceM), Vector2{196, 296}, 22, 1, WHITE);
            DrawTextEx(assets.uiFont(), TextFormat("超速與違規罰單：%d 張 ($%d)", runStats.tickets, runStats.finesNtd), Vector2{196, 336}, 22, 1, Color{251, 113, 133, 255});
            DrawTextEx(assets.uiFont(), TextFormat("極限擦彈 (Graze)：%d 次", runStats.grazeCount), Vector2{196, 376}, 22, 1, GOLD);
            DrawTextEx(assets.uiFont(), TextFormat("腳踏車 / 行人傷亡：%d 人 ｜ 保育類動物傷亡：%d 隻", runStats.softCasualties, runStats.animalCasualties),
                       Vector2{196, 416}, 22, 1, ORANGE);

            if (runStats.animalCasualties > 0) {
                DrawTextEx(assets.uiFont(), "特別備註：因保育類動物傷亡數大於 0，動保團體已介入調查！",
                           Vector2{196, 466}, 20, 1, YELLOW);
            }

            if (uiButton(assets.uiFont(), Rectangle{196, 548, 210, 56}, "回關卡選擇", Color{51, 65, 85, 240}, LIGHTGRAY, WHITE, 22)) {
                scene = AppScene::MapSelect;
            }
            if (uiButton(assets.uiFont(), Rectangle{430, 548, 210, 56}, "再挑戰一次", SKYBLUE, WHITE, BLACK, 22)) {
                loadingElapsed = 0.0f;
                scene = AppScene::TransitionLoading;
            }
            if (isWin && selectedStageIdx < static_cast<int>(cfg.stages.size()) - 1) {
                if (uiButton(assets.uiFont(), Rectangle{664, 548, 240, 56}, "挑戰下一關 >>", Color{16, 185, 129, 255}, WHITE, BLACK, 22)) {
                    selectedStageIdx++;
                    loadingElapsed = 0.0f;
                    scene = AppScene::TransitionLoading;
                }
            }
        }

        // Dear ImGui Overlay
        rlImGuiBegin();
        if (scene == AppScene::IdInput) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f - 210.0f, H * 0.5f - 100.0f), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(420, 185), ImGuiCond_Always);
            if (ImGui::Begin("輸入駕駛員 ID", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse)) {
                ImGui::Text("請輸入暱稱（將記錄至排行榜 leaderboard.json）：");
                ImGui::InputText("##DriverID", playerIdBuf, sizeof(playerIdBuf));
                ImGui::Spacing();
                if (ImGui::Button("確認並進入選關", ImVec2(210, 38)) || (IsKeyPressed(KEY_ENTER) && frameNo != idInputOpenedFrame)) {
                    if (std::strlen(playerIdBuf) == 0) std::strncpy(playerIdBuf, "無名車神", sizeof(playerIdBuf) - 1);
                    profile.lastPlayerId = playerIdBuf;
                    scene = AppScene::MapSelect;
                }
                ImGui::SameLine();
                if (ImGui::Button("返回", ImVec2(120, 38)) || IsKeyPressed(KEY_ESCAPE)) {
                    scene = AppScene::TitleMenu;
                }
            }
            ImGui::End();
        }

        if (scene == AppScene::Playing && !isPausedHelp) {
            debugUi.ecsEntityCount = registry.view<TransformRoad>().size();
            debugUi.particleCount  = particles.activeCount();
            bool stageChanged = false;
            gta::ui::drawM1DebugPanel(debugUi, cfg, configLoader, assets, car, stageChanged);
            if (debugUi.testScorePopupDelta != 0) {
                onScoreEvent(debugUi.testScorePopupDelta, debugUi.testScorePopupDelta > 0 ? 3 : 0);
                debugUi.testScorePopupDelta = 0;
            }
            if (stageChanged) {
                selectedStageIdx = debugUi.selectedStageIdx;
                startStageRun(false);
            }
        }
        rlImGuiEnd();

        EndDrawing();
    }

    audio.shutdown();
    assets.unloadAll();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
