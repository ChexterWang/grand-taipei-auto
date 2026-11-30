#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace gta::config {

struct ViewportConfig {
    int width  = 1280;
    int height = 720;
    int fps    = 60;
    int lanes  = 4;
};

struct FontConfig {
    std::string primaryTtf = "assets/fonts/NotoSansTC-Bold.ttf";
    int baseSize           = 32;
};

struct DriftConfig {
    float speedRetention = 0.88f;
    float tier1BlueSec   = 0.55f;
    float tier1BoostKmh  = 18.0f;
    float tier2OrangeSec = 1.25f;
    float tier2BoostKmh  = 28.0f;
    float tier3PinkSec   = 2.0f;
    float tier3BoostKmh  = 40.0f;
};

struct PhysicsConfig {
    float minCruiseSpeedKmh = 18.0f;
    float maxSpeedKmh       = 110.0f;
    float accelRate         = 42.0f;
    float brakeRate         = 75.0f;
    float naturalDrag       = 6.5f;
    float laneSwitchDamping = 11.5f;
    float maxBodyRollDeg    = 12.0f;
    float centrifugalFactor = 0.45f;
    DriftConfig drift;
};

struct SpriteSpec {
    std::string path;
    int frameW = 128;
    int frameH = 128;
    std::unordered_map<std::string, int> states;

    int frameIndexFor(const std::string& stateName) const {
        const auto it = states.find(stateName);
        return it != states.end() ? it->second : 0;
    }
};

struct VisualEntitySpec {
    float worldWidthLanes = 0.5f;
    float hitboxHalfLane  = 0.3f;
    SpriteSpec sprite;
};

struct RoadsidePropDef {
    std::string themeId;
    float spacingM       = 14.0f;
    float sideLaneOffset = 2.45f;
    VisualEntitySpec visual;
};

struct ObstacleDef {
    std::string id;
    std::string name;
    bool isHard          = false;
    float speedLossPct   = 0.20f;
    int bounty           = 500;
    int hpDamage         = 1;
    std::string colorHex = "#ff8833";
    VisualEntitySpec visual;
};

struct StageSegmentDef {
    float lengthM   = 120.0f;
    float curvature = 0.0f;
};

struct TransitionTip {
    std::string speaker;
    std::string portraitPath;
    std::string headline;
    std::string memeText;
};

/// 天空色帶的一段：y = 該段「頂端」在天空高度中的比例（0..1，需遞增），
/// 段底由下一段的 y 決定，最後一段延伸到地平線。
/// 用色帶取代平滑漸層/圖檔，才能做出「極小色版＋階梯色帶」的質感（見 docs/MISTRIA_STYLE_GUIDE.md）。
struct SkyBand {
    float       y = 0.0f;
    std::string hex;
};

struct BackgroundConfig {
    std::string menuImage;                 // "assets/backgrounds/menu_bg.png"（空字串 = 不用）
    bool enableSkyImage    = true;
    bool enableGroundImage = true;
    bool enableMenuImage   = true;
};

struct StageDef {
    std::string id;
    int order               = 1;
    std::string name;
    std::string vehicleTheme;
    float durationSec       = 40.0f;
    float targetDistanceM   = 450.0f;
    float speedLimitKmh     = 30.0f;
    float curveIntensity    = 0.0f;
    float visibilityFog     = 0.0f;
    std::string skyTopHex   = "#162447";
    std::string skyBotHex   = "#2d4f8e";
    // 階梯色帶天空（非空 → 優先於 sky_image 圖檔與 sky_top/sky_bot 兩色漸層）
    std::vector<SkyBand> skyBands;
    std::string roadHex     = "#2f343f";
    std::string sideTheme   = "palms";
    // 背景圖檔（全部預設空字串 = 走原程式繪製路徑）
    std::string skyImage;                  // "assets/backgrounds/sky_stage_1.png"
    std::string groundImage;               // "assets/backgrounds/ground_stage_1.png"
    std::string cardThumbImage;            // "assets/backgrounds/thumb_stage_1.png"
    float       skyScrollRate     = 0.02f; // 螢幕 px / 公尺
    float       skyParallaxFactor = 0.25f;
    float spawnIntervalSec  = 1.25f;
    float bulletRate        = 0.45f;
    std::vector<StageSegmentDef> trackSegments;
    TransitionTip tip;
};

struct GameConfig {
    std::string title   = "Grand Taipei Auto: 台大交通大亂鬥";
    std::string version = "0.3.0-m1";
    ViewportConfig viewport;
    FontConfig font;
    PhysicsConfig physics;
    BackgroundConfig background;
    VisualEntitySpec playerVisual;
    std::unordered_map<std::string, RoadsidePropDef> roadsideProps;
    std::vector<ObstacleDef> softObstacles;
    std::vector<ObstacleDef> hardObstacles;
    std::vector<StageDef> stages;

    const ObstacleDef* findObstacle(const std::string& id) const {
        for (const auto& o : softObstacles) if (o.id == id) return &o;
        for (const auto& o : hardObstacles) if (o.id == id) return &o;
        return nullptr;
    }

    const RoadsidePropDef* findRoadsideProp(const std::string& theme) const {
        const auto it = roadsideProps.find(theme);
        if (it != roadsideProps.end()) return &it->second;
        const auto fallback = roadsideProps.find("palms");
        return fallback != roadsideProps.end() ? &fallback->second : nullptr;
    }
};

} // namespace gta::config
