#include "app/GameApp.hpp"
#include "core/GameExceptions.hpp"
#include <spdlog/spdlog.h>
#include <exception>

int main() {
    try {
        gta::app::GameApp app;
        app.init();
        app.run();
        return 0;
    } catch (const gta::core::GameException& e) {
        spdlog::critical("Fatal GameException: {}", e.what());
        return 1;
    } catch (const std::exception& e) {
        spdlog::critical("Unhandled std::exception: {}", e.what());
        return 2;
    }
}
