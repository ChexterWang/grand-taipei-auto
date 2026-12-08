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
    float tier1BlueSec   = 0.40f;
    float tier1BoostKmh  = 18.0f;
    float tier2OrangeSec = 0.90f;
    float tier2BoostKmh  = 28.0f;
    float tier3PinkSec   = 1.40f;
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

struct PursuerSpec {
    std::string name;
    std::string role;
    std::string portraitPath;
    std::string tagline;
};

struct BossSpec {
    std::string name;
    std::string title;
    std::string spritePath;
    bool silhouetteInIntro = true;
    std::string threatText;
};

struct CutsceneDialogueLine {
    std::string speaker;
    std::string bubbleStyle = "normal"; // "normal" | "jagged" | "whisper"
    std::string text;
    float delaySec = 0.20f;
    float xNorm    = 0.50f;
    float yNorm    = 0.78f;
};

struct CutsceneSfxCue {
    std::string text;       // e.g. "轟轟轟轟…" or "MENACING"
    std::string imagePath;  // optional pre-rendered transparent PNG
    std::string style = "menacing"; // "menacing" | "rumble" | "impact"
    float delaySec = 0.15f;
    float xNorm    = 0.75f;
    float yNorm    = 0.25f;
    float angleDeg = -18.0f;
};

struct CutscenePanelDef {
    std::string imagePath;
    float xNorm    = 0.0f;
    float yNorm    = 0.0f;
    float wNorm    = 0.5f;
    float hNorm    = 0.5f;
    float enterSec = 0.0f;
    std::string enterFx = "slide"; // "slide" | "pop" | "fade" | "cut"
    std::vector<CutsceneDialogueLine> dialogues;
    std::vector<CutsceneSfxCue> sfxCues;
};

struct CutsceneLayerDef {
    std::string imagePath;
    float parallax = 0.0f;
    float startX   = 0.0f;
    float endX     = 0.0f;
};

struct CutsceneNodeDef {
    std::string id;
    std::string kind = "comic_4panel"; // "comic_4panel" | "full_cg"
    float durationSec = 4.0f;
    std::string bgTheme = "dark";      // "white" | "dark"
    std::string bgmPath;
    std::string onEnterSfx;
    // comic_4panel fields
    std::vector<CutscenePanelDef> panels;
    // full_cg fields
    std::vector<CutsceneLayerDef> cgLayers;
    float zoomStart    = 1.0f;
    float zoomEnd      = 1.08f;
    float shakeAmp     = 0.0f;
    bool speedLines    = false;
    std::string colorShift = "none"; // "none" | "warm" | "jojo_purple" | "siren_redblue"
    std::vector<CutsceneDialogueLine> dialogues;
    std::vector<CutsceneSfxCue> sfxCues;
};

struct CutsceneSequenceDef {
    std::string id;
    std::string title;
    std::vector<CutsceneNodeDef> nodes;
};

/// 天空色帶的一段：y = 該段「頂端」在天空高度中的比例（0..1，需遞增），
/// 段底由下一段的 y 決定，最後一段延伸到地平線。
/// 用色帶取代平滑漸層/圖檔，才能做出「極小色版＋階梯色帶」的質感（見 docs/MISTRIA_STYLE_GUIDE.md）。
struct SkyBand {
    float       y = 0.0f;
    std::string hex;
};

/// 遠景輪廓的一個點。x = tile 內正規化位置（0..1），h = 層內高度（0..1，乘上該層 height 預算）。
/// 首尾兩點的 h 必須相同，否則 tile 接縫處會出現台階。
struct SkylinePoint {
    float x = 0.0f;
    float h = 0.0f;
};

/// 一層遠景剪影（單色平塗、無描邊）。多層由 far → near 依序繪製。
/// 與「路旁物件」（RoadsidePropDef，隨透視縮放）不同層：遠景永遠在地平線以上。
struct SkylineLayer {
    std::string name;
    float scrollPxPerM = 0.30f;   // 絕對捲動速度（螢幕 px / 公尺）；far < mid < near
    float curveGain    = 0.35f;   // 道路曲線造成水平位移的權重（far 小、near 大）
    float height       = 0.20f;   // 該層最大高度佔天空高度的比例（高度預算）
    std::string hex;
    std::vector<SkylinePoint> points;
};

struct BackgroundConfig {
    std::string menuImage;                 // "assets/backgrounds/menu_bg.png"（空字串 = 不用）
    bool enableSkyImage    = true;
    bool enableGroundImage = true;
    bool enableMenuImage   = true;
    bool enableSkyline     = true;         // 遠景剪影層（false = 退回只有色帶天空）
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
    float standbySec = 3.0f;
    std::string standbyMemeImage;
    PursuerSpec pursuer;
    BossSpec boss;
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
    // 遠景剪影層，以 side_theme 為 key（palms / neon_city / mountain_forest / desert_storm）
    std::unordered_map<std::string, std::vector<SkylineLayer>> skylines;
    std::vector<ObstacleDef> softObstacles;
    std::vector<ObstacleDef> hardObstacles;
    std::vector<StageDef> stages;
    std::unordered_map<std::string, CutsceneSequenceDef> cutscenes;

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

    /// 找不到該主題時回傳空 vector（呼叫端因此不畫遠景，不會退回其他主題）。
    const std::vector<SkylineLayer>* findSkyline(const std::string& theme) const {
        const auto it = skylines.find(theme);
        return it != skylines.end() ? &it->second : nullptr;
    }

    const CutsceneSequenceDef* findCutscene(const std::string& id) const {
        const auto it = cutscenes.find(id);
        return it != cutscenes.end() ? &it->second : nullptr;
    }
};

} // namespace gta::config
