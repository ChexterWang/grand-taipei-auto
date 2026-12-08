#include "app/GameApp.hpp"
#include "core/GameExceptions.hpp"
#include "core/Utf8Codepoints.hpp"
#include "scenes/MenuScenes.hpp"
#include <imgui.h>
#include <raylib.h>
#include <rlImGui.h>
#include <spdlog/spdlog.h>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>

namespace gta::app {

namespace {

std::string readFileUtf8(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

// Preserves teammate's Dear ImGui 1.92+ Debug assertion fix:
// Explicitly loads vector default font so switching io.FontDefault to 18px CJK
// does not trip ImGui's AddFontDefault() bitmap/vector heuristic assertion.
void loadImGuiDefaultFont() {
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.SizePixels = 13.0f;
#if !defined(__APPLE__)
    const float dpiScale = GetWindowScaleDPI().y;
    if (!IsWindowState(FLAG_WINDOW_HIGHDPI)) {
        cfg.SizePixels = std::ceil(cfg.SizePixels * dpiScale);
    }
    cfg.ExtraSizeScale = dpiScale;
#endif
    cfg.PixelSnapH = true;
    io.Fonts->AddFontDefaultVector(&cfg);
}

} // namespace

GameApp::~GameApp() {
    if (!initialized_) return;
    ctx_.scenes.shutdown();
    ctx_.audio.shutdown();
    if (virtualCanvas_.id != 0) {
        UnloadRenderTexture(virtualCanvas_);
        virtualCanvas_ = RenderTexture2D{};
    }
    ctx_.assets.unloadAll();
    rlImGuiShutdown();
    CloseWindow();
    initialized_ = false;
}

void GameApp::loadConfigsAndSaveData() {
    std::string cfgErr;
    if (!ctx_.configLoader.load(ctx_.cfg, cfgErr)) {
        spdlog::warn("Config fallback active: {}", cfgErr);
    }

    try {
        ctx_.leaderboardIO.loadOrSeedDefaults(ctx_.profile);
    } catch (const core::SaveDataException& e) {
        spdlog::error("{} — safely falling back to default leaderboard.", e.what());
    }
    ctx_.syncPlayerIdBuffer();
    ctx_.debugUi.visible = false;
}

void GameApp::initFonts() {
    core::Utf8CodepointCollector cpCollector;
    cpCollector.addUtf8(ctx_.configLoader.readRawText());
    cpCollector.addUtf8(readFileUtf8("assets/config/leaderboard.json"));
    cpCollector.addUtf8(readFileUtf8("assets/fonts/ui_charset.txt"));

    if (ctx_.assets.loadCjkFont(ctx_.cfg.font.primaryTtf, ctx_.cfg.font.baseSize, cpCollector.toVector())) {
        spdlog::info("Verified CJK font loaded: {} ({} glyphs)", ctx_.assets.activeFontPath(), cpCollector.count());
        ImGuiIO& io = ImGui::GetIO();
        ImFont* cjkImFont = io.Fonts->AddFontFromFileTTF(
            ctx_.assets.activeFontPath().c_str(), 18.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull()
        );
        if (cjkImFont) io.FontDefault = cjkImFont;
    } else {
        spdlog::error("CJK font load failed! Check assets/fonts/NotoSansTC-Bold.ttf");
    }
}

void GameApp::init() {
    spdlog::set_level(spdlog::level::info);
    spdlog::info("Initializing Grand Taipei Auto M4.5 (Teammate V2 HUD + 5-Layer Polymorphic Architecture)");

    loadConfigsAndSaveData();

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(ctx_.cfg.viewport.width, ctx_.cfg.viewport.height, ctx_.cfg.title.c_str());
    SetTargetFPS(ctx_.cfg.viewport.fps);
    SetExitKey(KEY_NULL);
    rlImGuiSetLoadFontsCallback(loadImGuiDefaultFont);
    rlImGuiSetup(true);

    virtualCanvas_ = LoadRenderTexture(ctx_.cfg.viewport.width, ctx_.cfg.viewport.height);
    if (virtualCanvas_.id != 0) {
        SetTextureFilter(virtualCanvas_.texture, TEXTURE_FILTER_BILINEAR);
    }
    ctx_.viewportScale = render::computeViewportScale(
        static_cast<float>(GetScreenWidth()),
        static_cast<float>(GetScreenHeight()),
        ctx_.viewportW(),
        ctx_.viewportH()
    );

    initFonts();
    ctx_.audio.init("assets/audio");

    ctx_.scenes.requestTransition(std::make_unique<scenes::TitleScene>(ctx_));
    ctx_.scenes.applyPending();
    initialized_ = true;
}

void GameApp::run() {
    while (!WindowShouldClose()) {
        ++ctx_.frameNo;
        const float rawDt = GetFrameTime();

        hotReloadTimer_ += rawDt;
        if (hotReloadTimer_ >= 0.5f) {
            hotReloadTimer_ = 0.0f;
            std::string reloadErr;
            if (ctx_.configLoader.pollHotReload(ctx_.cfg, reloadErr)) {
                ctx_.debugUi.statusMsg = "Hot-reloaded game_config.json!";
            }
        }

        ctx_.scenes.applyPending();
        scenes::IScene* active = ctx_.scenes.active();
        if (!active) break;

        if (IsKeyPressed(KEY_F11)) {
            ToggleBorderlessWindowed();
        }
        ctx_.viewportScale = render::computeViewportScale(
            static_cast<float>(GetScreenWidth()),
            static_cast<float>(GetScreenHeight()),
            ctx_.viewportW(),
            ctx_.viewportH()
        );

        if (active->allowMuteHotkey() && IsKeyPressed(KEY_M)) {
            ctx_.audio.toggleMute();
        }

        active->update(rawDt);

        if (virtualCanvas_.id != 0) {
            BeginTextureMode(virtualCanvas_);
            ClearBackground(Color{9, 13, 22, 255});
            active->render();
            EndTextureMode();

            BeginDrawing();
            ClearBackground(BLACK);
            const auto& vs = ctx_.viewportScale;
            DrawTexturePro(
                virtualCanvas_.texture,
                Rectangle{0.0f, 0.0f, static_cast<float>(virtualCanvas_.texture.width), -static_cast<float>(virtualCanvas_.texture.height)},
                Rectangle{vs.dst.x, vs.dst.y, vs.dst.w, vs.dst.h},
                Vector2{0.0f, 0.0f},
                0.0f,
                WHITE
            );
        } else {
            BeginDrawing();
            ClearBackground(Color{9, 13, 22, 255});
            active->render();
        }

        rlImGuiBegin();
        active->renderImGui();
        rlImGuiEnd();
        EndDrawing();
    }
}

} // namespace gta::app
