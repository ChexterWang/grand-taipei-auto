#pragma once
#include <functional>
#include <memory>
#include <string>
#include "scenes/IScene.hpp"

namespace gta::app { struct GameContext; }

namespace gta::scenes {

/// Unified comic 4-panel + full-CG cutscene player with speech bubbles and JOJO-style SFX.
/// Driven completely by `assets/config/cutscenes.json` via `core/CutsceneTimeline.hpp`.
class CutsceneScene final : public IScene {
public:
    using NextSceneFactory = std::function<std::unique_ptr<IScene>()>;

    CutsceneScene(app::GameContext& ctx, std::string sequenceId, NextSceneFactory nextFactory);

    void onEnter() override;
    void onExit() override;
    void update(float dt) override;
    void render() override;

private:
    void finishCutscene();
    void triggerNodeAudio(int nodeIdx);

    app::GameContext& ctx_;
    std::string sequenceId_;
    NextSceneFactory nextFactory_;

    float elapsedSec_    = 0.0f;
    int lastAudioNode_   = -1;
    bool sirenActive_    = false;
    bool finished_       = false;
};

} // namespace gta::scenes
