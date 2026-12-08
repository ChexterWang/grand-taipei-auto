#include "scenes/CutsceneScene.hpp"

#include <raylib.h>
#include <algorithm>
#include <cmath>
#include <string>

#include "app/GameContext.hpp"
#include "core/CutsceneTimeline.hpp"
#include "core/Easing.hpp"

namespace gta::scenes {

namespace {

constexpr float kFadeSec  = 0.30f;
constexpr float kEnterSec = 0.30f;

void drawComicBg(const std::string& bgTheme, float W, float H) {
    if (bgTheme == "white") {
        DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), RAYWHITE);
        return;
    }
    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Color{12, 12, 16, 255});
    // Subtle manga halftone dot grid matching HTML `.pg.dark`
    const int step = 18;
    const Color dotCol{255, 255, 255, 16};
    for (int y = 9; y < static_cast<int>(H); y += step) {
        for (int x = 9; x < static_cast<int>(W); x += step) {
            DrawCircle(x, y, 1.5f, dotCol);
        }
    }
}

void drawDialogueBubble(const Font& font, const config::CutsceneDialogueLine& line,
                        float W, float H, float ageSec, float pageAlpha) {
    if (ageSec < 0.0f || line.text.empty()) return;
    const float popT = core::cutsceneRamp(ageSec, 0.22f);
    const float alpha = std::min(1.0f, popT * 2.5f) * pageAlpha;
    if (alpha <= 0.01f) return;

    const float fontSize = 20.0f;
    const float padX = 18.0f;
    const float padY = 11.0f;
    const Vector2 txtSz = MeasureTextEx(font, line.text.c_str(), fontSize, 1.0f);
    const float boxW = std::min(W * 0.72f, txtSz.x + padX * 2.0f);
    const float boxH = txtSz.y + padY * 2.0f;

    const float cx = std::clamp(line.xNorm * W, boxW * 0.5f + 14.0f, W - boxW * 0.5f - 14.0f);
    const float cy = std::clamp(line.yNorm * H, boxH * 0.5f + 26.0f, H - boxH * 0.5f - 18.0f);
    const float lift = (1.0f - core::easeOutBack(popT)) * 12.0f;
    const Rectangle box{cx - boxW * 0.5f, cy - boxH * 0.5f + lift, boxW, boxH};

    const bool isJagged  = (line.bubbleStyle == "jagged");
    const bool isWhisper = (line.bubbleStyle == "whisper");

    if (isJagged) {
        // Spiky manga action shadow + sharp frame
        const Rectangle shadow{box.x + 5.0f, box.y + 5.0f, box.width, box.height};
        DrawRectangleRec(shadow, Fade(Color{185, 28, 28, 255}, 0.85f * alpha));
        DrawRectangleRec(box, Fade(Color{254, 249, 195, 255}, 0.97f * alpha));
        DrawRectangleLinesEx(box, 3.0f, Fade(BLACK, alpha));
        // Corner action spikes
        DrawTriangle(Vector2{box.x - 10.0f, box.y + box.height * 0.5f},
                     Vector2{box.x + 2.0f,  box.y + box.height * 0.30f},
                     Vector2{box.x + 2.0f,  box.y + box.height * 0.70f},
                     Fade(BLACK, alpha));
        DrawTriangle(Vector2{box.x + box.width + 10.0f, box.y + box.height * 0.5f},
                     Vector2{box.x + box.width - 2.0f,  box.y + box.height * 0.70f},
                     Vector2{box.x + box.width - 2.0f,  box.y + box.height * 0.30f},
                     Fade(BLACK, alpha));
    } else if (isWhisper) {
        DrawRectangleRounded(box, 0.25f, 6, Fade(Color{15, 23, 42, 230}, alpha));
        DrawRectangleRoundedLinesEx(box, 0.25f, 6, 1.5f, Fade(Color{148, 163, 184, 220}, alpha));
    } else {
        const Rectangle shadow{box.x + 4.0f, box.y + 4.0f, box.width, box.height};
        DrawRectangleRounded(shadow, 0.32f, 8, Fade(BLACK, 0.35f * alpha));
        DrawRectangleRounded(box, 0.32f, 8, Fade(RAYWHITE, 0.96f * alpha));
        DrawRectangleRoundedLinesEx(box, 0.32f, 8, 2.5f, Fade(BLACK, alpha));
    }

    if (!line.speaker.empty()) {
        const Vector2 spSz = MeasureTextEx(font, line.speaker.c_str(), 15.0f, 1.0f);
        const Rectangle tag{box.x + 10.0f, box.y - 20.0f, spSz.x + 16.0f, 22.0f};
        const Color tagBg = isJagged ? Color{220, 38, 38, 255}
                          : isWhisper ? Color{51, 65, 85, 255}
                                      : Color{15, 23, 42, 255};
        DrawRectangleRounded(tag, 0.25f, 4, Fade(tagBg, alpha));
        DrawTextEx(font, line.speaker.c_str(), Vector2{tag.x + 8.0f, tag.y + 3.0f},
                   15.0f, 1.0f, Fade(GOLD, alpha));
    }

    const Color textCol = isWhisper ? Color{226, 232, 240, 255} : Color{15, 23, 42, 255};
    DrawTextEx(font, line.text.c_str(),
               Vector2{box.x + (box.width - txtSz.x) * 0.5f, box.y + padY},
               fontSize, 1.0f, Fade(textCol, alpha));
}

