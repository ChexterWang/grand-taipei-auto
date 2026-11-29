#pragma once
#include <raylib.h>
#include <string>
#include "assets/AssetManager.hpp"
#include "config/GameConfig.hpp"
#include "sim/Projection.hpp"

namespace gta::render {

struct SpriteDrawOptions {
    std::string stateName  = "idle";
    float rotationDeg      = 0.0f;
    Color tint             = WHITE;
    Color fallbackColor    = ORANGE;
    std::string debugLabel;
    bool showDebugBounds   = false;
    bool drawGroundShadow  = true;
};

/// Draws a road entity anchored at Bottom-Center (foot/tire center on road surface),
/// scaling cleanly from world_width_lanes rather than raw pixel size.
void drawRoadSprite(
    assets::AssetManager& assets,
    const config::VisualEntitySpec& spec,
    const sim::ProjectedPoint& proj,
    const SpriteDrawOptions& opts
);

/// Draws a transition portrait clipped cleanly inside a target UI rectangle.
void drawPortraitFramed(
    assets::AssetManager& assets,
    const std::string& portraitPath,
    Rectangle frameRect,
    float slideOffsetX = 0.0f
);

} // namespace gta::render
