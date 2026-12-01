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
    bool useSkyImage       = true;   // 有效開關 = 設定檔 background.enable_* AND 本勾選
    bool useGroundImage    = true;
    bool useMenuImage      = true;
    bool useSkyline        = true;   // 遠景剪影層（與上面不同：不是圖檔，是程序繪製）
    bool skyOutsideShakeCam = false; // 實驗開關：Phase 1.6（尚未實作，保留欄位）
    int selectedStageIdx   = 0;
    float manualCurveBias  = 0.0f;
    size_t ecsEntityCount  = 0;
    size_t particleCount   = 0;
    sim::TrackSample trackSample{};
    std::string statusMsg;
    int testScorePopupDelta = 0;     // 面板按鈕設定，由主迴圈讀取後清 0：只測跳字外觀，不改實際分數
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
