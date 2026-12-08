#pragma once
#include <algorithm>
#include <cstring>
#include <string>
#include "assets/AssetManager.hpp"
#include "audio/AudioManager.hpp"
#include "config/ConfigLoader.hpp"
#include "config/GameConfig.hpp"
#include "config/LeaderboardIO.hpp"
#include "render/BackgroundLayout.hpp"
#include "render/RoadRenderer.hpp"
#include "scenes/SceneManager.hpp"
#include "sim/Projection.hpp"
#include "sim/ScoringRules.hpp"
#include "ui/DebugPanel.hpp"

namespace gta::app {

/// Shared runtime services & cross-scene state passed by reference to every IScene.
struct GameContext {
    config::ConfigLoader configLoader{"assets/config/game_config.json"};
    config::GameConfig cfg;
    config::LeaderboardIO leaderboardIO{"assets/config/leaderboard.json"};
    config::SaveProfile profile;
    assets::AssetManager assets;
    audio::AudioManager audio;
    scenes::SceneManager scenes;

    ui::M1DebugState debugUi{};
    sim::RoadGeometry roadGeo{};
    render::ViewportScale viewportScale{};
    unsigned long long frameNo = 0;

    int selectedStageIdx       = 0;
    int leaderboardStageIdx    = 0;
    sim::GameMode selectedMode = sim::GameMode::Normal;
    bool hasSeenOpeningCutscene = false;
    char playerIdBuf[48]       = {};

    // Last completed run summary passed from PlayScene -> ResultScene
    sim::RunStats lastRunStats{};
    std::string lastTitleBadge;

    float viewportW() const { return static_cast<float>(cfg.viewport.width); }
    float viewportH() const { return static_cast<float>(cfg.viewport.height); }

    Vector2 virtualMousePos() const {
        const Vector2 raw = GetMousePosition();
        const auto pt = render::screenToVirtualPoint(viewportScale, raw.x, raw.y);
        return Vector2{pt.x, pt.y};
    }

    render::BackgroundParams bgParams() const {
        return render::BackgroundParams{
            cfg.background.enableSkyImage    && debugUi.useSkyImage,
            cfg.background.enableGroundImage && debugUi.useGroundImage,
            cfg.background.enableMenuImage   && debugUi.useMenuImage,
            cfg.background.enableSkyline     && debugUi.useSkyline
        };
    }

    render::BackgroundLayout bgLayout() const {
        return render::BackgroundLayout::from(roadGeo);
    }

    const config::StageDef& stageAt(int idx) const {
        static const config::StageDef kFallback{};
        if (cfg.stages.empty()) return kFallback;
        return cfg.stages[static_cast<size_t>(std::clamp(idx, 0, static_cast<int>(cfg.stages.size()) - 1))];
    }

    void syncPlayerIdBuffer() {
        std::memset(playerIdBuf, 0, sizeof(playerIdBuf));
        std::strncpy(playerIdBuf, profile.lastPlayerId.c_str(), sizeof(playerIdBuf) - 1);
    }
};

} // namespace gta::app
