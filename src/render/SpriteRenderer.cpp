#include "render/SpriteRenderer.hpp"
#include <algorithm>

namespace gta::render {

void drawRoadSprite(
    assets::AssetManager& assets,
    const config::VisualEntitySpec& spec,
    const sim::ProjectedPoint& proj,
    const SpriteDrawOptions& opts
) {
    const float destW = sim::RoadGeometry::laneWidthToPixels(spec.worldWidthLanes, proj.roadW);
    const float aspect = (spec.sprite.frameW > 0)
        ? static_cast<float>(spec.sprite.frameH) / static_cast<float>(spec.sprite.frameW)
        : 1.0f;
    const float destH = destW * aspect;

    // 1. Grounded elliptical shadow (never bake hard shadows into PNG sprites)
    if (opts.drawGroundShadow) {
        DrawEllipse(
            static_cast<int>(proj.screenX),
            static_cast<int>(proj.screenY),
            destW * 0.46f,
            std::max(3.0f, destW * 0.11f),
            Color{0, 0, 0, 115}
        );
    }

    // 2. Draw Sprite Sheet frame or graceful color-box fallback
    const Texture2D* tex = assets.getTexture(spec.sprite.path, false);
    if (tex != nullptr) {
        const int frameIdx = spec.sprite.frameIndexFor(opts.stateName);
        const Rectangle srcRect{
            static_cast<float>(frameIdx * spec.sprite.frameW),
            0.0f,
            static_cast<float>(spec.sprite.frameW),
            static_cast<float>(spec.sprite.frameH)
        };
        const Rectangle destRect{
            proj.screenX,
            proj.screenY,
            destW,
            destH
        };
        // Bottom-center origin keeps tires/feet locked to the road surface at any scale
        const Vector2 origin{destW * 0.5f, destH};
        DrawTexturePro(*tex, srcRect, destRect, origin, opts.rotationDeg, opts.tint);
    } else {
        // Fallback placeholder when art PNG is not yet delivered
        const Rectangle box{proj.screenX - destW * 0.5f, proj.screenY - destH, destW, destH};
        DrawRectangleRec(box, Fade(opts.fallbackColor, 0.85f));
        DrawRectangleLinesEx(box, 2.0f, WHITE);
    }

    // 3. Optional M0 debug overlay: Bottom-center anchor dot + decoupled hitbox width
    if (opts.showDebugBounds) {
        const float hitW = sim::RoadGeometry::laneWidthToPixels(spec.hitboxHalfLane * 2.0f, proj.roadW);
        DrawRectangleLines(
            static_cast<int>(proj.screenX - hitW * 0.5f),
            static_cast<int>(proj.screenY - destH * 0.85f),
            static_cast<int>(hitW),
            static_cast<int>(destH * 0.85f),
            LIME
        );
        DrawCircle(static_cast<int>(proj.screenX), static_cast<int>(proj.screenY), 4.0f, MAGENTA);
        if (!opts.debugLabel.empty()) {
            DrawTextEx(
                assets.uiFont(),
                opts.debugLabel.c_str(),
                Vector2{proj.screenX - destW * 0.45f, proj.screenY - destH - 22.0f},
                18.0f,
                1.0f,
                YELLOW
            );
        }
    }
}

void drawPortraitFramed(
    assets::AssetManager& assets,
    const std::string& portraitPath,
    Rectangle frameRect,
    float slideOffsetX
) {
    DrawRectangleRec(frameRect, Color{15, 23, 42, 220});
    DrawRectangleLinesEx(frameRect, 2.0f, Color{56, 189, 248, 220});

    BeginScissorMode(
        static_cast<int>(frameRect.x),
        static_cast<int>(frameRect.y),
        static_cast<int>(frameRect.width),
        static_cast<int>(frameRect.height)
    );

    const Texture2D* tex = assets.getTexture(portraitPath, true);
    if (tex != nullptr && tex->width > 0 && tex->height > 0) {
        // Fit portrait height cleanly while preserving native aspect ratio, bottom-aligned
        const float scale = std::min(
            (frameRect.width - 12.0f) / static_cast<float>(tex->width),
            (frameRect.height - 12.0f) / static_cast<float>(tex->height)
        );
        const float drawW = static_cast<float>(tex->width) * scale;
        const float drawH = static_cast<float>(tex->height) * scale;
        const Rectangle src{0.0f, 0.0f, static_cast<float>(tex->width), static_cast<float>(tex->height)};
        const Rectangle dst{
            frameRect.x + (frameRect.width - drawW) * 0.5f + slideOffsetX,
            frameRect.y + frameRect.height - drawH,
            drawW,
            drawH
        };
        DrawTexturePro(*tex, src, dst, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
    } else {
        DrawTextEx(
            assets.uiFont(),
            "立繪預留區 (PNG)",
            Vector2{frameRect.x + 16.0f, frameRect.y + frameRect.height * 0.45f},
            20.0f,
            1.0f,
            SKYBLUE
        );
    }

    EndScissorMode();
}

} // namespace gta::render
