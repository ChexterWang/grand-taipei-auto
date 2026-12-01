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
#include "sim/DriftBar.hpp"
#include "sim/EventLog.hpp"
#include "sim/GpsLayout.hpp"
#include "sim/HpBarAnim.hpp"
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
    bool sky     = false;
    bool ground  = false;
    bool menu    = false;
    bool skyline = false;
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

/// 依 sky_bands 色表繪製「階梯色帶」天空（取代平滑漸層 / 圖檔）。
/// 回傳 false 代表沒有色表，呼叫端自行退回圖檔或兩色漸層。
/// 段與段之間 +1px 重疊防縫隙（與 roadStrip 同一慣例），最後一段不超出 dst 底邊。
bool drawSkyBands(const std::vector<gta::config::SkyBand>& bands,
                  float x, float y, float w, float h) {
    if (bands.empty() || w <= 0.0f || h <= 0.0f) return false;
    std::vector<float> tops;
    tops.reserve(bands.size());
    for (const auto& b : bands) tops.push_back(b.y);
    const auto rects = gta::render::skyBandRects(tops, h);
    const int x0    = static_cast<int>(std::floor(x));
    const int wInt  = static_cast<int>(std::ceil(w));
    const int limit = static_cast<int>(std::ceil(y + h));
    for (size_t i = 0; i < rects.size(); ++i) {
        const int y0 = static_cast<int>(std::floor(y + rects[i].y0));
        int yBot = static_cast<int>(std::ceil(y + rects[i].y1)) + 1;   // +1 防縫隙
        if (yBot > limit) yBot = limit;
        const int hh = yBot - y0;
        if (hh <= 0) continue;
        DrawRectangle(x0, y0, wInt, hh, gta::assets::parseHexColor(bands[i].hex));
    }
    return true;
}

/// 遠景剪影：由 far 到 near 依序畫，每層單色平塗、無描邊。
/// 天空矩形 = (x, y, w, skyH)，地平線 = y + skyH；tile 寬 = w，高度預算 = L.height × skyH，
/// 全部相對於天空矩形，所以遊戲全螢幕（x=0, y=0）與選關卡片 thumb 都用同一份算式。
/// 幾何超出天空矩形左右邊界的部分在 skylineFillTriangles 內裁掉（thumb 不會溢到隔壁卡片）。
/// 回傳是否有畫到東西（空設定 → 呼叫端維持只有色帶天空）。
bool drawSkyline(const std::vector<gta::config::SkylineLayer>& layers,
                 float x, float y, float w, float skyH, float distanceM, float curveOffset) {
    if (layers.empty() || w <= 0.0f || skyH <= 0.0f) return false;
    const float horizonY = y + skyH;
    bool drew = false;
    for (const auto& L : layers) {
        std::vector<float> xs, hs;
        xs.reserve(L.points.size());
        hs.reserve(L.points.size());
        for (const auto& p : L.points) { xs.push_back(p.x); hs.push_back(p.h); }

        const float scroll = distanceM * L.scrollPxPerM + curveOffset * L.curveGain;
        const Color col    = gta::assets::parseHexColor(L.hex);
        for (float xOff : gta::render::skylineTileOffsets(scroll, w, w)) {
            const auto top = gta::render::skylineTopEdge(xs, hs, w, horizonY, L.height * skyH, x + xOff);
            // 逐欄填色（不用扇形：輪廓有上坡時扇形會蓋到輪廓上方，見 skylineFillTriangles）
            for (const auto& t : gta::render::skylineFillTriangles(top, horizonY, x, x + w)) {
                DrawTriangle(Vector2{t.a.x, t.a.y}, Vector2{t.b.x, t.b.y}, Vector2{t.c.x, t.c.y}, col);
                drew = true;
            }
        }
    }
    return drew;
}

/// 地平線以下的地面色。遊戲中與選關卡片 thumb 共用，避免兩處各寫一份而漂移。
Color stageGroundColor(const gta::config::StageDef& stage) {
    return (stage.sideTheme == "desert_storm") ? Color{92, 64, 40, 255}
                                               : Color{28, 38, 46, 255};
}

/// 全畫面能見度霧的顏色（alpha 已含 visibilityFog 強度）。遊戲中與選關卡片 thumb 共用。
Color stageFogColor(const gta::config::StageDef& stage) {
    return (stage.sideTheme == "desert_storm")
        ? Color{180, 110, 45, static_cast<unsigned char>(stage.visibilityFog * 255)}
        : Color{200, 220, 235, static_cast<unsigned char>(stage.visibilityFog * 180)};
}

