#pragma once
#include <raylib.h>
#include <vector>
#include "assets/AssetManager.hpp"
#include "config/GameConfig.hpp"
#include "render/ScorePopup.hpp"
#include "sim/CarPhysics.hpp"
#include "sim/DriftBar.hpp"
#include "sim/EventLog.hpp"
#include "sim/GpsLayout.hpp"
#include "sim/HpBarAnim.hpp"
#include "sim/PursuitSystem.hpp"
#include "sim/ScoringRules.hpp"
#include "sim/TutorialSystem.hpp"

namespace gta::render {

struct GpsMarker {
    float laneX = 0.0f;
    float zRel  = 0.0f;
    int kind    = 0; // 0=soft, 1=hard, 2=powerup
};

bool uiButton(
    const Font& font,
    Vector2 mousePos,
    Rectangle rect,
    const char* label,
    Color bg,
    Color border,
    Color textCol = WHITE,
    float fontSize = 22.0f
);

Rectangle gpsProgressRect(float viewportW);
Rectangle gpsRadarRect(float viewportW);

void drawGpsProgressBar(
    const assets::AssetManager& assets,
    const std::vector<GpsMarker>& markers,
    const sim::CarState& car,
    const sim::PursuitState& pursuit,
    const config::StageDef& stage,
    float viewportW
);

void drawGpsRadar(
    const assets::AssetManager& assets,
    const std::vector<GpsMarker>& markers,
    const sim::CarState& car,
    const sim::PursuitState& pursuit,
    float viewportW
);

void drawPursuitRingAndMirror(
    assets::AssetManager& assets,
    const sim::PursuitState& pursuit,
    float bearingDeg,
    float viewportW,
    float viewportH
);

void drawEventLog(assets::AssetManager& assets, const sim::EventLog& log);

void drawDriftBar(
    assets::AssetManager& assets,
    const sim::DriftBarAnim& bar,
    float t1, float t2, float t3,
    float carScreenX, float carScreenY,
    bool policeChasing
);

void drawTutorialBand(
    assets::AssetManager& assets,
    const sim::TutorialState& tut,
    bool wDown,
    float viewportW
);

void drawScorePopups(
    assets::AssetManager& assets,
    const std::vector<ScorePopup>& popups
);

void drawHpStatusPanel(
    assets::AssetManager& assets,
    const sim::RunStats& runStats,
    const sim::HpBarAnim& hpAnim,
    bool isTutorial
);

void drawHelpOverlay(
    assets::AssetManager& assets,
    float viewportW,
    float viewportH,
    Vector2 mousePos,
    bool isInGamePause,
    bool& outClose,
    bool& outReturnToMenu,
    bool& outRestart,
    const char* sessionLine = nullptr
);

void drawRaceCountdownOverlay(
    assets::AssetManager& assets,
    float viewportW,
    float viewportH,
    float raceCountdownSec,
    float goBannerSec
);

} // namespace gta::render
