#pragma once
#include <memory>
#include "app/GameContext.hpp"
#include "scenes/IScene.hpp"

namespace gta::scenes {

class TitleScene final : public IScene {
public:
    explicit TitleScene(app::GameContext& ctx) : ctx_(ctx) {}
    void update(float dt) override;
    void render() override;
private:
    app::GameContext& ctx_;
};

class HelpScene final : public IScene {
public:
    explicit HelpScene(app::GameContext& ctx) : ctx_(ctx) {}
    void update(float dt) override;
    void render() override;
private:
    app::GameContext& ctx_;
};

class IdInputScene final : public IScene {
public:
    explicit IdInputScene(app::GameContext& ctx) : ctx_(ctx) {}
    void onEnter() override { openedFrame_ = ctx_.frameNo; }
    bool allowMuteHotkey() const override { return false; }
    void update(float dt) override;
    void render() override;
    void renderImGui() override;
private:
    app::GameContext& ctx_;
    unsigned long long openedFrame_ = 0;
};

class LeaderboardScene final : public IScene {
public:
    explicit LeaderboardScene(app::GameContext& ctx) : ctx_(ctx) {}
    void update(float dt) override;
    void render() override;
private:
    app::GameContext& ctx_;
};

class MapSelectScene final : public IScene {
public:
    explicit MapSelectScene(app::GameContext& ctx) : ctx_(ctx) {}
    void update(float dt) override;
    void render() override;
private:
    app::GameContext& ctx_;
};

/// Manual-confirm loading/briefing screen (preserves teammate's C1 UX: no forced auto-start).
class TransitionScene final : public IScene {
public:
    explicit TransitionScene(app::GameContext& ctx) : ctx_(ctx) {}
    void update(float dt) override;
    void render() override;
private:
    app::GameContext& ctx_;
    float loadingElapsed_ = 0.0f;
};

class ResultScene final : public IScene {
public:
    explicit ResultScene(app::GameContext& ctx) : ctx_(ctx) {}
    void update(float dt) override;
    void render() override;
private:
    app::GameContext& ctx_;
};

} // namespace gta::scenes
