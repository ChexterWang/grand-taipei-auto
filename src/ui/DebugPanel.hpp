#pragma once
#include <string>
#include "assets/AssetManager.hpp"
#include "config/ConfigLoader.hpp"
#include "config/GameConfig.hpp"
#include "sim/CarPhysics.hpp"
#include "sim/TrackSystem.hpp"

namespace gta::ui {

struct M1DebugState {
    bool visible           = true;
    bool showDebugBounds   = false;
    bool showPortraitCard  = true;
    bool enableRoadProps   = true;
    int selectedStageIdx   = 0;
    float manualCurveBias  = 0.0f;
    size_t ecsEntityCount  = 0;
    size_t particleCount   = 0;
    sim::TrackSample trackSample{};
    std::string statusMsg;
};

void drawM1DebugPanel(
    M1DebugState& uiState,
    config::GameConfig& cfg,
    config::ConfigLoader& loader,
    assets::AssetManager& assets,
    const sim::CarState& car,
    bool& outStageChanged
);

} // namespace gta::ui
