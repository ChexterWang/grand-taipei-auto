#pragma once
#include <raylib.h>
#include <vector>
#include "assets/AssetManager.hpp"
#include "config/GameConfig.hpp"
#include "render/BackgroundLayout.hpp"
#include "sim/Projection.hpp"

namespace gta::render {

/// 每幀組一次：有效開關 = 設定檔 background.enable_* AND Debug 面板勾選。
struct BackgroundParams {
    bool sky     = false;
    bool ground  = false;
    bool menu    = false;
    bool skyline = false;
};

Color stageGroundColor(const config::StageDef& stage);
Color stageFogColor(const config::StageDef& stage);

void drawMenuParallaxBg(
    assets::AssetManager& assets,
    const config::BackgroundConfig& bgCfg,
    bool useMenuImage,
    float viewportW,
    float viewportH,
    float timeSec,
    Vector2 mousePos
);

bool drawSkyBands(
    const std::vector<config::SkyBand>& bands,
    float x, float y, float w, float h
);

bool drawSkyline(
    const std::vector<config::SkylineLayer>& layers,
    float x, float y, float w, float skyH,
    float distanceM, float curveOffset
);

void drawStageThumbScene(
    const config::StageDef& st,
    const RectF& thumb,
    bool unlocked,
    const std::vector<config::SkylineLayer>* skyline
);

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
);

} // namespace gta::render
