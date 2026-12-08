#include "config/ConfigLoader.hpp"
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace gta::config {

using json = nlohmann::json;

namespace {

std::vector<CutsceneDialogueLine> parseDialogues(const json& arr) {
    std::vector<CutsceneDialogueLine> out;
    if (!arr.is_array()) return out;
    for (const auto& d : arr) {
        if (!d.is_object()) continue;
        CutsceneDialogueLine line;
        line.speaker     = d.value("speaker", "");
        line.bubbleStyle = d.value("bubble_style", "normal");
        line.text        = d.value("text", "");
        line.delaySec    = d.value("delay_sec", 0.20f);
        line.xNorm       = d.value("x", 0.50f);
        line.yNorm       = d.value("y", 0.78f);
        out.push_back(std::move(line));
    }
    return out;
}

std::vector<CutsceneSfxCue> parseSfxCues(const json& arr) {
    std::vector<CutsceneSfxCue> out;
    if (!arr.is_array()) return out;
    for (const auto& s : arr) {
        if (!s.is_object()) continue;
        CutsceneSfxCue cue;
        cue.text      = s.value("text", "");
        cue.imagePath = s.value("image", "");
        cue.style     = s.value("style", "menacing");
        cue.delaySec  = s.value("delay_sec", 0.15f);
        cue.xNorm     = s.value("x", 0.75f);
        cue.yNorm     = s.value("y", 0.25f);
        cue.angleDeg  = s.value("angle_deg", -18.0f);
        out.push_back(std::move(cue));
    }
    return out;
}

SpriteSpec parseSprite(const json& j) {
    SpriteSpec s;
    s.path   = j.value("path", "");
    s.frameW = j.value("frame_w", 128);
    s.frameH = j.value("frame_h", 128);
    if (j.contains("states") && j["states"].is_object()) {
        for (auto it = j["states"].begin(); it != j["states"].end(); ++it) {
            if (it.value().is_number_integer()) {
                s.states[it.key()] = it.value().get<int>();
            }
        }
    }
    return s;
}

ObstacleDef parseObstacle(const json& j, bool isHard) {
    ObstacleDef o;
    o.id           = j.value("id", "");
    o.name         = j.value("name", o.id);
    o.isHard       = isHard;
    o.speedLossPct = j.value("speed_loss_pct", 0.20f);
    o.bounty       = j.value("bounty", 500);
    o.hpDamage     = j.value("hp_damage", 1);
    o.colorHex     = j.value("color", "#ff8833");
    o.visual.worldWidthLanes = j.value("world_width_lanes", isHard ? 0.85f : 0.36f);
    o.visual.hitboxHalfLane  = j.value("hitbox_half_lane", isHard ? 0.42f : 0.22f);
    if (j.contains("sprite") && j["sprite"].is_object()) {
        o.visual.sprite = parseSprite(j["sprite"]);
    }
    return o;
}

} // namespace

ConfigLoader::ConfigLoader(std::filesystem::path configPath)
    : path_(std::move(configPath)) {}

std::string ConfigLoader::readRawText() const {
    std::ifstream ifs(path_, std::ios::binary);
    if (!ifs) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

bool ConfigLoader::load(GameConfig& outConfig, std::string& outError) {
    try {
        std::ifstream ifs(path_);
        if (!ifs.is_open()) {
            outError = "Cannot open config file: " + path_.string();
            return false;
        }
        json root;
        ifs >> root;

        GameConfig cfg;
        if (root.contains("project")) {
            const auto& p = root["project"];
            cfg.title   = p.value("title", cfg.title);
            cfg.version = p.value("version", cfg.version);
            if (p.contains("viewport")) {
                const auto& v = p["viewport"];
                cfg.viewport.width  = v.value("width", 1280);
                cfg.viewport.height = v.value("height", 720);
                cfg.viewport.fps    = v.value("fps", 60);
                cfg.viewport.lanes  = v.value("lanes", 4);
            }
            if (p.contains("font")) {
                const auto& f = p["font"];
                cfg.font.primaryTtf = f.value("primary_ttf", cfg.font.primaryTtf);
                cfg.font.baseSize   = f.value("base_size", 32);
            }
        }

        if (root.contains("physics")) {
            const auto& ph = root["physics"];
            cfg.physics.minCruiseSpeedKmh = ph.value("min_cruise_speed_kmh", 18.0f);
            cfg.physics.maxSpeedKmh       = ph.value("max_speed_kmh", 110.0f);
            cfg.physics.accelRate         = ph.value("accel_rate", 42.0f);
            cfg.physics.brakeRate         = ph.value("brake_rate", 75.0f);
            cfg.physics.naturalDrag       = ph.value("natural_drag", 6.5f);
            cfg.physics.laneSwitchDamping = ph.value("lane_switch_damping", 11.5f);
            cfg.physics.maxBodyRollDeg    = ph.value("max_body_roll_deg", 12.0f);
            cfg.physics.centrifugalFactor = ph.value("centrifugal_factor", 0.45f);
            if (ph.contains("drift")) {
                const auto& d = ph["drift"];
                cfg.physics.drift.speedRetention = d.value("speed_retention", 0.88f);
                cfg.physics.drift.tier1BlueSec   = d.value("tier1_blue_sec", 0.40f);
                cfg.physics.drift.tier1BoostKmh  = d.value("tier1_boost_kmh", 18.0f);
                cfg.physics.drift.tier2OrangeSec = d.value("tier2_orange_sec", 0.90f);
                cfg.physics.drift.tier2BoostKmh  = d.value("tier2_boost_kmh", 28.0f);
                cfg.physics.drift.tier3PinkSec   = d.value("tier3_pink_sec", 1.40f);
                cfg.physics.drift.tier3BoostKmh  = d.value("tier3_boost_kmh", 40.0f);
            }
        }

        if (root.contains("player_visual")) {
            const auto& pv = root["player_visual"];
            cfg.playerVisual.worldWidthLanes = pv.value("world_width_lanes", 0.88f);
            cfg.playerVisual.hitboxHalfLane  = pv.value("hitbox_half_lane", 0.28f);
            if (pv.contains("sprite")) {
                cfg.playerVisual.sprite = parseSprite(pv["sprite"]);
            }
        }

        if (root.contains("roadside_props") && root["roadside_props"].is_object()) {
            for (auto it = root["roadside_props"].begin(); it != root["roadside_props"].end(); ++it) {
                RoadsidePropDef prop;
                prop.themeId = it.key();
                const auto& pj = it.value();
                prop.spacingM              = pj.value("spacing_m", 14.0f);
                prop.sideLaneOffset        = pj.value("side_lane_offset", 2.45f);
                prop.visual.worldWidthLanes = pj.value("world_width_lanes", 0.85f);
                prop.visual.hitboxHalfLane  = 0.0f;
                if (pj.contains("sprite")) {
                    prop.visual.sprite = parseSprite(pj["sprite"]);
                }
                cfg.roadsideProps[prop.themeId] = std::move(prop);
            }
        }

        // 遠景剪影層：theme → 由 far 到 near 的層列表（順序即繪製順序）
        if (root.contains("skyline") && root["skyline"].is_object()) {
            for (auto it = root["skyline"].begin(); it != root["skyline"].end(); ++it) {
                std::vector<SkylineLayer> layers;
                if (!it.value().is_array()) continue;
                for (const auto& lj : it.value()) {
                    SkylineLayer L;
                    L.name         = lj.value("name", "");
                    L.scrollPxPerM = lj.value("scroll_px_per_m", 0.30f);
                    L.curveGain    = lj.value("curve_gain", 0.35f);
                    L.height       = lj.value("height", 0.20f);
                    L.hex          = lj.value("color", "");
                    if (lj.contains("points") && lj["points"].is_array()) {
                        for (const auto& p : lj["points"]) {
                            if (!p.is_array() || p.size() < 2) continue;
                            L.points.push_back(SkylinePoint{p[0].get<float>(), p[1].get<float>()});
                        }
                    }
                    // 沒顏色或沒輪廓的層直接丟掉，避免畫出全黑長方塊
                    if (!L.hex.empty() && L.points.size() >= 2) layers.push_back(std::move(L));
                }
                if (!layers.empty()) cfg.skylines[it.key()] = std::move(layers);
            }
        }

        if (root.contains("obstacles")) {
            const auto& obs = root["obstacles"];
            if (obs.contains("soft") && obs["soft"].is_array()) {
                for (const auto& item : obs["soft"]) {
                    cfg.softObstacles.push_back(parseObstacle(item, false));
                }
            }
            if (obs.contains("hard") && obs["hard"].is_array()) {
                for (const auto& item : obs["hard"]) {
                    cfg.hardObstacles.push_back(parseObstacle(item, true));
                }
            }
        }

        if (root.contains("background") && root["background"].is_object()) {
            const auto& b = root["background"];
            cfg.background.menuImage         = b.value("menu_image", "");
            cfg.background.enableSkyImage    = b.value("enable_sky_image", true);
            cfg.background.enableGroundImage = b.value("enable_ground_image", true);
            cfg.background.enableMenuImage   = b.value("enable_menu_image", true);
            cfg.background.enableSkyline     = b.value("enable_skyline", true);
        }

        if (root.contains("stages") && root["stages"].is_array()) {
            for (const auto& st : root["stages"]) {
                StageDef s;
                s.id               = st.value("id", "");
                s.order            = st.value("order", 1);
                s.name             = st.value("name", s.id);
                s.vehicleTheme     = st.value("vehicle_theme", "");
                s.durationSec      = st.value("duration_sec", 40.0f);
                s.targetDistanceM  = st.value("target_distance_m", 450.0f);
                s.speedLimitKmh    = st.value("speed_limit_kmh", 30.0f);
                s.curveIntensity   = st.value("curve_intensity", 0.0f);
                s.visibilityFog    = st.value("visibility_fog", 0.0f);
                s.skyTopHex        = st.value("sky_top", "#162447");
                s.skyBotHex        = st.value("sky_bot", "#2d4f8e");
                s.roadHex          = st.value("road_color", "#2f343f");
                s.sideTheme        = st.value("side_theme", "palms");
                s.skyImage          = st.value("sky_image", "");
                s.groundImage       = st.value("ground_image", "");
                s.cardThumbImage    = st.value("card_thumb_image", "");
                s.skyScrollRate     = st.value("sky_scroll_rate", 0.02f);
                s.skyParallaxFactor = st.value("sky_parallax_factor", 0.25f);
                if (st.contains("sky_bands") && st["sky_bands"].is_array()) {
                    for (const auto& b : st["sky_bands"]) {
                        SkyBand band;
                        band.y   = b.value("y", 0.0f);
                        band.hex = b.value("color", "");
                        if (!band.hex.empty()) s.skyBands.push_back(band);
                    }
                }
                s.spawnIntervalSec = st.value("spawn_interval_sec", 1.25f);
                s.bulletRate       = st.value("bullet_rate", 0.45f);
                if (st.contains("track_segments") && st["track_segments"].is_array()) {
                    for (const auto& seg : st["track_segments"]) {
                        s.trackSegments.push_back(StageSegmentDef{
                            seg.value("length_m", 120.0f),
                            seg.value("curvature", 0.0f)
                        });
                    }
                }
                if (st.contains("transition_tip")) {
                    const auto& t = st["transition_tip"];
                    s.tip.speaker      = t.value("speaker", "");
                    s.tip.portraitPath = t.value("portrait", "");
                    s.tip.headline     = t.value("headline", "");
                    s.tip.memeText     = t.value("meme_text", "");
                }
                s.standbySec       = std::max(0.5f, st.value("standby_sec", 3.0f));
                s.standbyMemeImage = st.value("standby_meme_image", "");
                if (st.contains("pursuer") && st["pursuer"].is_object()) {
                    const auto& pr = st["pursuer"];
                    s.pursuer.name         = pr.value("name", "");
                    s.pursuer.role         = pr.value("role", "");
                    s.pursuer.portraitPath = pr.value("portrait", "");
                    s.pursuer.tagline      = pr.value("tagline", "");
                } else {
                    s.pursuer.name         = s.tip.speaker;
                    s.pursuer.portraitPath = s.tip.portraitPath;
                }
                if (st.contains("boss") && st["boss"].is_object()) {
                    const auto& bs = st["boss"];
                    s.boss.name              = bs.value("name", "");
                    s.boss.title             = bs.value("title", "");
                    s.boss.spritePath        = bs.value("sprite", "");
                    s.boss.silhouetteInIntro = bs.value("silhouette_in_intro", true);
                    s.boss.threatText        = bs.value("threat_text", "");
                }
                cfg.stages.push_back(std::move(s));
            }
        }

        const auto cutscenesPath = path_.parent_path() / "cutscenes.json";
        if (std::filesystem::exists(cutscenesPath)) {
            std::string csErr;
            loadCutscenesFromFile(cutscenesPath, cfg.cutscenes, csErr);
        }

        outConfig = std::move(cfg);
        std::error_code ec;
        lastWriteTime_ = std::filesystem::last_write_time(path_, ec);
        hasWriteTime_  = !ec;
        outError.clear();
        return true;
    } catch (const std::exception& e) {
        outError = std::string("JSON parse error: ") + e.what();
        return false;
    }
}

bool ConfigLoader::pollHotReload(GameConfig& outConfig, std::string& outError) {
    std::error_code ec;
    const auto current = std::filesystem::last_write_time(path_, ec);
    if (ec) return false;
    if (!hasWriteTime_ || current != lastWriteTime_) {
        return load(outConfig, outError);
    }
    return false;
}

bool ConfigLoader::savePhysicsToDisk(const PhysicsConfig& physics, std::string& outError) {
    try {
        std::ifstream ifs(path_);
        if (!ifs.is_open()) {
            outError = "Cannot read config for update: " + path_.string();
            return false;
        }
        json root;
        ifs >> root;
        ifs.close();

        auto& ph = root["physics"];
        ph["min_cruise_speed_kmh"] = physics.minCruiseSpeedKmh;
        ph["max_speed_kmh"]        = physics.maxSpeedKmh;
        ph["accel_rate"]           = physics.accelRate;
        ph["brake_rate"]           = physics.brakeRate;
        ph["natural_drag"]         = physics.naturalDrag;
        ph["lane_switch_damping"]  = physics.laneSwitchDamping;
        ph["max_body_roll_deg"]    = physics.maxBodyRollDeg;
        ph["centrifugal_factor"]   = physics.centrifugalFactor;
        ph["drift"]["speed_retention"]  = physics.drift.speedRetention;
        ph["drift"]["tier1_blue_sec"]   = physics.drift.tier1BlueSec;
        ph["drift"]["tier1_boost_kmh"]  = physics.drift.tier1BoostKmh;
        ph["drift"]["tier2_orange_sec"] = physics.drift.tier2OrangeSec;
        ph["drift"]["tier2_boost_kmh"]  = physics.drift.tier2BoostKmh;
        ph["drift"]["tier3_pink_sec"]   = physics.drift.tier3PinkSec;
        ph["drift"]["tier3_boost_kmh"]  = physics.drift.tier3BoostKmh;

        std::ofstream ofs(path_);
        if (!ofs.is_open()) {
            outError = "Cannot write config file: " + path_.string();
            return false;
        }
        ofs << root.dump(2) << "\n";
        ofs.close();

        std::error_code ec;
        lastWriteTime_ = std::filesystem::last_write_time(path_, ec);
        hasWriteTime_  = !ec;
        outError.clear();
        return true;
    } catch (const std::exception& e) {
        outError = std::string("JSON save error: ") + e.what();
        return false;
    }
}

bool ConfigLoader::parseCutscenesJson(
    const std::string& jsonText,
    std::unordered_map<std::string, CutsceneSequenceDef>& outCutscenes,
    std::string& outError) {
    try {
        const json root = json::parse(jsonText);
        std::unordered_map<std::string, CutsceneSequenceDef> parsed;
        if (!root.contains("sequences") || !root["sequences"].is_object()) {
            outError = "cutscenes JSON missing 'sequences' object";
            return false;
        }
        for (auto it = root["sequences"].begin(); it != root["sequences"].end(); ++it) {
            if (!it.value().is_object()) continue;
            CutsceneSequenceDef seq;
            seq.id    = it.key();
            seq.title = it.value().value("title", seq.id);
            if (it.value().contains("nodes") && it.value()["nodes"].is_array()) {
                for (const auto& nj : it.value()["nodes"]) {
                    if (!nj.is_object()) continue;
                    CutsceneNodeDef node;
                    node.id          = nj.value("id", "");
                    node.kind        = nj.value("kind", "comic_4panel");
                    node.durationSec = std::max(0.2f, nj.value("duration_sec", 4.0f));
                    node.bgTheme     = nj.value("bg_theme", "dark");
                    node.bgmPath     = nj.value("bgm", "");
                    node.onEnterSfx  = nj.value("on_enter_sfx", "");
                    node.zoomStart   = nj.value("zoom_start", 1.0f);
                    node.zoomEnd     = nj.value("zoom_end", 1.08f);
                    node.shakeAmp    = nj.value("shake_amp", 0.0f);
                    node.speedLines  = nj.value("speed_lines", false);
                    node.colorShift  = nj.value("color_shift", "none");

                    if (nj.contains("panels") && nj["panels"].is_array()) {
                        for (const auto& pj : nj["panels"]) {
                            if (!pj.is_object()) continue;
                            CutscenePanelDef pnl;
                            pnl.imagePath = pj.value("image", "");
                            pnl.xNorm     = pj.value("x", 0.0f);
                            pnl.yNorm     = pj.value("y", 0.0f);
                            pnl.wNorm     = pj.value("w", 0.5f);
                            pnl.hNorm     = pj.value("h", 0.5f);
                            pnl.enterSec  = std::max(0.0f, pj.value("enter_sec", 0.0f));
                            pnl.enterFx   = pj.value("enter_fx", "slide");
                            if (pj.contains("dialogues")) pnl.dialogues = parseDialogues(pj["dialogues"]);
                            if (pj.contains("sfx_cues"))  pnl.sfxCues   = parseSfxCues(pj["sfx_cues"]);
                            node.panels.push_back(std::move(pnl));
                        }
                    }
                    if (nj.contains("cg_layers") && nj["cg_layers"].is_array()) {
                        for (const auto& lj : nj["cg_layers"]) {
                            if (!lj.is_object()) continue;
                            CutsceneLayerDef layer;
                            layer.imagePath = lj.value("image", "");
                            layer.parallax  = lj.value("parallax", 0.0f);
                            layer.startX    = lj.value("start_x", 0.0f);
                            layer.endX      = lj.value("end_x", 0.0f);
                            node.cgLayers.push_back(std::move(layer));
                        }
                    }
                    if (nj.contains("dialogues")) node.dialogues = parseDialogues(nj["dialogues"]);
                    if (nj.contains("sfx_cues"))  node.sfxCues   = parseSfxCues(nj["sfx_cues"]);
                    seq.nodes.push_back(std::move(node));
                }
            }
            parsed[seq.id] = std::move(seq);
        }
        outCutscenes = std::move(parsed);
        outError.clear();
        return true;
    } catch (const std::exception& e) {
        outError = std::string("Cutscenes JSON parse error: ") + e.what();
        return false;
    }
}

bool ConfigLoader::loadCutscenesFromFile(
    const std::filesystem::path& path,
    std::unordered_map<std::string, CutsceneSequenceDef>& outCutscenes,
    std::string& outError) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        outError = "Cannot open cutscenes file: " + path.string();
        return false;
    }
    std::stringstream ss;
    ss << ifs.rdbuf();
    return parseCutscenesJson(ss.str(), outCutscenes, outError);
}

} // namespace gta::config
