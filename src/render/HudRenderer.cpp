#include "render/HudRenderer.hpp"
#include "core/Easing.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace gta::render {

namespace {

void drawGpsFrame(const Rectangle& r, bool pursuitActive) {
    DrawRectangleRec(r, Color{15, 23, 42, 228});
    DrawRectangleLinesEx(r, 1.0f, pursuitActive ? Color{239, 68, 68, 255} : Color{236, 72, 153, 255});
}

Color logKindColor(sim::LogKind k) {
    switch (k) {
        case sim::LogKind::Gain:        return Color{250, 204, 21, 255};
        case sim::LogKind::Loss:        return Color{248, 113, 113, 255};
        case sim::LogKind::Shield:      return Color{74, 222, 128, 255};
        case sim::LogKind::Info:        return Color{203, 213, 225, 255};
        case sim::LogKind::DriftBlue:   return Color{102, 191, 255, 255};
        case sim::LogKind::DriftOrange: return Color{255, 161, 0, 255};
        case sim::LogKind::DriftPink:   return Color{244, 114, 182, 255};
    }
    return WHITE;
}

Color logToneColor(sim::LogTagTone tone) {
    switch (tone) {
        case sim::LogTagTone::Gold:   return Color{250, 204, 21, 255};
        case sim::LogTagTone::Red:    return Color{248, 113, 113, 255};
        case sim::LogTagTone::Orange: return Color{251, 146, 60, 255};
        case sim::LogTagTone::Green:  return Color{74, 222, 128, 255};
        case sim::LogTagTone::Grey:   return Color{203, 213, 225, 255};
    }
    return WHITE;
}

} // namespace