void drawJojoSfx(assets::AssetManager& assets, const config::CutsceneSfxCue& cue,
                 float W, float H, float ageSec, float pageAlpha, float globalTime) {
    if (ageSec < 0.0f) return;
    const float popT = core::cutsceneRamp(ageSec, 0.20f);
    const float alpha = std::min(1.0f, popT * 3.0f) * pageAlpha;
    if (alpha <= 0.01f) return;

    const float scale = 0.72f + 0.28f * core::easeOutBack(popT);
    const float jitterAmp = (cue.style == "menacing") ? 2.4f : (cue.style == "rumble" ? 3.2f : 1.5f);
    const float jx = std::sin(globalTime * 42.0f + cue.xNorm * 13.0f) * jitterAmp;
    const float jy = std::cos(globalTime * 37.0f + cue.yNorm * 17.0f) * jitterAmp;
    const float cx = cue.xNorm * W + jx;
    const float cy = cue.yNorm * H + jy;

    // Optional pre-rendered transparent SFX art takes priority if present
    if (!cue.imagePath.empty()) {
        if (const Texture2D* tex = assets.getTexture(cue.imagePath, false)) {
            const float dw = static_cast<float>(tex->width) * scale;
            const float dh = static_cast<float>(tex->height) * scale;
            DrawTexturePro(*tex,
                           Rectangle{0, 0, static_cast<float>(tex->width), static_cast<float>(tex->height)},
                           Rectangle{cx, cy, dw, dh},
                           Vector2{dw * 0.5f, dh * 0.5f},
                           cue.angleDeg, Fade(WHITE, alpha));
            return;
        }
    }
    if (cue.text.empty()) return;

    const Font& font = assets.uiFont();
    const float baseSize = (cue.style == "impact") ? 52.0f : 40.0f;
    const float fontSize = baseSize * scale;
    const Vector2 sz = MeasureTextEx(font, cue.text.c_str(), fontSize, 2.0f);
    const Vector2 origin{sz.x * 0.5f, sz.y * 0.5f};

    const Color fill = (cue.style == "menacing") ? Color{192, 132, 252, 255} // JOJO violet
                     : (cue.style == "impact")   ? Color{250, 204, 21, 255}  // impact gold
                                                 : Color{248, 113, 113, 255};// rumble crimson
    const Color rim  = (cue.style == "menacing") ? Color{59, 7, 100, 255} : BLACK;

    // Thick manga outline (8-way offset + deep drop shadow)
    DrawTextPro(font, cue.text.c_str(), Vector2{cx + 5.0f, cy + 5.0f}, origin, cue.angleDeg, fontSize, 2.0f, Fade(BLACK, 0.7f * alpha));
    static constexpr float kOff[8][2] = {{-3,0},{3,0},{0,-3},{0,3},{-2,-2},{2,-2},{-2,2},{2,2}};
    for (const auto& o : kOff) {
        DrawTextPro(font, cue.text.c_str(), Vector2{cx + o[0], cy + o[1]}, origin, cue.angleDeg, fontSize, 2.0f, Fade(rim, alpha));
    }
    DrawTextPro(font, cue.text.c_str(), Vector2{cx, cy}, origin, cue.angleDeg, fontSize, 2.0f, Fade(fill, alpha));
}

