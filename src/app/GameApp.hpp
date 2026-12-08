#pragma once
#include "app/GameContext.hpp"

namespace gta::app {

class GameApp {
public:
    GameApp() = default;
    ~GameApp();

    GameApp(const GameApp&) = delete;
    GameApp& operator=(const GameApp&) = delete;

    void init();
    void run();

private:
    void loadConfigsAndSaveData();
    void initFonts();

    GameContext ctx_;
    RenderTexture2D virtualCanvas_{};
    bool initialized_     = false;
    float hotReloadTimer_ = 0.0f;
};

} // namespace gta::app