/// 選關卡片 thumb：用「遊戲中同一份」色帶天空 + 地面 + 路面三角（+ 同一層霧），縮成一張小場景。
/// 版型沿用舊 PNG thumb（天空約佔上 54%、路面三角由地平線中央向下展開），
/// 這樣卡片看到的就是進關後看到的配色，而不是另一套圖。
void drawStageThumbScene(const gta::config::StageDef& st, const gta::render::RectF& t, bool unlocked,
                         const std::vector<gta::config::SkylineLayer>* skyline) {
    const float x = std::floor(t.x), y = std::floor(t.y), w = std::floor(t.w), h = t.h;
    const float skyH = std::floor(h * gta::render::kCardThumbHorizon);
    drawSkyBands(st.skyBands, x, y, w, skyH);
    // 遠景與遊戲中同一套資料；tile 寬 = thumb 寬，所以縮小後比例不變。
    // 卡片是靜態預覽，距離給 0（不捲動）。
    if (skyline) drawSkyline(*skyline, x, y, w, skyH, 0.0f, 0.0f);
    DrawRectangle(static_cast<int>(x), static_cast<int>(y + skyH), static_cast<int>(w),
                  static_cast<int>(h - skyH), stageGroundColor(st));
    const Vector2 apex{x + w * 0.5f, y + skyH};
    const float halfBase = w * gta::render::kCardThumbRoadHalfBase;
    DrawTriangle(apex, Vector2{apex.x - halfBase, y + h}, Vector2{apex.x + halfBase, y + h},
                 gta::assets::parseHexColor(st.roadHex));
    if (st.visibilityFog > 0.01f) DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w),
                                                static_cast<int>(h), stageFogColor(st));
    if (!unlocked) DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w),
                                 static_cast<int>(h), Color{15, 23, 42, 140});   // 與鎖定卡片底色同調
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
    float finishZRel,
    const std::vector<gta::config::SkylineLayer>* skyline
) {
    const int W = static_cast<int>(geo.viewportW);
    const int H = static_cast<int>(geo.viewportH);
    const int horizonY = static_cast<int>(geo.horizonY);

    // 優先級：色帶色表（極小色版質感）> 天空圖檔（可捲動）> 兩色漸層（舊行為）
    const bool hasBands = bg.sky && !stage.skyBands.empty();
    const Texture2D* sky = (!hasBands && bg.sky && !stage.skyImage.empty())
        ? assets.getTexture(stage.skyImage, false,
                            gta::assets::TexFilter::Bilinear, gta::assets::TexWrap::Repeat)
        : nullptr;
    if (hasBands) {
        drawSkyBands(stage.skyBands, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(horizonY));
    } else if (sky) {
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

    // 遠景剪影：在天空之後、地面之前，所以任何些微超出地平線的點會被地面蓋掉
    if (bg.skyline && skyline) {
        drawSkyline(*skyline, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(horizonY),
                    distanceM, lut.offsetAtP(0.0f));
    }

    DrawRectangle(0, horizonY, W, H - horizonY, stageGroundColor(stage));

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

/// V2-5：GPS 拆成兩塊。進度條在中上 (W/2 - 200, 14) 400×44；4 線道雷達在右欄 (W - 196, 118) 180×434，
/// 夾在分數面板與車速表之間。繪製與教學解鎖提示外框共用這兩個矩形，避免兩處各寫一份數字。
Rectangle gpsProgressRect(float viewportW) {
    return Rectangle{viewportW * 0.5f - gta::sim::kGpsBarW * 0.5f, 14.0f, gta::sim::kGpsBarW, gta::sim::kGpsBarH};
}

Rectangle gpsRadarRect(float viewportW) {
    return Rectangle{viewportW - 196.0f, 118.0f, gta::sim::kGpsRadarW, gta::sim::kGpsRadarH};
}

/// 兩塊 GPS 面板共用的底色與邊框：平常粉紅邊，有校警追捕時紅邊。
void drawGpsFrame(const Rectangle& r, bool pursuitActive) {
    DrawRectangleRec(r, Color{15, 23, 42, 228});
    DrawRectangleLinesEx(r, 1.0f, pursuitActive ? Color{239, 68, 68, 255} : Color{236, 72, 153, 255});
}

/// 中上進度條：第一行「已跑 / 目標 m」，下方軌道由「起」到終點旗；藍點是車、粉色是已跑部分，
/// 藍點右方的白色細線標出前方 56 m 的範圍，範圍內的障礙在軌道下方畫小色點（硬障礙紅、軟障礙橘、道具金）。
/// 障礙是依時間在前方約 60 m 才生成，不是整關預先排好，所以只看得到前方 56 m 那一小段。教學沒有終點距離，不畫這塊。
void drawGpsProgressBar(
    const gta::assets::AssetManager& assets,
    const entt::registry& registry,
    const gta::sim::CarState& car,
    const gta::sim::PursuitState& pursuit,
    const gta::config::StageDef& stage,
    float viewportW
) {
    using namespace gta::sim;
    const Rectangle r = gpsProgressRect(viewportW);
    drawGpsFrame(r, pursuit.active);

    const Font& font = assets.uiFont();
    const char* label = TextFormat("%.0f / %.0f m", car.distanceM, stage.targetDistanceM);
    const Vector2 lsz = MeasureTextEx(font, label, 16, 1);
    DrawTextEx(font, label, Vector2{r.x + (r.width - lsz.x) * 0.5f, r.y + 2.0f}, 16, 1, Color{226, 232, 240, 255});

    const float prog = gpsProgress(car.distanceM, stage.targetDistanceM);
    const float xc   = r.x + gpsTrackCarX(prog);
    const float ly   = r.y + kGpsTrackY;
    DrawRectangleRec(Rectangle{r.x + kGpsTrackX0, ly - 3.0f, kGpsTrackLen, 6.0f}, Color{51, 65, 85, 255});
    DrawRectangleRec(Rectangle{r.x + kGpsTrackX0, ly - 3.0f, prog * kGpsTrackLen, 6.0f}, Color{244, 114, 182, 255});
    DrawRectangleRec(Rectangle{xc, ly - 8.0f, gpsLookAheadLenPx(prog, stage.targetDistanceM), 2.0f}, Fade(WHITE, 0.55f));

    auto tick = [&](float zRel, Color c) {
        if (zRel <= 0.0f || zRel >= kGpsLookAheadM) return;
        const float x = r.x + gpsObstacleTickX(prog, zRel, stage.targetDistanceM);
        DrawRectangleRec(Rectangle{x - 1.0f, ly + 6.0f, 3.0f, 7.0f}, c);
    };
    for (auto e : registry.view<const TransformRoad, const ObstacleComp>()) {
        tick(registry.get<const TransformRoad>(e).zRel, registry.get<const ObstacleComp>(e).isHard ? Color{239, 68, 68, 255} : Color{255, 161, 0, 255});
    }
    for (auto e : registry.view<const TransformRoad, const PowerupComp>()) {
        tick(registry.get<const TransformRoad>(e).zRel, Color{255, 203, 0, 255});
    }

    DrawCircleV(Vector2{xc, ly}, 6.0f, Color{102, 191, 255, 255});
    DrawRectangleRec(Rectangle{r.x + kGpsTrackX1 + 4.0f, ly - 7.0f, 8.0f, 14.0f}, Color{255, 203, 0, 255});   // 終點旗
    DrawTextEx(font, "起", Vector2{r.x + 8.0f, r.y + 20.0f}, 14, 1, Color{226, 232, 240, 255});
    DrawTextEx(font, "終", Vector2{r.x + 382.0f, r.y + 20.0f}, 14, 1, Color{226, 232, 240, 255});
}

/// 右欄 4 線道雷達：標題「4 線道 GPS」，三條車道分隔線，前方 56 m 內的障礙與道具，玩家藍點在最下方一列。
/// 不在雷達上畫校警位置：校警由畫面中間的圓圈負責（避免兩處重複，也避免和玩家點重疊）。
void drawGpsRadar(
    const gta::assets::AssetManager& assets,
    const entt::registry& registry,
    const gta::sim::CarState& car,
    const gta::sim::PursuitState& pursuit,
    float viewportW
) {
    using namespace gta::sim;
    const Rectangle r = gpsRadarRect(viewportW);
    drawGpsFrame(r, pursuit.active);
    DrawTextEx(assets.uiFont(), "4 線道 GPS", Vector2{r.x + 10.0f, r.y + 6.0f}, 16, 1, Color{226, 232, 240, 255});

    for (int i = 1; i <= 3; ++i) {
        const float lx = r.x + kGpsRadarSX + static_cast<float>(i) * kGpsRadarSW / 4.0f;
        DrawRectangleRec(Rectangle{lx, r.y + kGpsRadarSY, 1.0f, kGpsRadarSH}, Color{148, 163, 184, 80});
    }
    auto dot = [&](const TransformRoad& tr, float radius, Color c) {
        if (tr.zRel <= 0.0f || tr.zRel >= kGpsLookAheadM) return;
        DrawCircleV(Vector2{r.x + gpsRadarX(tr.laneX), r.y + gpsRadarY(tr.zRel)}, radius, c);
    };
    for (auto e : registry.view<const TransformRoad, const ObstacleComp>()) {
        const bool hard = registry.get<const ObstacleComp>(e).isHard;
        dot(registry.get<const TransformRoad>(e), hard ? 6.0f : 4.5f, hard ? Color{239, 68, 68, 255} : Color{255, 161, 0, 255});
    }
    for (auto e : registry.view<const TransformRoad, const PowerupComp>()) {
        dot(registry.get<const TransformRoad>(e), 5.5f, Color{255, 203, 0, 255});
    }
    DrawCircleV(Vector2{r.x + gpsRadarX(car.laneX), r.y + gpsRadarPlayerY()}, 7.0f, Color{102, 191, 255, 255});
}

/// V2-6：校警追捕圓圈與後視鏡，取代原本的追捕條。
/// 圓圈：中心在畫面正中央、半徑 64、邊線 3 px（外加 1 px 黑色細邊）。紅色三角形指向校警的方向
/// （bearingDeg 由 sim 的 pursuitBearingDeg 算出、再由呼叫端用 easeBearingDeg 平滑），旁邊寫距離（一位小數）；攔截階段改寫「攔截！」。
/// 邊線與距離字的顏色依 pursuitCloseTier：超過 20 m 灰白、8 到 20 m 橘、8 m 以內紅，且 8 m 以內整組以 0.5 秒週期閃爍。
/// 後視鏡：只在「後方逼近且小於 28 m」時顯示，鏡中是警車正面（取不到新素材時退回舊素材，不讓鏡子空白）。
void drawPursuitRingAndMirror(
    gta::assets::AssetManager& assets,
    const gta::sim::PursuitState& pursuit,
    float bearingDeg,
    float viewportW,
    float viewportH
) {
    using namespace gta::sim;
    if (!pursuit.active) return;

    const Font& font = assets.uiFont();
    const Vector2 c{viewportW * 0.5f, viewportH * 0.5f};
    constexpr float R = 64.0f;
    const float d = pursuit.distanceBehindM;
    const bool intercept = (pursuit.phase == PursuitPhase::Intercepting) || d <= 0.2f;
    const int tier = pursuitCloseTier(d);
    const Color tierCol = (tier == 0) ? Color{226, 232, 240, 255} : (tier == 1 ? Color{255, 161, 0, 255} : Color{239, 68, 68, 255});
    const float flash = (tier == 2 && std::fmod(GetTime(), 0.5) >= 0.25) ? 0.6f : 1.0f;

    DrawRing(c, R + 1.5f, R + 2.5f, 0.0f, 360.0f, 72, Fade(BLACK, 0.45f * flash));
    DrawRing(c, R - 1.5f, R + 1.5f, 0.0f, 360.0f, 72, Fade(tierCol, 0.6f * flash));

    const float th = bearingDeg * DEG2RAD;
    const Vector2 dir{std::sin(th), -std::cos(th)};     // 0° = 正上方，順時針
    const Vector2 perp{std::cos(th), std::sin(th)};
    auto triangle = [&](Vector2 off, Color col) {
        const Vector2 b{c.x + dir.x * (R + 3.0f) + off.x, c.y + dir.y * (R + 3.0f) + off.y};
        const Vector2 tip{c.x + dir.x * (R + 25.0f) + off.x, c.y + dir.y * (R + 25.0f) + off.y};
        const Vector2 p1{b.x + perp.x * 12.0f, b.y + perp.y * 12.0f};
        const Vector2 p2{b.x - perp.x * 12.0f, b.y - perp.y * 12.0f};
        DrawTriangle(tip, p1, p2, col);   // raylib 只畫逆時針的三角形，兩種順序都畫，不用管旋轉後的方向
        DrawTriangle(tip, p2, p1, col);
    };
    for (const Vector2 off : {Vector2{-1.5f, -1.5f}, Vector2{1.5f, -1.5f}, Vector2{-1.5f, 1.5f}, Vector2{1.5f, 1.5f}}) {
        triangle(off, Fade(BLACK, 0.22f * flash));   // 約 3 px 的黑色陰影
    }
    triangle(Vector2{0.0f, 0.0f}, Fade(Color{239, 68, 68, 255}, flash));

    const char* txt = intercept ? "攔截！" : TextFormat("%.1f m", d);
    const Vector2 sz = MeasureTextEx(font, txt, 26, 1);
    const Vector2 a{c.x + dir.x * (R + 36.0f), c.y + dir.y * (R + 36.0f)};
    const float tx = (dir.x > 0.4f) ? a.x : (dir.x < -0.4f ? a.x - sz.x : a.x - sz.x * 0.5f);
    const float ty = (std::fabs(dir.x) > 0.4f) ? a.y - sz.y * 0.5f : (dir.y > 0.0f ? a.y : a.y - sz.y);
    for (int i = 0; i < 8; ++i) {
        const float ang = static_cast<float>(i) * (PI / 4.0f);
        DrawTextEx(font, txt, Vector2{tx + 1.5f * std::cos(ang), ty + 1.5f * std::sin(ang)}, 26, 1, Fade(BLACK, 0.85f * flash));
    }
    DrawTextEx(font, txt, Vector2{tx, ty}, 26, 1, Fade(tierCol, flash));

    // 後視鏡（只在後方逼近且小於 28 m）
    if (pursuit.phase == PursuitPhase::Chasing && d < 28.0f) {
        const Color sirenCol = (static_cast<int>(pursuit.sirenPhase) % 2 == 0) ? RED : Color{56, 189, 248, 255};
        const Rectangle mir{viewportW * 0.5f - 84.0f, 64.0f, 168.0f, 62.0f};
        DrawRectangleRounded(mir, 0.2f, 6, Color{15, 23, 42, 225});
        DrawRectangleRoundedLinesEx(mir, 0.2f, 6, 2.0f, sirenCol);
        DrawTextEx(font, "後視鏡", Vector2{mir.x + 8.0f, mir.y + 4.0f}, 14, 1, LIGHTGRAY);

        const Texture2D* polTex = assets.getTexture("assets/sprites/obs_police_front.png", false);
        if (polTex == nullptr) polTex = assets.getTexture("assets/sprites/obs_police_pursuit.png", false);
        if (polTex != nullptr) {
            const float mScale = std::clamp(1.0f - (d / 28.0f), 0.25f, 0.95f);
            const float dw = 92.0f * mScale;
            const float dh = 68.0f * mScale;
            DrawTexturePro(*polTex,
                           Rectangle{0, 0, static_cast<float>(polTex->width), static_cast<float>(polTex->height)},
                           Rectangle{mir.x + mir.width * 0.5f - dw * 0.5f, mir.y + mir.height - dh + 4.0f, dw, dh},
                           Vector2{0, 0}, 0.0f, WHITE);
        }
    }
}

/// V2-3：事件 log 的分類色條與小標顏色。
Color logKindColor(gta::sim::LogKind k) {
    switch (k) {
        case gta::sim::LogKind::Gain:        return Color{250, 204, 21, 255};
        case gta::sim::LogKind::Loss:        return Color{248, 113, 113, 255};
        case gta::sim::LogKind::Shield:      return Color{74, 222, 128, 255};
        case gta::sim::LogKind::Info:        return Color{203, 213, 225, 255};
        case gta::sim::LogKind::DriftBlue:   return Color{102, 191, 255, 255};
        case gta::sim::LogKind::DriftOrange: return Color{255, 161, 0, 255};
        case gta::sim::LogKind::DriftPink:   return Color{244, 114, 182, 255};
    }
    return WHITE;
}

Color logToneColor(gta::sim::LogTagTone tone) {
    switch (tone) {
        case gta::sim::LogTagTone::Gold:   return Color{250, 204, 21, 255};
        case gta::sim::LogTagTone::Red:    return Color{248, 113, 113, 255};
        case gta::sim::LogTagTone::Orange: return Color{251, 146, 60, 255};
        case gta::sim::LogTagTone::Green:  return Color{74, 222, 128, 255};
        case gta::sim::LogTagTone::Grey:   return Color{203, 213, 225, 255};
    }
    return WHITE;
}

/// V2-3：左下事件 log，取代原本的 toast。容器 (16,490) 440×178，列由下往上堆、最新的在最下面，
/// 底緣 y = 668（剛好在 [Esc] 標籤上方）。每行高 30、行距 4，底色 rgba(15,23,42,.86)，左側 4 px 分類色條，
/// 主文字字級 20、白色；小標靠右，字級 20、依類別著色、彼此相距 12 px。新行從左邊滑入（26 px、0.16 秒），
/// 存活與淡出由 sim 的 logRowAlpha 決定。
void drawEventLog(gta::assets::AssetManager& assets, const gta::sim::EventLog& log) {
    constexpr float kLeft = 16.0f, kBottom = 668.0f, kWidth = 440.0f, kRowH = 30.0f, kRowGap = 4.0f;
    constexpr float kSlideSec = 0.16f, kSlidePx = 26.0f;
    const int n = static_cast<int>(log.rows.size());
    for (int i = 0; i < n; ++i) {
        const auto& row = log.rows[static_cast<size_t>(i)];
        const int fromNewest = n - 1 - i;
        const float y     = kBottom - kRowH - static_cast<float>(fromNewest) * (kRowH + kRowGap);
        const float u     = std::clamp(row.ageSec / kSlideSec, 0.0f, 1.0f);
        const float slide = 1.0f - (1.0f - u) * (1.0f - u);   // ease-out
        const float a     = gta::sim::logRowAlpha(row) * slide;
        const float x     = kLeft - kSlidePx * (1.0f - slide);
        DrawRectangleRec(Rectangle{x, y, kWidth, kRowH}, Fade(Color{15, 23, 42, 255}, 0.86f * a));
        DrawRectangleRec(Rectangle{x, y, 4.0f, kRowH}, Fade(logKindColor(row.kind), a));
        DrawTextEx(assets.uiFont(), row.text.c_str(), Vector2{x + 14.0f, y + 5.0f}, 20, 1, Fade(WHITE, a));
        float rx = x + kWidth - 10.0f;
        for (auto it = row.tags.rbegin(); it != row.tags.rend(); ++it) {
            const Vector2 sz = MeasureTextEx(assets.uiFont(), it->text.c_str(), 20, 1);
            rx -= sz.x;
            DrawTextEx(assets.uiFont(), it->text.c_str(), Vector2{rx, y + 5.0f}, 20, 1, Fade(logToneColor(it->tone), a));
            rx -= 12.0f;
        }
    }
}

/// V2-4：車下的飄移集氣條。200×14、水平置中在玩家車的畫面 x、y = 車子錨點 y + 21，右緣不超過 1076（車速表左緣再留 8 px）。
/// 三段（藍、橘、粉）寬度正比於各階門檻，邊框為該階顏色、底為該色 alpha 0.2、填色為實色；粉色集滿時外發光。
/// 條下方一行效果字，數字取自 sim 的 driftRelease* 函式。
void drawDriftBar(gta::assets::AssetManager& assets, const gta::sim::DriftBarAnim& bar,
                  float t1, float t2, float t3, float carScreenX, float carScreenY, bool policeChasing) {
    using namespace gta::sim;
    if (bar.alpha <= 0.0f) return;
    const float a = bar.alpha;
    const Color tierCol[3] = {Color{102, 191, 255, 255}, Color{255, 161, 0, 255}, Color{244, 114, 182, 255}};
    const DriftBarGeometry geo = driftBarGeometry(t1, t2, t3);
    const float left = driftBarLeftX(carScreenX, 16.0f, 1076.0f);
    const float top  = carScreenY + 21.0f;
    for (int i = 0; i < 3; ++i) {
        const Rectangle r{left + geo.x[i], top, geo.w[i], kDriftBarHeightPx};
        DrawRectangleRounded(r, 0.43f, 4, Fade(tierCol[i], 0.2f * a));
        const float fill = driftBarSegmentFill(t1, t2, t3, bar.shownTimer, i);
        if (fill > 0.0f) DrawRectangleRounded(Rectangle{r.x, r.y, r.width * fill, r.height}, 0.43f, 4, Fade(tierCol[i], a));
        DrawRectangleRoundedLinesEx(Rectangle{r.x + 2, r.y + 2, r.width - 4, r.height - 4}, 0.2f, 4, 2.0f, Fade(tierCol[i], a));
        if (i == 2 && fill >= 1.0f) {
            // 粉色集滿：外發光（約 12 px）
            for (int g = 1; g <= 6; ++g) {
                const float e = static_cast<float>(g) * 2.0f;
                DrawRectangleRoundedLinesEx(Rectangle{r.x - e, r.y - e, r.width + 2 * e, r.height + 2 * e}, 0.43f, 4, 2.0f,
                                            Fade(tierCol[2], 0.30f * a * (1.0f - static_cast<float>(g - 1) / 6.0f)));
            }
        }
    }
    const std::string txt = driftBarEffectText(bar.shownTier, policeChasing);
    const Color txtCol = (bar.shownTier == DriftTier::None) ? Color{226, 232, 240, 255}
                       : tierCol[static_cast<int>(bar.shownTier) - 1];
    const Vector2 sz = MeasureTextEx(assets.uiFont(), txt.c_str(), 20, 1);
    const float tx = std::clamp(left + kDriftBarWidthPx * 0.5f - sz.x * 0.5f, 16.0f, std::max(16.0f, 1076.0f - sz.x));
    const float ty = top + kDriftBarHeightPx + 4.0f;
    DrawTextEx(assets.uiFont(), txt.c_str(), Vector2{tx + 2.0f, ty + 2.0f}, 20, 1, Fade(BLACK, 0.8f * a));
    DrawTextEx(assets.uiFont(), txt.c_str(), Vector2{tx, ty}, 20, 1, Fade(txtCol, a));
}

/// V2-7：教學第 1 步的中央橫條（1.1「按 [W] 加速」、1.2「按 [A] / [D] 換車道」）。
/// 全寬、y = 280、高 128、黑底 alpha 0.5，上緣一行金色小標，主文字字級 40、字距 1；鍵帽寬 46、高 44、3 px 邊框、圓角 9、字級 34，
/// 前後各留 6 px。W 鍵帽在玩家按住時亮綠，A、D 鍵帽在 1.2 期間「按過」就一直亮綠；達標後（Ok、Out 階段）主文字轉綠。
/// 不透明度、階段與判定都來自 sim 的 TutorialBand，這裡只負責畫。
void drawTutorialBand(gta::assets::AssetManager& assets, const gta::sim::TutorialState& tut, bool wDown, float viewportW) {
    using namespace gta::sim;
    const TutorialBand& b = tut.band;
    const float a = tutorialBandAlpha(b);
    if (a <= 0.0f) return;

    constexpr float kBandY = 280.0f, kBandH = 128.0f, kSize = 40.0f;
    constexpr float kCapW = kSize * 1.15f, kCapH = kSize * 1.10f, kCapMargin = 6.0f;
    const Font& font = assets.uiFont();
    const Color green{74, 222, 128, 255};

    DrawRectangleRec(Rectangle{0.0f, kBandY, viewportW, kBandH}, Fade(BLACK, 0.5f * a));
    const char* label = (b.line == BandLine::Speed) ? "教學 1.1 / 4" : "教學 1.2 / 4";
    const Vector2 lsz = MeasureTextEx(font, label, 20, 1);
    DrawTextEx(font, label, Vector2{(viewportW - lsz.x) * 0.5f, kBandY + 12.0f}, 20, 1, Fade(GOLD, a));

    struct Seg { std::string text; char cap = 0; bool lit = false; };
    std::vector<Seg> segs;
    if (b.line == BandLine::Speed) {
        segs = {Seg{"按", 0, false}, Seg{"", 'W', wDown}, Seg{"加速", 0, false}};
    } else {
        segs = {Seg{"按", 0, false}, Seg{"", 'A', tut.steeredLeft}, Seg{"/", 0, false}, Seg{"", 'D', tut.steeredRight}, Seg{"換車道", 0, false}};
    }

    float total = 0.0f;
    for (const auto& s : segs) {
        total += (s.cap != 0) ? (kCapW + 2.0f * kCapMargin) : MeasureTextEx(font, s.text.c_str(), kSize, 1).x;
    }
    const bool reached = (b.phase == BandPhase::Ok || b.phase == BandPhase::Out);
    const Color mainCol = reached ? green : WHITE;
    const float textTop = kBandY + 62.4f;   // 小標區 36 + 其餘空間的垂直置中
    float x = (viewportW - total) * 0.5f;
    for (const auto& s : segs) {
        if (s.cap == 0) {
            DrawTextEx(font, s.text.c_str(), Vector2{x, textTop}, kSize, 1, Fade(mainCol, a));
            x += MeasureTextEx(font, s.text.c_str(), kSize, 1).x;
            continue;
        }
        const Rectangle r{x + kCapMargin, textTop + (kSize - kCapH) * 0.5f, kCapW, kCapH};
        const Color borderCol = s.lit ? green : Color{255, 255, 255, 217};
        if (s.lit) DrawRectangleRounded(r, 0.41f, 8, Fade(green, a));
        DrawRectangleRoundedLinesEx(Rectangle{r.x + 3.0f, r.y + 3.0f, r.width - 6.0f, r.height - 6.0f}, 0.316f, 8, 3.0f, Fade(borderCol, a));
        const char letter[2] = {s.cap, 0};
        const Vector2 csz = MeasureTextEx(font, letter, kSize * 0.85f, 1);
        DrawTextEx(font, letter, Vector2{r.x + (r.width - csz.x) * 0.5f, r.y + (r.height - csz.y) * 0.5f}, kSize * 0.85f, 1,
                   Fade(s.lit ? Color{5, 46, 22, 255} : WHITE, a));
        x += kCapW + 2.0f * kCapMargin;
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
    bool& outRestart, // 只有 isInGamePause 時才可能為 true
    const char* sessionLine = nullptr // 暫停選單才傳：模式、ID、音效狀態（原本在遊玩畫面左上面板，V2-2 搬到這裡）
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
    if (isInGamePause && sessionLine != nullptr) {
        DrawTextEx(assets.uiFont(), sessionLine, Vector2{panel.x + 32, panel.y + 480}, 18, 1, Color{148, 163, 184, 255});
    }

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
    gta::sim::EventLog eventLog;                      // V2-3：事件 log，取代 toast
    std::vector<gta::render::ScorePopup> scorePopups; // B1：加扣分浮動跳字
    float scoreBounceSec   = 0.0f;                    // B1：分數面板彈跳剩餘秒數
    bool scoreBounceNegative = false;                 // 最近一次是扣分（彈跳時閃紅而不是閃白）
    gta::sim::HpBarAnim hpAnim;                       // V2-2：血條動態（被扣的格閃白、面板抖動、邊緣紅暈、護盾金框）
    gta::sim::DriftBarAnim driftBarAnim;              // V2-4：車下飄移集氣條的顯示狀態
    float ringAngleDeg     = 180.0f;                  // V2-6：追捕圓圈三角形目前的角度（朝目標平滑轉動）
    bool  ringPrimed       = false;                   // 追捕開始的第一幀直接對準目標，不從舊角度轉過去
    gta::sim::RoadCurveLUT frameCurveLUT{};

    using gta::sim::LogKind;
    using gta::sim::LogTag;
    using gta::sim::LogTagTone;
    auto logEvent = [&](LogKind kind, std::string text, std::vector<LogTag> tags = {}) {
        gta::sim::logPush(eventLog, kind, std::move(text), std::move(tags));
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
        car.speedKmh = gta::sim::kPlayerStartSpeedKmh;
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
        gta::sim::hpBarReset(hpAnim);   // 下一次觀察只記起點，不會因為上一局的格數誤閃
        gta::sim::logClear(eventLog);
        gta::sim::driftBarReset(driftBarAnim);
        ringPrimed = false;

        seedProps(st);
        frameCurveLUT = roadGeo.buildCurveLUT(track, car.distanceM, debugUi.manualCurveBias);
        scene = AppScene::Playing;
        // 教學的歡迎訊息刪掉（教學橫條會說明）；正式關卡保留一行出發訊息
        if (!asTutorial) logEvent(LogKind::Info, TextFormat("出發 Stage %d：%s", st.order, st.name.c_str()));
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
            logEvent(LogKind::Info, "大聲公發動", {{"校警退 20 m", LogTagTone::Grey}});
            if (gta::sim::notifyTutorialMegaphoneHitPolice(tutorial)) {
                pursuit.active = false;
                pursuit.phase  = gta::sim::PursuitPhase::Inactive;
                audio.playPowerup(); // 完成改由教學橫幅顯示，不再用 toast 預告
            }
        } else {
            logEvent(LogKind::Info, "大聲公發動", {{blasted.empty() ? "清空彈幕" : "震飛違停", LogTagTone::Grey}});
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
            cfg.background.enableMenuImage   && debugUi.useMenuImage,
            cfg.background.enableSkyline     && debugUi.useSkyline};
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
                        // 第 1 步由橫條階段單一驅動：先推進橫條，再通知車速與轉向（順序見 tickTutorial 的說明）
                        if (gta::sim::tickTutorial(tutorial, fdt)) {
                            audio.playPowerup();   // 1.2 空檔結束、進入第 2 步
                        }
                        gta::sim::notifyTutorialSpeed(tutorial, car.speedKmh);
                        gta::sim::notifyTutorialSteer(tutorial, input.steer);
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
                        const float pushM = gta::sim::driftReleasePushBackM(stepRes.releasedBoost);
                        const bool policeWasChasing = pursuit.active;
                        gta::sim::pushBackPolice(pursuit, pushM);
                        {
                            // 加速量與退距取自 sim 的函式；沒有校警追捕時不顯示「校警退」（pushBackPolice 沒有作用）
                            std::vector<LogTag> tags;
                            tags.push_back({TextFormat("+%.0f km/h", gta::sim::driftReleaseSpeedBonusKmh(stepRes.releasedBoost)), LogTagTone::Gold});
                            if (policeWasChasing) {
                                tags.push_back({(pushM == std::floor(pushM)) ? TextFormat("校警退 %.0f m", pushM)
                                                                              : TextFormat("校警退 %.1f m", pushM), LogTagTone::Grey});
                            }
                            logEvent(tier == 3 ? LogKind::DriftPink : (tier == 2 ? LogKind::DriftOrange : LogKind::DriftBlue),
                                     tier == 3 ? "飄移加速（粉）" : (tier == 2 ? "飄移加速（橘）" : "飄移加速（藍）"), std::move(tags));
                        }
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
                        logEvent(LogKind::Loss, "超速測速照相", {{"罰單 +1", LogTagTone::Red}, {TextFormat("-$%d", fine), LogTagTone::Orange}});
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
                            logEvent(LogKind::Info, "前方斑馬線紅燈：減速停讓");
                        }
                    }
                    if (isRedLight) {
                        redLightTimer -= fdt;
                        if (redLightTimer <= 0.0f) {
                            isRedLight = false;   // 「綠燈通行！」不是事件，不再出訊息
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
                        logEvent(LogKind::Gain, "成功甩開追捕校警", {{"+800", LogTagTone::Gold}});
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
                                    // 擦彈同時有浮動跳字（含連擊數）與 log 一行
                                    onScoreEvent(pts, runStats.combo);
                                    logEvent(LogKind::Gain, TextFormat("擦彈 x%d", runStats.combo), {{TextFormat("+%d", pts), LogTagTone::Gold}});
                                } else if (outcome == gta::sim::ContactOutcome::Hit) {
                                    ob->hit = true;
                                    if (runStats.invincibleTimer > 0.0f || tutorial.active) {
                                        audio.playPowerup();
                                        logEvent(LogKind::Info, tutorial.active ? "練習模式：無傷" : "無敵撞飛障礙"); // 原 toast 寫「+400」但程式沒有加分；計分規則留待 Stage 2
                                        toDestroy.push_back(e);
                                    } else if (ob->isHard) {
                                        audio.playCrash();
                                        car.hitstopTimer = 0.075f;
                                        car.shakeTimer   = 0.25f;
                                        car.speedKmh     = std::max(18.0f, car.speedKmh * 0.45f);
                                        const auto imp = gta::sim::resolveHardImpact(runStats);
                                        {
                                            const std::string obName = def ? def->name : std::string("障礙");
                                            // 主文字不加「護盾抵擋」：「併排違停貨車（突開車門）」等長名稱加上去會和右側小標重疊（一行只有約 416 px），
                                            // 改由綠色小標「護盾 -1」與紅色小標「耐久 -1」區分
                                            if (imp.shieldAbsorbed) logEvent(LogKind::Loss, "撞上" + obName, {{"護盾 -1", LogTagTone::Green}});
                                            else                    logEvent(LogKind::Loss, "撞上" + obName, {{"耐久 -1", LogTagTone::Red}});
                                        }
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
                                        // 小標的分數取「前後分數差」，不取公式值（resolveSoftImpact 會把分數夾在 0 以上）
                                        const int softScoreDelta = runStats.score - scoreBeforeImpact;
                                        if (runStats.mode == gta::sim::GameMode::Villain) {
                                            logEvent(LogKind::Gain, TextFormat("惡棍連擊 x%d", runStats.combo), {{TextFormat("+%d", softScoreDelta), LogTagTone::Gold}});
                                        } else {
                                            std::vector<LogTag> tags;
                                            if (softScoreDelta < 0) tags.push_back({TextFormat("%d 分", softScoreDelta), LogTagTone::Red});
                                            tags.push_back({TextFormat("-$%d", imp.fineDelta), LogTagTone::Orange});
                                            logEvent(LogKind::Loss, std::string("撞到") + (def ? def->name : std::string("障礙")), std::move(tags));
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
                                        const int shieldBefore = runStats.shield;
                                        runStats.shield = std::min(3, runStats.shield + 1);
                                        logEvent(LogKind::Shield, "獲得綠色乖乖", {{runStats.shield > shieldBefore ? "護盾 +1" : "護盾已滿", LogTagTone::Green}});
                                    } else if (pw->type == "megaphone") {
                                        runStats.megaphoneCount = std::min(3, runStats.megaphoneCount + 1);
                                        logEvent(LogKind::Info, "獲得大聲公", {{TextFormat("x%d", runStats.megaphoneCount), LogTagTone::Grey}});
                                    } else {
                                        runStats.invincibleTimer = 7.0f;
                                        logEvent(LogKind::Info, "無敵鳴笛啟動", {{"7 秒", LogTagTone::Grey}});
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
                                            const int shieldBeforeYield = runStats.shield;
                                            runStats.shield = std::min(3, runStats.shield + 1);
                                            logEvent(LogKind::Gain, "完美紅燈停讓行人",
                                                     {{"+1000", LogTagTone::Gold},
                                                      {runStats.shield > shieldBeforeYield ? "護盾 +1" : "護盾已滿", LogTagTone::Green}});
                                        }
                                    } else if (!tutorial.active && isRedLight && car.speedKmh > 32.0f && tr.zRel < 2.2f) {
                                        cw->resolved = true;
                                        audio.playCamera();
                                        runStats.tickets++;
                                        runStats.finesNtd += 3600;
                                        gta::sim::addWantedHeat(pursuit, 35.0f);
                                        logEvent(LogKind::Loss, "闖紅燈未禮讓行人", {{"罰單 -$3600", LogTagTone::Orange}});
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
                            const float speedBeforeBullet = car.speedKmh;
                            car.speedKmh   = std::max(14.0f, car.speedKmh - 12.0f);
                            car.shakeTimer = 0.12f;
                            {
                                std::vector<LogTag> tags;
                                if (speedBeforeBullet - car.speedKmh >= 0.5f) {
                                    tags.push_back({TextFormat("車速 -%.0f km/h", speedBeforeBullet - car.speedKmh), LogTagTone::Red});
                                }
                                logEvent(LogKind::Loss, "被校警彈幕擊中", std::move(tags));
                            }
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
                    gta::sim::logTick(eventLog, fdt);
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
                // 優先級與遊戲中天空一致：色帶（受 sky 開關控制）> thumb 圖檔 > 兩色漸層。
                // 舊版先看 PNG，導致卡片顯示舊圖、進關卻是新色帶天空（兩者不同色）。
                const bool thumbFromBands = bgParams.sky && !st.skyBands.empty();
                const Texture2D* thumbTex = (!thumbFromBands && bgParams.sky && !st.cardThumbImage.empty())
                    ? assets.getTexture(st.cardThumbImage, false) : nullptr;
                if (thumbFromBands) {
                    drawStageThumbScene(st, thumb, unlocked,
                                        bgParams.skyline ? cfg.findSkyline(st.sideTheme) : nullptr);
                } else if (thumbTex) {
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
            drawOutRunRoadLUT(assets, bgLayout, bgParams, roadGeo, stage, car.distanceM, frameCurveLUT,
                              !tutorial.active, finishZRel, cfg.findSkyline(stage.sideTheme));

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
                DrawRectangle(0, 0, cfg.viewport.width, cfg.viewport.height, stageFogColor(stage));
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

            // V2-2：血條動態每一幀依 hp / shield 的變化推進（暫停時不動）
            if (!isPausedHelp) {
                gta::sim::hpBarObserve(hpAnim, gta::sim::hpSlots(runStats));
                gta::sim::hpBarTick(hpAnim, GetFrameTime());
                // 是否正在集氣直接看 car.driftTimer > 0（stepCarPhysics 不集氣時會歸零），不在這裡重複條件
                gta::sim::driftBarTick(driftBarAnim, car.driftTimer, car.driftTier, GetFrameTime());
                if (!pursuit.active) {
                    ringPrimed = false;
                } else {
                    const float ringTarget = gta::sim::pursuitBearingDeg(pursuit, car.laneX);
                    ringAngleDeg = ringPrimed ? gta::sim::easeBearingDeg(ringAngleDeg, ringTarget, GetFrameTime()) : ringTarget;
                    ringPrimed   = true;
                }
            }
            // 教學第 1 步畫面上只有中央橫條與 [Esc] 標籤：飄移條與事件 log 在這一步也不畫（1.1 期間按 Shift 飄移也不會冒出來）
            const bool tutorialStep1 = tutorial.active && tutorial.step == gta::sim::TutorialStep::LaneSwitch;
            if (scene == AppScene::Playing && !tutorialStep1) {
                const auto barAnchor = roadGeo.projectWithLUT(car.laneX, 1.15f, frameCurveLUT);
                drawDriftBar(assets, driftBarAnim, cfg.physics.drift.tier1BlueSec, cfg.physics.drift.tier2OrangeSec,
                             cfg.physics.drift.tier3PinkSec, barAnchor.screenX, barAnchor.screenY, pursuit.active);
            }
            // 硬撞時全畫面邊緣紅暈（0.26 秒），畫在所有 HUD 面板底下
            if (const float edgeA = gta::sim::hpEdgeFlashAlpha(hpAnim); edgeA > 0.0f) {
                const Color c0 = Fade(Color{220, 38, 38, 255}, 0.65f * edgeA);
                const Color c1 = Fade(Color{220, 38, 38, 255}, 0.0f);
                const int   iw = static_cast<int>(W), ih = static_cast<int>(H);
                DrawRectangleGradientV(0, 0, iw, 120, c0, c1);
                DrawRectangleGradientV(0, ih - 120, iw, 120, c1, c0);
                DrawRectangleGradientH(0, 0, 120, ih, c0, c1);
                DrawRectangleGradientH(iw - 120, 0, 120, ih, c1, c0);
            }

            // HUD Top-Left：狀態面板 270×94（V2-2）。[H] 說明、[M] 音、模式與 ID 不再畫在遊玩畫面，
            // 搬到暫停選單與結算畫面（drawHelpOverlay、ResultReport）。
            if (hud.statusPanel) {
                const Font& uiFont  = assets.uiFont();
                const float px      = 16.0f + gta::sim::hpPanelShakeOffsetPx(hpAnim);
                const float py      = 14.0f;
                const Color kGreen{74, 222, 128, 255};
                const Color kRed{239, 68, 68, 255};
                DrawRectangle(static_cast<int>(px), static_cast<int>(py), 270, 94, Color{15, 23, 42, 225});
                DrawRectangleLines(static_cast<int>(px), static_cast<int>(py), 270, 94, kGreen);
                if (tutorial.active) {
                    // 教學不扣血（main.cpp 撞擊處），畫血條會誤導：只留標題與大聲公
                    DrawTextEx(uiFont, "教學練習（不扣血）", Vector2{px + 12, py + 8}, 18, 1, WHITE);
                } else {
                    const auto slots = gta::sim::hpSlots(runStats);
                    DrawTextEx(uiFont, "耐久度", Vector2{px + 12, py + 8}, 18, 1, WHITE);
                    const int needLv = gta::sim::hpNeedLevel(slots);
                    const char* needTxt = (needLv == 2) ? "失敗"
                                        : (needLv == 1) ? "最後一次"
                                                        : TextFormat("可撞 %d 次", slots.remainingHits);
                    const Vector2 needSz = MeasureTextEx(uiFont, needTxt, 18, 1);
                    DrawTextEx(uiFont, needTxt, Vector2{px + 270 - 12 - needSz.x, py + 8}, 18, 1,
                               needLv > 0 ? Color{248, 113, 113, 255} : GOLD);

                    const float gainP = gta::sim::hpGainPulseProgress(hpAnim);
                    for (int i = 0; i < gta::sim::kHpBarSlotCount; ++i) {
                        const Rectangle r{px + 12.0f + 42.0f * static_cast<float>(i), py + 34.0f, 36.0f, 18.0f};
                        const Rectangle inner{r.x + 2, r.y + 2, r.width - 4, r.height - 4};
                        const bool isShield = (i < gta::sim::kShieldSlotCount);
                        const bool lit      = gta::sim::hpBarSlotLit(slots, i);
                        const Color litCol  = isShield ? kGreen : kRed;
                        if (hpAnim.flashSlot == i) {
                            // 剛被扣掉的格：熄滅前先閃白 0.17 秒
                            DrawRectangleRounded(r, 0.333f, 6, WHITE);
                        } else if (lit) {
                            DrawRectangleRounded(r, 0.333f, 6, litCol);
                        } else if (isShield) {
                            // 護盾空格：淡綠虛線框（綠、alpha 0.28）
                            const Color dash = Fade(kGreen, 0.28f);
                            const float len = 5.0f, gap = 3.0f;
                            for (float x = r.x; x < r.x + r.width; x += len + gap) {
                                const float w = std::min(len, r.x + r.width - x);
                                DrawRectangleRec(Rectangle{x, r.y, w, 2}, dash);
                                DrawRectangleRec(Rectangle{x, r.y + r.height - 2, w, 2}, dash);
                            }
                            for (float y = r.y; y < r.y + r.height; y += len + gap) {
                                const float h = std::min(len, r.y + r.height - y);
                                DrawRectangleRec(Rectangle{r.x, y, 2, h}, dash);
                                DrawRectangleRec(Rectangle{r.x + r.width - 2, y, 2, h}, dash);
                            }
                        } else {
                            // 耐久空格：深紅底與邊框
                            DrawRectangleRounded(r, 0.333f, 6, Color{127, 29, 29, 56});
                            DrawRectangleRoundedLinesEx(inner, 0.143f, 6, 2.0f, Color{127, 29, 29, 255});
                        }
                        // 撿到護盾：新亮起的那格做金色擴散外框（0.75 秒一輪、兩輪）
                        if (gainP >= 0.0f && hpAnim.gainSlot == i) {
                            const float spread = 14.0f * gainP;
                            if (spread >= 1.0f) {
                                DrawRectangleRoundedLinesEx(
                                    Rectangle{r.x - spread, r.y - spread, r.width + 2 * spread, r.height + 2 * spread},
                                    0.3f, 6, spread, Fade(Color{255, 203, 0, 255}, 0.9f * (1.0f - gainP)));
                            }
                        }
                    }
                }
                DrawTextEx(uiFont, TextFormat("大聲公 [Space] x%d", runStats.megaphoneCount), Vector2{px + 12, py + 64}, 19, 1, GOLD);
                unlockGlow(hudNew.statusPanel, Rectangle{16, 14, 270, 94});
            }

            if (hud.gps) {
                // 教學沒有終點距離，只畫雷達；提示外框只框雷達（進度條不做提示）
                if (!tutorial.active) drawGpsProgressBar(assets, registry, car, pursuit, stage, W);
                drawGpsRadar(assets, registry, car, pursuit, W);
                unlockGlow(hudNew.gps, gpsRadarRect(W));
            }
            if (hud.pursuitRadar) drawPursuitRingAndMirror(assets, pursuit, ringAngleDeg, W, H);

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

            // Contextual Action Prompts：V2-6 之後追捕圓圈的距離字會落在畫面中央偏下（y 約 425 到 475），舊位置 y=425 會壓住它，
            // 所以追捕提示與熄火警告改放在圓圈上方、後視鏡下方（y=178）
            // 教學模式由教學橫幅負責說明，這裡不再重複同一句提示
            if (scene == AppScene::Playing && !isPausedHelp && !tutorial.active) {
                if (pursuit.active && pursuit.distanceBehindM <= 12.0f) {
                    const bool flash = (static_cast<int>(GetTime() * 8.0) % 2 == 0);
                    const char* prompt = (runStats.megaphoneCount > 0)
                        ? "按 [Space 空白鍵] 發射大聲公擊退校警！"
                        : "按住 [Shift + A/D] 飄移集氣加速甩開校警！";
                    DrawRectangleRounded(Rectangle{W * 0.5f - 245, 178, 490, 44}, 0.2f, 6, flash ? Color{180, 83, 9, 240} : Color{15, 23, 42, 235});
                    DrawRectangleRoundedLinesEx(Rectangle{W * 0.5f - 245, 178, 490, 44}, 0.2f, 6, 2.5f, GOLD);
                    DrawTextEx(assets.uiFont(), prompt, Vector2{W * 0.5f - 216, 188}, 21, 1, WHITE);
                } else if (stallTimer > 0.15f) {
                    DrawRectangleRounded(Rectangle{W * 0.5f - 200, 178, 400, 44}, 0.2f, 6, Color{153, 27, 27, 240});
                    DrawTextEx(assets.uiFont(), TextFormat("即將熄火！快按 [W] 加速 (%.1f s)", std::max(0.0f, 2.5f - stallTimer)),
                               Vector2{W * 0.5f - 172, 188}, 21, 1, YELLOW);
                } else if (isRedLight) {
                    DrawRectangle(static_cast<int>(W * 0.5f - 155), 234, 310, 36, Color{153, 27, 27, 230});
                    DrawTextEx(assets.uiFont(), "前方紅燈！按 [S] 減速禮讓行人", Vector2{W * 0.5f - 135, 241}, 20, 1, YELLOW);
                }
            }

            // V2-7：第 1 步改由中央橫條說明與判定（1.1 加速、1.2 換道），這一步不畫左側舊橫幅
            if (tutorial.active && scene == AppScene::Playing && tutorial.step == gta::sim::TutorialStep::LaneSwitch) {
                drawTutorialBand(assets, tutorial, IsKeyDown(KEY_W) || IsKeyDown(KEY_UP), W);
            }

            // Tutorial Mission Banner（第 2 到 4 步與自由練習，維持左側橫幅）
            if (tutorial.active && scene == AppScene::Playing && tutorial.step != gta::sim::TutorialStep::LaneSwitch) {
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
            // 教學跑在關卡一（速限 30），但起步車速 42 就已超過；教學不開測速照相，所以車速表在教學中不變紅、也不顯示速限
            const bool overspeed = !tutorial.active && (car.speedKmh > stage.speedLimitKmh);
            if (hud.speedometer) {
                DrawRectangle(static_cast<int>(spX), static_cast<int>(spY), 180, 132, Color{15, 23, 42, 228});
                DrawRectangleLinesEx(Rectangle{spX, spY, 180, 132}, 3.0f, overspeed ? RED : SKYBLUE);
                DrawTextEx(assets.uiFont(), TextFormat("%.0f km/h", car.speedKmh),
                           Vector2{spX + 24.0f, spY + 26.0f}, 34, 1, overspeed ? Color{248, 113, 113, 255} : Color{74, 222, 128, 255});
                if (!tutorial.active) {
                    DrawTextEx(assets.uiFont(),
                               stage.speedLimitKmh >= 900.0f ? "速限：無限制" : TextFormat("速限：%.0f km/h", stage.speedLimitKmh),
                               Vector2{spX + 22.0f, spY + 88.0f}, 19, 1, GOLD);
                }
                unlockGlow(hudNew.speedometer, Rectangle{spX, spY, 180, 132});
            }

            // V2-3：事件 log（左下，底緣在 [Esc] 標籤上方），取代原本的 toast
            if (scene == AppScene::Playing && !tutorialStep1) drawEventLog(assets, eventLog);

            // 常駐的暫停提示：不屬於任何會被教學隱藏的 HUD 群組（C5），新手一開始就看得到怎麼暫停離開
            if (scene == AppScene::Playing && !isPausedHelp) {
                // 做成有底色與外框的小標籤，不再是一行灰色小字；每局前 6 秒外框會脈動吸引注意
                const Rectangle escTag{16, H - 42.0f, 132, 32};
                // 正式關卡每局前 6 秒脈動；教學則是整個第 1 步脈動、第 2 步起停止（新手一進來就看得到怎麼暫停離開）
                const bool attract = tutorial.active ? (tutorial.step == gta::sim::TutorialStep::LaneSwitch)
                                                     : (runStats.elapsedSec < 6.0f);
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
                drawHelpOverlay(assets, W, H, true, closeHelp, retMenu, restartRun,
                                TextFormat("模式：%s ｜ ID：%s ｜ 音效：%s (按 M)",
                                           runStats.mode == gta::sim::GameMode::Villain ? "惡棍三寶" : "正常防禦",
                                           playerIdBuf, audio.isMuted() ? "靜音" : "開啟"));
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
            DrawTextEx(assets.uiFont(),
                       TextFormat("模式：%s ｜ ID：%s", runStats.mode == gta::sim::GameMode::Villain ? "惡棍三寶" : "正常防禦", playerIdBuf),
                       Vector2{196, 508}, 18, 1, Color{148, 163, 184, 255});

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