void drawRadialSpeedLines(float W, float H, float globalTime, float alpha) {
    const Vector2 center{W * 0.5f, H * 0.5f};
    const float rInner = std::min(W, H) * 0.36f;
    const float rOuter = std::hypot(W, H) * 0.60f;
    const int rays = 44;
    for (int i = 0; i < rays; ++i) {
        const float phase = static_cast<float>(i) * (6.2831853f / rays) + std::sin(globalTime * 18.0f + i) * 0.015f;
        const float pulse = 0.45f + 0.55f * std::sin(globalTime * 22.0f + i * 2.1f);
        const float r0 = rInner + (i % 3) * 28.0f;
        const Vector2 p0{center.x + std::cos(phase) * r0, center.y + std::sin(phase) * r0};
        const Vector2 p1{center.x + std::cos(phase) * rOuter, center.y + std::sin(phase) * rOuter};
        DrawLineEx(p0, p1, (i % 2 == 0) ? 3.0f : 1.6f, Fade(RAYWHITE, 0.35f * pulse * alpha));
    }
}

void drawColorShiftOverlay(const std::string& shift, float W, float H, float globalTime, float alpha) {
    if (shift == "warm") {
        DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Fade(Color{251, 146, 60, 255}, 0.14f * alpha));
    } else if (shift == "jojo_purple") {
        DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Fade(Color{126, 34, 206, 255}, 0.22f * alpha));
    } else if (shift == "siren_redblue") {
        const bool redPhase = std::sin(globalTime * 14.0f) >= 0.0f;
        const Color col = redPhase ? Color{239, 68, 68, 255} : Color{59, 130, 246, 255};
        DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Fade(col, 0.24f * alpha));
    }
}

} // namespace

CutsceneScene::CutsceneScene(app::GameContext& ctx, std::string sequenceId, NextSceneFactory nextFactory)
    : ctx_(ctx), sequenceId_(std::move(sequenceId)), nextFactory_(std::move(nextFactory)) {}

void CutsceneScene::onEnter() {
    elapsedSec_    = 0.0f;
    lastAudioNode_ = -1;
    sirenActive_   = false;
    finished_      = false;
    ctx_.audio.updateGameplayLoops(false, 0.0f, false);
    if (!ctx_.cfg.findCutscene(sequenceId_)) {
        finishCutscene();
    }
}

void CutsceneScene::onExit() {
    ctx_.audio.updateGameplayLoops(false, 0.0f, false);
}

void CutsceneScene::finishCutscene() {
    if (finished_) return;
    finished_ = true;
    ctx_.audio.updateGameplayLoops(false, 0.0f, false);
    if (nextFactory_) {
        ctx_.scenes.requestTransition(nextFactory_());
    }
}

void CutsceneScene::triggerNodeAudio(int nodeIdx) {
    const auto* seq = ctx_.cfg.findCutscene(sequenceId_);
    if (!seq || nodeIdx < 0 || nodeIdx >= static_cast<int>(seq->nodes.size())) return;
    const auto& node = seq->nodes[static_cast<size_t>(nodeIdx)];
    sirenActive_ = (node.onEnterSfx.find("siren") != std::string::npos || node.colorShift == "siren_redblue");
    ctx_.audio.updateGameplayLoops(false, 0.0f, sirenActive_);
    if (node.onEnterSfx.find("camera") != std::string::npos) {
        ctx_.audio.playCamera();
    } else if (node.kind == "full_cg" && !sirenActive_) {
        ctx_.audio.playBoost(2);
    }
}

