#pragma once
#include <entt/entt.hpp>
#include <raylib.h>
#include <string>
#include <vector>
#include "app/GameContext.hpp"
#include "core/FixedPool.hpp"
#include "core/FixedTimestep.hpp"
#include "core/RoadCoord.hpp"
#include "render/HudRenderer.hpp"
#include "render/ParticleSystem.hpp"
#include "render/ScorePopup.hpp"
#include "scenes/IScene.hpp"
#include "sim/CarPhysics.hpp"
#include "sim/DriftBar.hpp"
#include "sim/EventLog.hpp"
#include "sim/HpBarAnim.hpp"
#include "sim/MovementAI.hpp"
#include "sim/Projection.hpp"
#include "sim/PursuitSystem.hpp"
#include "sim/ScoringRules.hpp"
#include "sim/TrackSystem.hpp"
#include "sim/TutorialSystem.hpp"

namespace gta::scenes {

/// Polymorphic gameplay scene preserving 100% of teammate's V2 HUD, B1 ScorePopups,
/// EventLog, DriftBar, Split GPS, Pursuit Ring, and Progressive Tutorial Band,
/// refactored cleanly with FixedPool<BulletComp, 64> & RoadCoord.
class PlayScene final : public IScene {
public:
    PlayScene(app::GameContext& ctx, bool asTutorial);

    void onEnter() override;
    void update(float dt) override;
    void render() override;
    void renderImGui() override;
    void onExit() override;

private:
    struct TransformRoad {
        core::RoadCoord pos{};
        float speedZ = 0.0f;
    };

    struct ObstacleComp {
        std::string defId;
        bool isHard            = false;
        bool isProtectedAnimal = false;
        bool grazed            = false;
        bool hit               = false;
        std::string state      = "idle";
        sim::ObstacleMotionState motion{};
    };

    struct PowerupComp { std::string type; };
    struct CrosswalkComp { bool resolved = false; };
    struct RoadsidePropComp { std::string themeId; };

    struct BulletComp {
        core::RoadCoord pos{};
        float vx    = 0.0f;
        float vz    = 14.0f;
        Color color = Color{244, 63, 94, 255};
    };

    void resetStageRun();
    sim::CarInput gatherInput() const;
    void logEvent(sim::LogKind kind, std::string text, std::vector<sim::LogTag> tags = {});
    void onScoreEvent(int delta, int combo = 0);
    void stepSimulation(const sim::CarInput& rawInput, float fdt);
    void updateTutorialTriggers(const sim::CarInput& input, float fdt);
    void updateSpawners(float deltaDist, float fdt);
    bool updateEntitiesAndCollisions(float deltaDist, float fdt);
    void updateBullets(float deltaDist, float fdt);
    void triggerMegaphone();
    void beginEndingSequence(sim::RunOutcome outcome);
    std::vector<render::GpsMarker> collectGpsMarkers() const;
    void renderWorld();
    void renderHud();

    app::GameContext& ctx_;
    bool asTutorial_;

    core::FixedTimestep timestep_{1.0 / 60.0};
    sim::TrackSystem track_{};
    sim::CarState car_{};
    sim::RunStats runStats_{};
    sim::PursuitState pursuit_{};
    sim::TutorialState tutorial_{};
    sim::RoadCurveLUT frameCurveLUT_{};
    render::ParticleSystem particles_{};

    // Teammate V2 HUD / feedback state
    sim::EventLog eventLog_{};
    std::vector<render::ScorePopup> scorePopups_;
    float scoreBounceSec_      = 0.0f;
    bool scoreBounceNegative_  = false;
    sim::HpBarAnim hpAnim_{};
    sim::DriftBarAnim driftBarAnim_{};
    float ringAngleDeg_        = 180.0f;
    bool ringPrimed_           = false;

    entt::registry registry_;
    core::FixedPool<BulletComp, 64> bullets_;

    config::VisualEntitySpec policeVisual_{};
    config::VisualEntitySpec guaiGuaiVisual_{};
    config::VisualEntitySpec megaphoneVisual_{};

    bool isPausedHelp_      = false;
    bool pendingRestart_    = false;
    bool endingActive_      = false;
    float endingTimer_      = 0.0f;
    float raceCountdownSec_ = 0.0f;
    float goBannerSec_      = 0.0f;
    int lastCountdownDigit_ = 0;
    float spawnTimer_       = 1.2f;
    float crosswalkTimer_   = 11.5f;
    bool isRedLight_        = false;
    float redLightTimer_    = 0.0f;
    float propSpawnAccum_   = 0.0f;
    float speedFlashTimer_  = 0.0f;
    float speedCamCooldown_ = 1.5f;
    float stallTimer_       = 0.0f;
};

} // namespace gta::scenes