bool uiButton(
    const Font& font,
    Vector2 mousePos,
    Rectangle rect,
    const char* label,
    Color bg,
    Color border,
    Color textCol,
    float fontSize
) {
    const Vector2 mouse = mousePos;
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

Rectangle gpsProgressRect(float viewportW) {
    return Rectangle{viewportW * 0.5f - sim::kGpsBarW * 0.5f, 14.0f, sim::kGpsBarW, sim::kGpsBarH};
}

Rectangle gpsRadarRect(float viewportW) {
    return Rectangle{viewportW - 196.0f, 118.0f, sim::kGpsRadarW, sim::kGpsRadarH};
}

void drawGpsProgressBar(
    const assets::AssetManager& assets,
    const std::vector<GpsMarker>& markers,
    const sim::CarState& car,
    const sim::PursuitState& pursuit,
    const config::StageDef& stage,
    float viewportW
) {
    using namespace sim;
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

    for (const auto& m : markers) {
        if (m.zRel <= 0.0f || m.zRel >= kGpsLookAheadM) continue;
        const float x = r.x + gpsObstacleTickX(prog, m.zRel, stage.targetDistanceM);
        const Color c = (m.kind == 1) ? Color{239, 68, 68, 255}
                      : (m.kind == 2 ? Color{255, 203, 0, 255} : Color{255, 161, 0, 255});
        DrawRectangleRec(Rectangle{x - 1.0f, ly + 6.0f, 3.0f, 7.0f}, c);
    }

    DrawCircleV(Vector2{xc, ly}, 6.0f, Color{102, 191, 255, 255});
    DrawRectangleRec(Rectangle{r.x + kGpsTrackX1 + 4.0f, ly - 7.0f, 8.0f, 14.0f}, Color{255, 203, 0, 255});
    DrawTextEx(font, "起", Vector2{r.x + 8.0f, r.y + 20.0f}, 14, 1, Color{226, 232, 240, 255});
    DrawTextEx(font, "終", Vector2{r.x + 382.0f, r.y + 20.0f}, 14, 1, Color{226, 232, 240, 255});
}

void drawGpsRadar(
    const assets::AssetManager& assets,
    const std::vector<GpsMarker>& markers,
    const sim::CarState& car,
    const sim::PursuitState& pursuit,
    float viewportW
) {
    using namespace sim;
    const Rectangle r = gpsRadarRect(viewportW);
    drawGpsFrame(r, pursuit.active);
    DrawTextEx(assets.uiFont(), "4 線道 GPS", Vector2{r.x + 10.0f, r.y + 6.0f}, 16, 1, Color{226, 232, 240, 255});

    for (int i = 1; i <= 3; ++i) {
        const float lx = r.x + kGpsRadarSX + static_cast<float>(i) * kGpsRadarSW / 4.0f;
        DrawRectangleRec(Rectangle{lx, r.y + kGpsRadarSY, 1.0f, kGpsRadarSH}, Color{148, 163, 184, 80});
    }
    for (const auto& m : markers) {
        if (m.zRel <= 0.0f || m.zRel >= kGpsLookAheadM) continue;
        const float radius = (m.kind == 1) ? 6.0f : (m.kind == 2 ? 5.5f : 4.5f);
        const Color c = (m.kind == 1) ? Color{239, 68, 68, 255}
                      : (m.kind == 2 ? Color{255, 203, 0, 255} : Color{255, 161, 0, 255});
        DrawCircleV(Vector2{r.x + gpsRadarX(m.laneX), r.y + gpsRadarY(m.zRel)}, radius, c);
    }
    DrawCircleV(Vector2{r.x + gpsRadarX(car.laneX), r.y + gpsRadarPlayerY()}, 7.0f, Color{102, 191, 255, 255});
}

void drawPursuitRingAndMirror(
    assets::AssetManager& assets,
    const sim::PursuitState& pursuit,
    float bearingDeg,
    float viewportW,
    float viewportH
) {
    using namespace sim;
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
    const Vector2 dir{std::sin(th), -std::cos(th)};
    const Vector2 perp{std::cos(th), std::sin(th)};
    auto triangle = [&](Vector2 off, Color col) {
        const Vector2 b{c.x + dir.x * (R + 3.0f) + off.x, c.y + dir.y * (R + 3.0f) + off.y};
        const Vector2 tip{c.x + dir.x * (R + 25.0f) + off.x, c.y + dir.y * (R + 25.0f) + off.y};
        const Vector2 p1{b.x + perp.x * 12.0f, b.y + perp.y * 12.0f};
        const Vector2 p2{b.x - perp.x * 12.0f, b.y - perp.y * 12.0f};
        DrawTriangle(tip, p1, p2, col);
        DrawTriangle(tip, p2, p1, col);
    };
    for (const Vector2 off : {Vector2{-1.5f, -1.5f}, Vector2{1.5f, -1.5f}, Vector2{-1.5f, 1.5f}, Vector2{1.5f, 1.5f}}) {
        triangle(off, Fade(BLACK, 0.22f * flash));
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

void drawEventLog(assets::AssetManager& assets, const sim::EventLog& log) {
    constexpr float kLeft = 16.0f, kBottom = 668.0f, kWidth = 440.0f, kRowH = 30.0f, kRowGap = 4.0f;
    constexpr float kSlideSec = 0.16f, kSlidePx = 26.0f;
    const int n = static_cast<int>(log.rows.size());
    for (int i = 0; i < n; ++i) {
        const auto& row = log.rows[static_cast<size_t>(i)];
        const int fromNewest = n - 1 - i;
        const float y     = kBottom - kRowH - static_cast<float>(fromNewest) * (kRowH + kRowGap);
        const float u     = std::clamp(row.ageSec / kSlideSec, 0.0f, 1.0f);
        const float slide = 1.0f - (1.0f - u) * (1.0f - u);
        const float a     = sim::logRowAlpha(row) * slide;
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

void drawDriftBar(
    assets::AssetManager& assets,
    const sim::DriftBarAnim& bar,
    float t1, float t2, float t3,
    float carScreenX, float carScreenY,
    bool policeChasing
) {
    using namespace sim;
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

void drawTutorialBand(assets::AssetManager& assets, const sim::TutorialState& tut, bool wDown, float viewportW) {
    using namespace sim;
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
    const float textTop = kBandY + 62.4f;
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

void drawScorePopups(assets::AssetManager& assets, const std::vector<ScorePopup>& popups) {
    for (const auto& p : popups) {
        const bool neg   = (p.delta < 0);
        const float a    = scorePopupAlpha(p);
        const float rise = scorePopupRise(p);
        const Color col  = neg ? Color{248, 113, 113, 255} : Color{250, 204, 21, 255};
        const char* txt  = neg ? TextFormat("%d", p.delta) : TextFormat("+%d", p.delta);
        const float size = 58.0f;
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

void drawHpStatusPanel(
    assets::AssetManager& assets,
    const sim::RunStats& runStats,
    const sim::HpBarAnim& hpAnim,
    bool isTutorial
) {
    const Font& uiFont = assets.uiFont();
    const float px     = 16.0f + sim::hpPanelShakeOffsetPx(hpAnim);
    const float py     = 14.0f;
    const Color kGreen{74, 222, 128, 255};
    const Color kRed{239, 68, 68, 255};
    DrawRectangle(static_cast<int>(px), static_cast<int>(py), 270, 94, Color{15, 23, 42, 225});
    DrawRectangleLines(static_cast<int>(px), static_cast<int>(py), 270, 94, kGreen);

    if (isTutorial) {
        DrawTextEx(uiFont, "教學練習（不扣血）", Vector2{px + 12, py + 8}, 18, 1, WHITE);
    } else {
        const auto slots = sim::hpSlots(runStats);
        DrawTextEx(uiFont, "耐久度", Vector2{px + 12, py + 8}, 18, 1, WHITE);
        const int needLv = sim::hpNeedLevel(slots);
        const char* needTxt = (needLv == 2) ? "失敗"
                            : (needLv == 1) ? "最後一次"
                                            : TextFormat("可撞 %d 次", slots.remainingHits);
        const Vector2 needSz = MeasureTextEx(uiFont, needTxt, 18, 1);
        DrawTextEx(uiFont, needTxt, Vector2{px + 270 - 12 - needSz.x, py + 8}, 18, 1,
                   needLv > 0 ? Color{248, 113, 113, 255} : GOLD);

        const float gainP = sim::hpGainPulseProgress(hpAnim);
        for (int i = 0; i < sim::kHpBarSlotCount; ++i) {
            const Rectangle r{px + 12.0f + 42.0f * static_cast<float>(i), py + 34.0f, 36.0f, 18.0f};
            const Rectangle inner{r.x + 2, r.y + 2, r.width - 4, r.height - 4};
            const bool isShield = (i < sim::kShieldSlotCount);
            const bool lit      = sim::hpBarSlotLit(slots, i);
            const Color litCol  = isShield ? kGreen : kRed;
            if (hpAnim.flashSlot == i) {
                DrawRectangleRounded(r, 0.333f, 6, WHITE);
            } else if (lit) {
                DrawRectangleRounded(r, 0.333f, 6, litCol);
            } else if (isShield) {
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
                DrawRectangleRounded(r, 0.333f, 6, Color{127, 29, 29, 56});
                DrawRectangleRoundedLinesEx(inner, 0.143f, 6, 2.0f, Color{127, 29, 29, 255});
            }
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
}

void drawHelpOverlay(
    assets::AssetManager& assets,
    float W,
    float H,
    Vector2 mousePos,
    bool isInGamePause,
    bool& outClose,
    bool& outReturnToMenu,
    bool& outRestart,
    const char* sessionLine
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

    if (uiButton(assets.uiFont(), mousePos, Rectangle{panel.x + 32, panel.y + panel.height - 76, 260, 52},
                 isInGamePause ? "繼續遊戲 [H / Esc]" : "返回主選單 [Esc]", Color{2, 132, 199, 255}, SKYBLUE, WHITE, 21)) {
        outClose = true;
    }
    if (isInGamePause) {
        if (uiButton(assets.uiFont(), mousePos, Rectangle{panel.x + 314, panel.y + panel.height - 76, 220, 52},
                     "重新開始", Color{180, 83, 9, 245}, GOLD, WHITE, 21)) {
            outRestart = true;
        }
        if (uiButton(assets.uiFont(), mousePos, Rectangle{panel.x + 554, panel.y + panel.height - 76, 220, 52},
                     "放棄並回選關", Color{190, 18, 60, 240}, Color{251, 113, 133, 255}, WHITE, 20)) {
            outReturnToMenu = true;
        }
    }
}

void drawRaceCountdownOverlay(
    assets::AssetManager& assets,
    float viewportW,
    float viewportH,
    float raceCountdownSec,
    float goBannerSec) {
    if (raceCountdownSec <= 0.0f && goBannerSec <= 0.0f) return;

    if (raceCountdownSec > 0.0f) {
        DrawRectangle(0, 0, static_cast<int>(viewportW), static_cast<int>(viewportH), Fade(BLACK, 0.34f));
        const int digit = std::clamp(static_cast<int>(std::ceil(raceCountdownSec)), 1, 3);
        const float frac = raceCountdownSec - std::floor(raceCountdownSec); // 1 -> 0
        const float pop = 0.85f + 0.35f * core::easeOutBack(1.0f - frac);

        // Racing start light bar (3 red lights)
        const float barW = 240.0f, barH = 68.0f;
        const Rectangle lightBar{viewportW * 0.5f - barW * 0.5f, viewportH * 0.5f - 175.0f, barW, barH};
        DrawRectangleRounded(lightBar, 0.25f, 8, Color{15, 23, 42, 235});
        DrawRectangleRoundedLinesEx(lightBar, 0.25f, 8, 2.5f, Color{148, 163, 184, 220});
        const int litCount = 4 - digit; // 3 -> 1 light, 2 -> 2 lights, 1 -> 3 lights
        for (int l = 0; l < 3; ++l) {
            const Vector2 c{lightBar.x + 52.0f + l * 68.0f, lightBar.y + barH * 0.5f};
            const bool lit = (l < litCount);
            DrawCircleV(c, 19.0f, lit ? Color{239, 68, 68, 255} : Color{51, 65, 85, 255});
            if (lit) DrawCircleLines(static_cast<int>(c.x), static_cast<int>(c.y), 22.0f, Fade(RED, 0.55f));
        }

        const std::string numTxt = TextFormat("%d", digit);
        const float fontSize = 148.0f * pop;
        const Vector2 numSz = MeasureTextEx(assets.uiFont(), numTxt.c_str(), fontSize, 2.0f);
        DrawTextEx(assets.uiFont(), numTxt.c_str(),
                   Vector2{(viewportW - numSz.x) * 0.5f + 4.0f, (viewportH - numSz.y) * 0.5f - 12.0f + 4.0f},
                   fontSize, 2.0f, Fade(BLACK, 0.65f));
        DrawTextEx(assets.uiFont(), numTxt.c_str(),
                   Vector2{(viewportW - numSz.x) * 0.5f, (viewportH - numSz.y) * 0.5f - 12.0f},
                   fontSize, 2.0f, digit == 1 ? Color{251, 113, 133, 255} : GOLD);

        const char* subTxt = "準備起跑...";
        const Vector2 subSz = MeasureTextEx(assets.uiFont(), subTxt, 24, 1.0f);
        DrawTextEx(assets.uiFont(), subTxt, Vector2{(viewportW - subSz.x) * 0.5f, viewportH * 0.5f + 98.0f}, 24, 1.0f, WHITE);
    } else {
        const float t = 1.0f - std::clamp(goBannerSec / 0.65f, 0.0f, 1.0f);
        const float alpha = 1.0f - t;
        const float fontSize = 132.0f * (1.0f + 0.18f * t);
        const char* goTxt = "GO!";
        const Vector2 goSz = MeasureTextEx(assets.uiFont(), goTxt, fontSize, 2.0f);
        DrawTextEx(assets.uiFont(), goTxt,
                   Vector2{(viewportW - goSz.x) * 0.5f, (viewportH - goSz.y) * 0.5f - 20.0f},
                   fontSize, 2.0f, Fade(Color{74, 222, 128, 255}, alpha));
    }
}

} // namespace gta::render
