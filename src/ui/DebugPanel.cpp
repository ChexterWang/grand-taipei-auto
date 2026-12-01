#include "ui/DebugPanel.hpp"
#include <imgui.h>
#include <algorithm>

namespace gta::ui {

void drawM1DebugPanel(
    M1DebugState& uiState,
    config::GameConfig& cfg,
    config::ConfigLoader& loader,
    assets::AssetManager& assets,
    const sim::CarState& car,
    bool& outStageChanged
) {
    outStageChanged = false;
    if (!uiState.visible) return;

    ImGui::SetNextWindowPos(ImVec2(16, 152), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(350, 470), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("M1 Engine & Physics Telemetry [F1]", &uiState.visible)) {
        ImGui::Text("FPS: %d | ECS Entities: %zu | Particles: %zu",
                    GetFPS(), uiState.ecsEntityCount, uiState.particleCount);
        ImGui::Text("Textures: %zu | Font: %s",
                    assets.loadedTextureCount(),
                    assets.hasCustomFont() ? "CJK OK" : "ASCII Fallback");
        // B1：只預覽跳字與分數彈跳外觀，不改實際分數（放在最上面，面板高度有限時不用捲動就點得到）
        ImGui::Text("Score popup preview:");
        ImGui::SameLine();
        if (ImGui::Button("Test +450")) uiState.testScorePopupDelta = 450;
        ImGui::SameLine();
        if (ImGui::Button("Test -500")) uiState.testScorePopupDelta = -500;
        ImGui::Separator();

        if (!cfg.stages.empty()) {
            if (uiState.selectedStageIdx >= static_cast<int>(cfg.stages.size())) {
                uiState.selectedStageIdx = 0;
            }
            if (ImGui::SliderInt("Stage (1-4)", &uiState.selectedStageIdx, 0, static_cast<int>(cfg.stages.size()) - 1)) {
                outStageChanged = true;
            }
            const auto& st = cfg.stages[uiState.selectedStageIdx];
            ImGui::Text("Segment #%d (%.0f%%) | Curvature: %.2f | Limit: %.0f km/h",
                        uiState.trackSample.segmentIndex + 1,
                        uiState.trackSample.localRatio * 100.0f,
                        uiState.trackSample.curvature,
                        st.speedLimitKmh);
        }

        // Drift charge progress bar
        const float driftRatio = std::clamp(car.driftTimer / std::max(0.1f, cfg.physics.drift.tier3PinkSec), 0.0f, 1.0f);
        const char* tierLabel = "Drift Charge: None";
        if (car.driftTier == sim::DriftTier::Pink) tierLabel = "Drift Charge: ULTRA PINK!";
        else if (car.driftTier == sim::DriftTier::Orange) tierLabel = "Drift Charge: SUPER ORANGE";
        else if (car.driftTier == sim::DriftTier::Blue) tierLabel = "Drift Charge: MINI BLUE";
        ImGui::ProgressBar(driftRatio, ImVec2(-1.0f, 18.0f), tierLabel);

        ImGui::Checkbox("Show Hitbox & Anchor Overlay", &uiState.showDebugBounds);
        ImGui::Checkbox("Show Roadside Parallax Props", &uiState.enableRoadProps);
        ImGui::Checkbox("Show Transition Portrait", &uiState.showPortraitCard);
        ImGui::SliderFloat("Manual Curve Bias", &uiState.manualCurveBias, -1.0f, 1.0f);
        ImGui::Separator();
        ImGui::Text("Background images (effective = config AND checkbox)");
        ImGui::BeginDisabled(!cfg.background.enableSkyImage);
        ImGui::Checkbox("Use Sky Image", &uiState.useSkyImage);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!cfg.background.enableGroundImage);
        ImGui::Checkbox("Use Ground Image", &uiState.useGroundImage);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!cfg.background.enableMenuImage);
        ImGui::Checkbox("Use Menu Image", &uiState.useMenuImage);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!cfg.background.enableSkyline);
        ImGui::Checkbox("Use Skyline (程序繪製)", &uiState.useSkyline);
        ImGui::EndDisabled();
        ImGui::Separator();

        ImGui::Text("Live Physics Tuning (Save -> game_config.json)");
        ImGui::SliderFloat("Lane Damping", &cfg.physics.laneSwitchDamping, 4.0f, 20.0f);
        ImGui::SliderFloat("Centrifugal", &cfg.physics.centrifugalFactor, 0.0f, 1.2f);
        ImGui::SliderFloat("Max Body Roll", &cfg.physics.maxBodyRollDeg, 4.0f, 20.0f);
        ImGui::SliderFloat("Accel Rate", &cfg.physics.accelRate, 20.0f, 80.0f);

        ImGui::Text("Car: %.1f km/h | Dist: %.0fm | Score: %d | Graze: %d",
                    car.speedKmh, car.distanceM, car.score, car.grazeCount);

        if (ImGui::Button("Reload Textures")) {
            assets.reloadAllTextures();
            uiState.statusMsg = "Reloaded all cached textures from disk.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Save Physics to JSON")) {
            std::string err;
            if (loader.savePhysicsToDisk(cfg.physics, err)) {
                uiState.statusMsg = "Saved physics to game_config.json!";
            } else {
                uiState.statusMsg = "Save failed: " + err;
            }
        }

        if (!uiState.statusMsg.empty()) {
            ImGui::TextWrapped("%s", uiState.statusMsg.c_str());
        }
    }
    ImGui::End();
}

} // namespace gta::ui