void CutsceneScene::update(float dt) {
    if (finished_) return;
    const auto* seq = ctx_.cfg.findCutscene(sequenceId_);
    if (!seq || seq->nodes.empty()) {
        finishCutscene();
        return;
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        finishCutscene();
        return;
    }

    elapsedSec_ += dt;
    const auto step = core::evaluateSequenceAt(*seq, elapsedSec_, kFadeSec, kFadeSec);
    if (step.finished) {
        finishCutscene();
        return;
    }

    if (step.nodeIndex != lastAudioNode_) {
        lastAudioNode_ = step.nodeIndex;
        triggerNodeAudio(step.nodeIndex);
    }
    if (sirenActive_) {
        ctx_.audio.updateGameplayLoops(false, 0.0f, true);
    }

    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        const int nextIdx = step.nodeIndex + 1;
        if (nextIdx >= static_cast<int>(seq->nodes.size())) {
            finishCutscene();
        } else {
            elapsedSec_ = core::nodeStartTimeSec(*seq, nextIdx);
        }
    }
}

void CutsceneScene::render() {
    const float W = ctx_.viewportW();
    const float H = ctx_.viewportH();
    const auto* seq = ctx_.cfg.findCutscene(sequenceId_);
    if (!seq || seq->nodes.empty()) return;

    const auto step = core::evaluateSequenceAt(*seq, elapsedSec_, kFadeSec, kFadeSec);
    const auto& node = seq->nodes[static_cast<size_t>(step.nodeIndex)];
    const float globalTime = static_cast<float>(GetTime());

    drawComicBg(node.bgTheme, W, H);

    if (node.kind == "full_cg") {
        const float progress = std::clamp(step.localTimeSec / std::max(0.2f, node.durationSec), 0.0f, 1.0f);
        const float zoom = node.zoomStart + (node.zoomEnd - node.zoomStart) * core::easeOutCubic(progress);
        const float shakeX = (node.shakeAmp > 0.0f) ? std::sin(globalTime * 55.0f) * node.shakeAmp : 0.0f;
        const float shakeY = (node.shakeAmp > 0.0f) ? std::cos(globalTime * 47.0f) * node.shakeAmp : 0.0f;

        for (size_t i = 0; i < node.cgLayers.size(); ++i) {
            const auto& layer = node.cgLayers[i];
            const Texture2D* tex = ctx_.assets.getTexture(layer.imagePath, false);
            if (!tex || tex->id == 0) continue;
            const float panX = (layer.startX + (layer.endX - layer.startX) * core::easeOutCubic(progress)) * W;
            const bool isBaseLayer = (i == 0);
            if (isBaseLayer) {
                // Cover-fit 16:9 canvas with smooth camera zoom
                const float scale = std::max(W / static_cast<float>(tex->width),
                                             H / static_cast<float>(tex->height)) * zoom;
                const float dw = static_cast<float>(tex->width) * scale;
                const float dh = static_cast<float>(tex->height) * scale;
                DrawTexturePro(*tex,
                               Rectangle{0, 0, static_cast<float>(tex->width), static_cast<float>(tex->height)},
                               Rectangle{W * 0.5f + panX + shakeX, H * 0.5f + shakeY, dw, dh},
                               Vector2{dw * 0.5f, dh * 0.5f},
                               0.0f, Fade(WHITE, step.pageAlpha));
            } else {
                // Foreground parallax sprite layer (e.g. police car in villain ending)
                const float targetH = H * 0.44f * zoom;
                const float aspect = static_cast<float>(tex->width) / static_cast<float>(tex->height);
                const float dw = targetH * aspect;
                DrawTexturePro(*tex,
                               Rectangle{0, 0, static_cast<float>(tex->width), static_cast<float>(tex->height)},
                               Rectangle{W * 0.5f + panX + shakeX * 1.4f, H * 0.58f + shakeY, dw, targetH},
                               Vector2{dw * 0.5f, targetH * 0.5f},
                               0.0f, Fade(WHITE, step.pageAlpha));
            }
        }

        if (node.speedLines) {
            drawRadialSpeedLines(W, H, globalTime, step.pageAlpha);
        }
        drawColorShiftOverlay(node.colorShift, W, H, globalTime, step.pageAlpha);

        // Camera flash burst for warm reunion photo cue (~1.6s)
        if (node.onEnterSfx.find("camera") != std::string::npos) {
            const float flashAge = step.localTimeSec - 1.60f;
            if (flashAge >= 0.0f && flashAge < 0.35f) {
                const float fa = (1.0f - flashAge / 0.35f) * 0.85f;
                DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Fade(WHITE, fa));
            }
        }

        for (const auto& cue : node.sfxCues) {
            drawJojoSfx(ctx_.assets, cue, W, H, step.localTimeSec - cue.delaySec, step.pageAlpha, globalTime);
        }
        for (const auto& line : node.dialogues) {
            drawDialogueBubble(ctx_.assets.uiFont(), line, W, H, step.localTimeSec - line.delaySec, step.pageAlpha);
        }
    } else {
        // 4-panel comic page (aligned with stage00-intro-mock)
        for (int i = 0; i < static_cast<int>(node.panels.size()); ++i) {
            const auto& pnl = node.panels[static_cast<size_t>(i)];
            const auto anim = core::evaluatePanelAnim(step.localTimeSec, pnl.enterSec, pnl.enterFx, i, W, kEnterSec);
            if (!anim.visible) continue;

            const float px = pnl.xNorm * W + anim.offsetX;
            const float py = pnl.yNorm * H;
            const float pw = pnl.wNorm * W;
            const float ph = pnl.hNorm * H;
            const float dw = pw * anim.scale;
            const float dh = ph * anim.scale;
            const float cx = px + pw * 0.5f;
            const float cy = py + ph * 0.5f;
            const float alpha = anim.alpha * step.pageAlpha;

            const Texture2D* tex = ctx_.assets.getTexture(pnl.imagePath, false);
            if (tex && tex->id != 0) {
                DrawTexturePro(*tex,
                               Rectangle{0, 0, static_cast<float>(tex->width), static_cast<float>(tex->height)},
                               Rectangle{cx, cy, dw, dh},
                               Vector2{dw * 0.5f, dh * 0.5f},
                               0.0f, Fade(WHITE, alpha));
            } else {
                DrawRectangleRec(Rectangle{cx - dw * 0.5f, cy - dh * 0.5f, dw, dh}, Fade(Color{30, 41, 59, 255}, alpha));
                DrawRectangleLinesEx(Rectangle{cx - dw * 0.5f, cy - dh * 0.5f, dw, dh}, 3.0f, Fade(BLACK, alpha));
            }
        }

        // Draw SFX & speech bubbles above all panels so nothing gets clipped by panel overlap
        for (const auto& pnl : node.panels) {
            const float panelAge = step.localTimeSec - pnl.enterSec;
            if (panelAge < 0.0f) continue;
            for (const auto& cue : pnl.sfxCues) {
                drawJojoSfx(ctx_.assets, cue, W, H, panelAge - cue.delaySec, step.pageAlpha, globalTime);
            }
            for (const auto& line : pnl.dialogues) {
                drawDialogueBubble(ctx_.assets.uiFont(), line, W, H, panelAge - line.delaySec, step.pageAlpha);
            }
        }
    }

    // Subtle bottom-right navigation pill
    const char* hint = TextFormat("%d / %d ｜ [Space] 下一頁 ｜ [Esc] 跳過",
                                  step.nodeIndex + 1, static_cast<int>(seq->nodes.size()));
    const Vector2 hSz = MeasureTextEx(ctx_.assets.uiFont(), hint, 16.0f, 1.0f);
    const Rectangle pill{W - hSz.x - 36.0f, H - 40.0f, hSz.x + 22.0f, 28.0f};
    DrawRectangleRounded(pill, 0.35f, 6, Fade(Color{15, 23, 42, 210}, 0.9f));
    DrawTextEx(ctx_.assets.uiFont(), hint, Vector2{pill.x + 11.0f, pill.y + 5.0f}, 16.0f, 1.0f, LIGHTGRAY);
}

} // namespace gta::scenes
