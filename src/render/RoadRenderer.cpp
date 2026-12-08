#include "render/RoadRenderer.hpp"
#include <algorithm>
#include <cmath>

namespace gta::render {

Color stageGroundColor(const config::StageDef& stage) {
    return (stage.sideTheme == "desert_storm") ? Color{92, 64, 40, 255}
                                               : Color{28, 38, 46, 255};
}

Color stageFogColor(const config::StageDef& stage) {
    return (stage.sideTheme == "desert_storm")
        ? Color{180, 110, 45, static_cast<unsigned char>(stage.visibilityFog * 255)}
        : Color{200, 220, 235, static_cast<unsigned char>(stage.visibilityFog * 180)};
}

void drawMenuParallaxBg(
    assets::AssetManager& assets,
    const config::BackgroundConfig& bgCfg,
    bool useMenuImage,
    float W,
    float H,
    float timeSec,
    Vector2 mousePos
) {
    const Texture2D* bgTex = (useMenuImage && !bgCfg.menuImage.empty())
        ? assets.getTexture(bgCfg.menuImage, false) : nullptr;
    Color gridCol{56, 189, 248, 48};
    if (bgTex) {
        DrawTexturePro(*bgTex, Rectangle{0, 0, static_cast<float>(bgTex->width), static_cast<float>(bgTex->height)},
                       Rectangle{0, 0, W, H}, Vector2{0, 0}, 0.0f, WHITE);
        gridCol.a = 28;
    } else {
        DrawRectangleGradientV(0, 0, static_cast<int>(W), static_cast<int>(H), Color{9, 13, 22, 255}, Color{30, 41, 59, 255});
    }
    const Vector2 m = mousePos;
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

bool drawSkyBands(const std::vector<config::SkyBand>& bands, float x, float y, float w, float h) {
    if (bands.empty() || w <= 0.0f || h <= 0.0f) return false;
    std::vector<float> tops;
    tops.reserve(bands.size());
    for (const auto& b : bands) tops.push_back(b.y);
    const auto rects = skyBandRects(tops, h);
    const int x0    = static_cast<int>(std::floor(x));
    const int wInt  = static_cast<int>(std::ceil(w));
    const int limit = static_cast<int>(std::ceil(y + h));
    for (size_t i = 0; i < rects.size(); ++i) {
        const int y0 = static_cast<int>(std::floor(y + rects[i].y0));
        int yBot = static_cast<int>(std::ceil(y + rects[i].y1)) + 1;
        if (yBot > limit) yBot = limit;
        const int hh = yBot - y0;
        if (hh <= 0) continue;
        DrawRectangle(x0, y0, wInt, hh, assets::parseHexColor(bands[i].hex));
    }
    return true;
}

bool drawSkyline(
    const std::vector<config::SkylineLayer>& layers,
    float x, float y, float w, float skyH,
    float distanceM, float curveOffset
) {
    if (layers.empty() || w <= 0.0f || skyH <= 0.0f) return false;
    const float horizonY = y + skyH;
    bool drew = false;
    for (const auto& L : layers) {
        std::vector<float> xs, hs;
        xs.reserve(L.points.size());
        hs.reserve(L.points.size());
        for (const auto& p : L.points) { xs.push_back(p.x); hs.push_back(p.h); }

        const float scroll = distanceM * L.scrollPxPerM + curveOffset * L.curveGain;
        const Color col    = assets::parseHexColor(L.hex);
        for (float xOff : skylineTileOffsets(scroll, w, w)) {
            const auto top = skylineTopEdge(xs, hs, w, horizonY, L.height * skyH, x + xOff);
            for (const auto& t : skylineFillTriangles(top, horizonY, x, x + w)) {
                DrawTriangle(Vector2{t.a.x, t.a.y}, Vector2{t.b.x, t.b.y}, Vector2{t.c.x, t.c.y}, col);
                drew = true;
            }
        }
    }
    return drew;
}

void drawStageThumbScene(
    const config::StageDef& st,
    const RectF& t,
    bool unlocked,
    const std::vector<config::SkylineLayer>* skyline
) {
    const float x = std::floor(t.x), y = std::floor(t.y), w = std::floor(t.w), h = t.h;
    const float skyH = std::floor(h * kCardThumbHorizon);
    drawSkyBands(st.skyBands, x, y, w, skyH);
    if (skyline) drawSkyline(*skyline, x, y, w, skyH, 0.0f, 0.0f);
    DrawRectangle(static_cast<int>(x), static_cast<int>(y + skyH), static_cast<int>(w),
                  static_cast<int>(h - skyH), stageGroundColor(st));
    const Vector2 apex{x + w * 0.5f, y + skyH};
    const float halfBase = w * kCardThumbRoadHalfBase;
    DrawTriangle(apex, Vector2{apex.x - halfBase, y + h}, Vector2{apex.x + halfBase, y + h},
                 assets::parseHexColor(st.roadHex));
    if (st.visibilityFog > 0.01f) {
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), stageFogColor(st));
    }
    if (!unlocked) {
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), Color{15, 23, 42, 140});
    }
}

void drawOutRunRoadLUT(
    assets::AssetManager& assets,
    const BackgroundLayout& layout,
    const BackgroundParams& bg,
    const sim::RoadGeometry& geo,
    const config::StageDef& stage,
    float distanceM,
    const sim::RoadCurveLUT& lut,
    bool showFinishLine,
    float finishZRel,
    const std::vector<config::SkylineLayer>* skyline
) {
    const int W = static_cast<int>(geo.viewportW);
    const int H = static_cast<int>(geo.viewportH);
    const int horizonY = static_cast<int>(geo.horizonY);

    const bool hasBands = bg.sky && !stage.skyBands.empty();
    const Texture2D* sky = (!hasBands && bg.sky && !stage.skyImage.empty())
        ? assets.getTexture(stage.skyImage, false, assets::TexFilter::Bilinear, assets::TexWrap::Repeat)
        : nullptr;
    if (hasBands) {
        drawSkyBands(stage.skyBands, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(horizonY));
    } else if (sky) {
        const auto win = layout.skyWindow(static_cast<float>(sky->width), static_cast<float>(sky->height),
                                          distanceM, lut.offsetAtP(0.0f),
                                          stage.skyScrollRate, stage.skyParallaxFactor);
        DrawTexturePro(*sky,
                       Rectangle{win.src.x, win.src.y, win.src.w, win.src.h},
                       Rectangle{win.dst.x, win.dst.y, win.dst.w, win.dst.h},
                       Vector2{0, 0}, 0.0f, WHITE);
    } else {
        DrawRectangleGradientV(0, 0, W, horizonY,
                               assets::parseHexColor(stage.skyTopHex),
                               assets::parseHexColor(stage.skyBotHex));
    }

    if (bg.skyline && skyline) {
        drawSkyline(*skyline, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(horizonY),
                    distanceM, lut.offsetAtP(0.0f));
    }

    DrawRectangle(0, horizonY, W, H - horizonY, stageGroundColor(stage));

    const Color roadColA = assets::parseHexColor(stage.roadHex);
    const Color roadColB = Color{38, 43, 52, 255};
    constexpr int kStrips = 56;

    for (int i = 0; i < kStrips; ++i) {
        const float p0 = static_cast<float>(i) / static_cast<float>(kStrips);
        const auto strip = roadStrip(geo, lut, i, kStrips);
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

} // namespace gta::render
