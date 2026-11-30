#ifdef USE_DOCTEST
  #define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
  #include <doctest/doctest.h>
  // doctest 禁止在 CHECK 內直接使用 && / ||（static_assert "Expression Too Complex"）。
  // 整個運算式加括號後視為單一 bool 運算元，行為不變且可保留 `CHECK(a && b == c)` 寫法。
  #undef CHECK
  #define CHECK(...) DOCTEST_CHECK((__VA_ARGS__))
#else
  #include <cmath>
  #include <iostream>
  #include <stdexcept>
  #define CHECK(expr) do { if (!(expr)) { throw std::runtime_error("CHECK failed: " #expr); } } while (0)
#endif

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#include "config/ConfigLoader.hpp"
#include "render/BackgroundLayout.hpp"
#include "core/Easing.hpp"
#include "core/FixedTimestep.hpp"
#include "core/Utf8Codepoints.hpp"
#include "sim/CarPhysics.hpp"
#include "sim/CollisionSystem.hpp"
#include "sim/MovementAI.hpp"
#include "sim/Projection.hpp"
#include "sim/PursuitSystem.hpp"
#include "sim/ScoringRules.hpp"
#include "sim/TrackSystem.hpp"
#include "sim/TutorialSystem.hpp"

namespace {

void testFixedTimestep() {
    gta::core::FixedTimestep ts(1.0 / 60.0, 0.05);
    CHECK(ts.accumulate(0.0167) == 1);
    CHECK(ts.accumulate(0.008) == 0);
    CHECK(ts.accumulate(0.010) == 1);
    CHECK(ts.accumulate(0.500) <= 3);
}

void testUtf8Codepoints() {
    gta::core::Utf8CodepointCollector c;
    c.addUtf8("臺大校園（椰林大道）30 km/h");
    const auto vec = c.toVector();
    CHECK(vec.size() > 100);
    bool foundTai = false;
    for (int cp : vec) if (cp == 0x81FA) foundTai = true;
    CHECK(foundTai);
}

void testProjectionAndCurve() {
    gta::sim::RoadGeometry geo;
    const auto nearPt = geo.project(0.0f, 1.15f, 0.8f);
    const auto farPt  = geo.project(0.0f, 40.0f, 0.8f);
    CHECK(nearPt.screenY > farPt.screenY);
    CHECK(farPt.screenX > nearPt.screenX);
}

void testCarPhysicsDriftAndHitstop() {
    gta::config::PhysicsConfig cfg;
    gta::sim::CarState car;
    car.speedKmh = 60.0f;

    gta::sim::CarInput driftIn{1.0f, true, false, true};
    for (int i = 0; i < 126; ++i) {
        gta::sim::stepCarPhysics(car, driftIn, cfg, 0.5f, 1.0f / 60.0f);
    }
    CHECK(car.driftTier == gta::sim::DriftTier::Pink);

    gta::sim::CarInput releaseIn{0.0f, true, false, false};
    const auto res = gta::sim::stepCarPhysics(car, releaseIn, cfg, 0.0f, 1.0f / 60.0f);
    CHECK(res.releasedBoost == gta::sim::DriftTier::Pink);
}

void testSegmentedTrackSmoothTransition() {
    gta::sim::TrackSystem track;
    track.setSegments({{100.0f, 0.0f}, {100.0f, 1.0f}});
    CHECK(std::abs(track.sampleAt(50.0f).curvature) < 0.01f);
    CHECK(std::abs(track.sampleAt(150.0f).curvature - 1.0f) < 0.01f);
}

void testIndependentHitboxGrazeAndCatAI() {
    const auto busHit = gta::sim::evaluateObstacleContact({0.0f, 0.28f, 0.65f, 0.48f, 1.4f, 0.36f, false});
    CHECK(busHit == gta::sim::ContactOutcome::Hit);
    const auto catGraze = gta::sim::evaluateObstacleContact({0.0f, 0.28f, 0.65f, 0.22f, 1.4f, 0.36f, false});
    CHECK(catGraze == gta::sim::ContactOutcome::Graze);
    CHECK(gta::sim::updateThreeStateCatAI("calm", 12.0f, false) == "shock");
    CHECK(gta::sim::updateThreeStateCatAI("shock", 1.5f, true) == "hit");
}

void testDynamicObstacleMovementAI() {
    gta::sim::ObstacleMotionState bike{};
    bike.pattern   = gta::sim::MotionPattern::BikeWeave;
    bike.laneX     = -0.5f;
    bike.baseLaneX = -0.5f;
    bike.zRel      = 22.0f;
    bike.speedZ    = 5.0f;
    gta::sim::stepObstacleMotion(bike, 0.3f, 0.5f, "idle", 0.2f);
    CHECK(bike.swerveTriggered);
    CHECK(bike.laneX > -0.5f);

    gta::sim::ObstacleMotionState cat{};
    cat.pattern   = gta::sim::MotionPattern::CrossRoad;
    cat.laneX     = -1.0f;
    cat.lateralVx = 0.8f;
    gta::sim::stepObstacleMotion(cat, 0.2f, 0.0f, "calm", 0.5f);
    CHECK(cat.laneX > -0.7f);
}

void testThreePhasePursuitOvertakeAndIntercept() {
    gta::sim::PursuitState p{};
    gta::sim::addWantedHeat(p, 45.0f);
    CHECK(p.active);
    CHECK(p.phase == gta::sim::PursuitPhase::Chasing);

    // Close in into Overtaking (<= 8m)
    p.distanceBehindM = 5.0f;
    gta::sim::stepPursuit(p, 25.0f, 0.5f, 30.0f, false, 0.1f);
    CHECK(p.phase == gta::sim::PursuitPhase::Overtaking);

    // Close all the way to 0m -> enters Intercepting -> triggers caughtPlayer after ~0.85s
    p.distanceBehindM = 0.2f;
    bool sawIntercept = false;
    bool caught = false;
    for (int i = 0; i < 120; ++i) {
        const auto res = gta::sim::stepPursuit(p, 15.0f, 0.5f, 30.0f, false, 1.0f / 60.0f);
        if (p.phase == gta::sim::PursuitPhase::Intercepting) sawIntercept = true;
        if (res.caughtPlayer) { caught = true; break; }
    }
    CHECK(sawIntercept);
    CHECK(caught);

    // Push back with Megaphone -> returns to Chasing & can escape
    gta::sim::pushBackPolice(p, 38.0f);
    const auto esc = gta::sim::stepPursuit(p, 100.0f, 0.5f, 30.0f, false, 0.1f);
    CHECK(esc.escapedPursuit);
    CHECK(!p.active);
}

void testDualModeScoringAndOutcomes() {
    gta::sim::RunStats norm{};
    norm.mode = gta::sim::GameMode::Normal;
    const auto r1 = gta::sim::resolveSoftImpact(norm, true, 800);
    CHECK(r1.scoreDelta < 0);
    CHECK(norm.animalCasualties == 1);

    gta::sim::RunStats hpTest{};
    hpTest.hp = 1;
    hpTest.shield = 1;
    CHECK(gta::sim::resolveHardImpact(hpTest).shieldAbsorbed);
    CHECK(gta::sim::resolveHardImpact(hpTest).gameOver);

    CHECK(!gta::sim::outcomeHeadline(gta::sim::RunOutcome::Completed).empty());
    CHECK(!gta::sim::outcomeHeadline(gta::sim::RunOutcome::Caught).empty());
    CHECK(!gta::sim::outcomeHeadline(gta::sim::RunOutcome::Crashed).empty());
    CHECK(!gta::sim::outcomeHeadline(gta::sim::RunOutcome::Stalled).empty());
}

void testC1TrackContinuityAndOutRunLUT() {
    gta::sim::TrackSystem track;
    track.setSegments({{100.0f, 0.85f}, {120.0f, -0.95f}, {110.0f, 1.05f}, {90.0f, -0.80f}});
    const float boundaries[4] = {100.0f, 220.0f, 330.0f, 420.0f};
    for (float b : boundaries) {
        const float left  = track.sampleAt(b - 0.01f).curvature;
        const float right = track.sampleAt(b + 0.01f).curvature;
        CHECK(std::abs(left - right) < 0.01f);
    }
    gta::sim::RoadGeometry geo;
    const auto lut = geo.buildCurveLUT(track, 10.0f, 0.0f);
    CHECK(std::abs(lut.offsetAtP(1.0f)) < 0.001f);
    CHECK(std::abs(lut.offsetAtP(0.0f)) > 10.0f);
}

void testFourStepInteractiveTutorial() {
    gta::sim::TutorialState tut{};
    gta::sim::resetTutorial(tut);
    CHECK(tut.active && tut.step == gta::sim::TutorialStep::LaneSwitch);

    CHECK(!gta::sim::notifyTutorialSteer(tut, -1.0f));
    CHECK(gta::sim::notifyTutorialSteer(tut, 1.0f));
    CHECK(tut.step == gta::sim::TutorialStep::DriftBoost);

    CHECK(gta::sim::notifyTutorialDriftBoost(tut));
    CHECK(tut.step == gta::sim::TutorialStep::MegaphonePursuit);

    CHECK(gta::sim::notifyTutorialMegaphoneHitPolice(tut));
    CHECK(tut.step == gta::sim::TutorialStep::RedLightYield);

    CHECK(gta::sim::notifyTutorialRedLightYield(tut));
    CHECK(tut.step == gta::sim::TutorialStep::FreePractice);
}

bool nearf(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

void testBackgroundLayoutFromRoadGeometry() {
    const gta::sim::RoadGeometry g;                       // 1280x720, horizonY=215
    const auto L = gta::render::BackgroundLayout::from(g);
    CHECK(L.skyRect().w == 1280.0f && L.skyRect().h == 215.0f);
    CHECK(L.groundRect().y == 215.0f && L.groundRect().h == 505.0f);
    CHECK(L.menuRect().w == 1280.0f && L.menuRect().h == 720.0f);
}

void testCardThumbRect() {
    const auto L = gta::render::BackgroundLayout::from(gta::sim::RoadGeometry{});
    // 真實卡片：r = {56 + i*(278+18), 214, 278, 440}
    const auto t0 = L.cardThumbRect({56.0f, 214.0f, 278.0f, 440.0f});
    CHECK(t0.x == 70.0f && t0.y == 298.0f);
    CHECK(t0.w == 250.0f && t0.h == 140.0f);              // 278 - 28 = 250
    const auto t3 = L.cardThumbRect({56.0f + 3 * 296.0f, 214.0f, 278.0f, 440.0f});
    CHECK(t3.x == 958.0f);
}

void testSkyWindow() {
    const auto L = gta::render::BackgroundLayout::from(gta::sim::RoadGeometry{});
    // 2048x256 tile：s = 215/256，srcW = 1280/s ≈ 1524.09
    const auto a = L.skyWindow(2048.0f, 256.0f, 0.0f, 0.0f, 0.02f, 0.25f);
    CHECK(a.tiled);
    CHECK(nearf(a.src.x, 0.0f));
    CHECK(nearf(a.src.w, 1280.0f * 256.0f / 215.0f, 0.01f));
    CHECK(a.dst.w == 1280.0f && a.dst.h == 215.0f);
    // 負位移與超大距離都要 wrap 回 [0, texW)
    const auto b = L.skyWindow(2048.0f, 256.0f, 0.0f, -374.0f, 0.0f, 0.25f);
    CHECK(b.src.x >= 0.0f && b.src.x < 2048.0f);
    const auto c = L.skyWindow(2048.0f, 256.0f, 100000.0f, 0.0f, 0.02f, 0.25f);
    CHECK(c.src.x >= 0.0f && c.src.x < 2048.0f);
    // 1280x215 單張圖：不可捲動，整張貼滿
    const auto d = L.skyWindow(1280.0f, 215.0f, 5000.0f, 300.0f, 0.02f, 0.25f);
    CHECK(!d.tiled);
    CHECK(d.src.x == 0.0f && d.src.w == 1280.0f);
}

void testRoadStripGeometry() {
    const gta::sim::RoadGeometry g;
    const gta::sim::RoadCurveLUT zero{};                  // 全 0 → 直路
    const auto first = gta::render::roadStrip(g, zero, 0, 56);
    CHECK(first.yTop == 215.0f);
    CHECK(first.rwTop == 210.0f);
    CHECK(first.cxTop == 640.0f);
    const auto last = gta::render::roadStrip(g, zero, 55, 56);
    CHECK(nearf(last.yBot, 721.0f));                      // 720 + 1.0f 防縫隙
    CHECK(nearf(last.rwBot, 1080.0f));
    const auto s10 = gta::render::roadStrip(g, zero, 10, 56);
    const auto s11 = gta::render::roadStrip(g, zero, 11, 56);
    CHECK(nearf(s10.yBot - s11.yTop, 1.0f));              // 相鄰條帶重疊 1px
    gta::sim::RoadCurveLUT bent{};
    for (int i = 0; i < gta::sim::RoadCurveLUT::kSlices; ++i) {
        bent.offsetAtPIndex[static_cast<size_t>(i)] = 10.0f * static_cast<float>(i);
    }
    const auto m = gta::render::roadStrip(g, bent, 28, 56);
    CHECK(nearf(m.cxTop, 640.0f + bent.offsetAtP(28.0f / 56.0f)));
}

void testBackgroundConfigParse() {
    namespace fs = std::filesystem;
    const fs::path p = fs::temp_directory_path() / "gta_bg_cfg_test.json";
    {
        std::ofstream o(p);
        o << R"({"stages":[
              {"id":"s1","sky_image":"assets/backgrounds/sky_stage_1.png",
               "ground_image":"assets/backgrounds/ground_stage_1.png",
               "card_thumb_image":"assets/backgrounds/thumb_stage_1.png",
               "sky_scroll_rate":0.5,"sky_parallax_factor":0.1,
               "sky_bands":[{"y":0.0,"color":"#56A1CC"},{"y":0.6,"color":"#72BDE1"}]},
              {"id":"s2"}
            ],
            "background":{"menu_image":"assets/backgrounds/menu_bg.png","enable_sky_image":false}})";
    }
    gta::config::ConfigLoader loader(p);
    gta::config::GameConfig cfg;
    std::string err;
    const bool ok = loader.load(cfg, err);
    CHECK(ok);
    CHECK(cfg.stages.size() == 2);
    if (ok && cfg.stages.size() == 2) {
        CHECK(cfg.stages[0].skyImage == "assets/backgrounds/sky_stage_1.png");
        CHECK(nearf(cfg.stages[0].skyScrollRate, 0.5f));
        // 欄位缺失 → 空字串 / 預設值（= 走原程式繪製路徑）
        CHECK(cfg.stages[1].skyImage.empty());
        CHECK(cfg.stages[1].groundImage.empty());
        CHECK(cfg.stages[1].cardThumbImage.empty());
        CHECK(nearf(cfg.stages[1].skyScrollRate, 0.02f));
        CHECK(nearf(cfg.stages[1].skyParallaxFactor, 0.25f));
        CHECK(cfg.background.menuImage == "assets/backgrounds/menu_bg.png");
        CHECK(!cfg.background.enableSkyImage);
        CHECK(cfg.background.enableGroundImage);          // 未寫 → 預設 true
        // sky_bands：色表解析（y 遞增 + hex）
        CHECK(cfg.stages[0].skyBands.size() == 2);
        if (cfg.stages[0].skyBands.size() == 2) {
            CHECK(nearf(cfg.stages[0].skyBands[0].y, 0.0f));
            CHECK(cfg.stages[0].skyBands[0].hex == "#56A1CC");
            CHECK(nearf(cfg.stages[0].skyBands[1].y, 0.6f));
            CHECK(cfg.stages[0].skyBands[1].hex == "#72BDE1");
        }
        // 未寫 sky_bands → 空 vector（退回圖檔 / 兩色漸層）
        CHECK(cfg.stages[1].skyBands.empty());
    }
    std::error_code ec;
    fs::remove(p, ec);
}

void testSkyBandRects() {
    // 段頂 y 比例取自 docs/MISTRIA_STYLE_GUIDE.md 的「頂厚→中段薄→主色段最長→地平線再提亮」分佈
    const std::vector<float> tops{0.00f, 0.28f, 0.40f, 0.48f, 0.54f, 0.60f, 0.82f, 0.86f, 0.89f};
    const auto r = gta::render::skyBandRects(tops, 215.0f);
    CHECK(r.size() == tops.size());
    CHECK(nearf(r.front().y0, 0.0f));
    CHECK(nearf(r.back().y1, 215.0f));                 // 最後一段延伸到地平線
    // 段與段無縫：上一段 y1 == 下一段 y0
    for (size_t i = 1; i < r.size(); ++i) CHECK(nearf(r[i - 1].y1, r[i].y0));
    // 段厚不均：第一段（0→0.28）最厚，主色段（0.60→0.82）次之，中段最薄
    CHECK(nearf(r[0].y1 - r[0].y0, 0.28f * 215.0f, 0.01f));
    CHECK(nearf(r[5].y1 - r[5].y0, 0.22f * 215.0f, 0.01f));
    CHECK(nearf(r[3].y1 - r[3].y0, 0.06f * 215.0f, 0.01f));
    CHECK((r[0].y1 - r[0].y0) > (r[5].y1 - r[5].y0));
    float best = 0.0f; size_t bi = 0;
    for (size_t i = 0; i < r.size(); ++i) {
        const float d = r[i].y1 - r[i].y0;
        if (d > best) { best = d; bi = i; }
    }
    CHECK(bi == 0);
    // 空輸入 / 零高度 → 空 vector（呼叫端退回兩色漸層）
    CHECK(gta::render::skyBandRects({}, 215.0f).empty());
    CHECK(gta::render::skyBandRects(tops, 0.0f).empty());
    // y 非遞增 → 壓成零高度，不產生反向矩形
    const auto bad = gta::render::skyBandRects({0.5f, 0.2f}, 100.0f);
    CHECK(bad.size() == 2);
    CHECK(bad[0].y1 >= bad[0].y0);
    CHECK(nearf(bad[1].y1, 100.0f));
    // 超出 [0,1] 的 y 被 clamp
    const auto cl = gta::render::skyBandRects({-0.5f, 1.5f}, 100.0f);
    CHECK(nearf(cl[0].y0, 0.0f));
    CHECK(nearf(cl[0].y1, 100.0f));
}

void testSkylineTopEdge() {
    const std::vector<float> xs{0.0f, 0.5f, 1.0f};
    const std::vector<float> hs{0.0f, 0.5f, 1.0f};
    const auto top = gta::render::skylineTopEdge(xs, hs, 1280.0f, 215.0f, 50.0f, 0.0f);
    CHECK(top.size() == 3);
    // h=0 貼地平線；h=1 到高度預算頂
    CHECK(nearf(top[0].x, 0.0f));    CHECK(nearf(top[0].y, 215.0f));
    CHECK(nearf(top[1].x, 640.0f));  CHECK(nearf(top[1].y, 190.0f));
    CHECK(nearf(top[2].x, 1280.0f)); CHECK(nearf(top[2].y, 165.0f));
    // x 偏移只是平移，y 不變
    const auto shifted = gta::render::skylineTopEdge(xs, hs, 1280.0f, 215.0f, 50.0f, -300.0f);
    for (size_t i = 0; i < top.size(); ++i) {
        CHECK(nearf(shifted[i].x, top[i].x - 300.0f));
        CHECK(nearf(shifted[i].y, top[i].y));
    }
    // 越界的 x / h 被 clamp，不會超出高度預算
    const auto cl = gta::render::skylineTopEdge({-0.5f, 1.5f}, {-1.0f, 2.0f}, 1000.0f, 200.0f, 60.0f, 0.0f);
    CHECK(nearf(cl[0].x, 0.0f));    CHECK(nearf(cl[0].y, 200.0f));
    CHECK(nearf(cl[1].x, 1000.0f)); CHECK(nearf(cl[1].y, 140.0f));
    // 空輸入 / 長度不符 / 零尺寸 → 空 vector
    CHECK(gta::render::skylineTopEdge({}, {}, 1280.0f, 215.0f, 50.0f, 0.0f).empty());
    CHECK(gta::render::skylineTopEdge(xs, {0.0f}, 1280.0f, 215.0f, 50.0f, 0.0f).empty());
    CHECK(gta::render::skylineTopEdge(xs, hs, 0.0f, 215.0f, 50.0f, 0.0f).empty());
    CHECK(gta::render::skylineTopEdge(xs, hs, 1280.0f, 215.0f, 0.0f, 0.0f).empty());
}

void testSkylineTileOffsets() {
    // 靜止時從 0 開始，並多畫一片避免右側露白
    const auto a = gta::render::skylineTileOffsets(0.0f, 1280.0f, 1280.0f);
    CHECK(a.size() == 3);
    CHECK(nearf(a[0], 0.0f));
    CHECK(nearf(a[1], 1280.0f));
    // 距離增加 → tile 向左移（車往前開、遠景往後退）
    const auto b = gta::render::skylineTileOffsets(100.0f, 1280.0f, 1280.0f);
    CHECK(nearf(b[0], -100.0f));
    CHECK(nearf(b[1], 1180.0f));
    // 超過一個 tile 後 wrap 回同一個循環位置
    const auto c = gta::render::skylineTileOffsets(1380.0f, 1280.0f, 1280.0f);
    CHECK(nearf(c[0], -100.0f));
    // 負偏移也 wrap 到同一區間
    const auto d = gta::render::skylineTileOffsets(-100.0f, 1280.0f, 1280.0f);
    CHECK(nearf(d[0], -1180.0f));
    // 任何偏移都要蓋滿 [0, viewW]，且相鄰 tile 間隔剛好一個 tileW
    for (float s : {0.0f, 1.0f, 1279.0f, 1280.0f, 5000.0f, -777.0f}) {
        const auto o = gta::render::skylineTileOffsets(s, 1280.0f, 1280.0f);
        CHECK(!o.empty());
        CHECK(o.front() <= 0.0f);
        CHECK(o.back() + 1280.0f >= 1280.0f);
        for (size_t i = 1; i < o.size(); ++i) CHECK(nearf(o[i] - o[i - 1], 1280.0f));
    }
    // 零尺寸 → 空 vector
    CHECK(gta::render::skylineTileOffsets(0.0f, 0.0f, 1280.0f).empty());
    CHECK(gta::render::skylineTileOffsets(0.0f, 1280.0f, 0.0f).empty());
}

void testSkylineConfigParse() {
    namespace fs = std::filesystem;
    const fs::path p = fs::temp_directory_path() / "gta_skyline_cfg_test.json";
    {
        std::ofstream o(p);
        o << R"({"stages":[{"id":"s1","side_theme":"palms"}],
            "background":{"enable_skyline":false},
            "skyline":{
              "palms":[
                {"name":"far","scroll_px_per_m":0.3,"curve_gain":0.2,"height":0.18,
                 "color":"#2B4066","points":[[0.0,0.3],[0.5,0.6],[1.0,0.3]]},
                {"name":"mid","color":"","points":[[0.0,0.2],[1.0,0.2]]},
                {"name":"near","color":"#101C33","points":[[0.0,0.3]]},
                {"name":"bad","color":"#FFFFFF","points":[[0.0]]}
              ],
              "broken":"not_an_array"}})";
    }
    gta::config::ConfigLoader loader(p);
    gta::config::GameConfig cfg;
    std::string err;
    const bool ok = loader.load(cfg, err);
    CHECK(ok);
    CHECK(!cfg.background.enableSkyline);
    const auto* layers = cfg.findSkyline("palms");
    CHECK(layers != nullptr);
    // 沒顏色、點不足 2 個、或 points 格式不對的層會被丟掉，只剩 far 一層
    if (layers) {
        CHECK(layers->size() == 1);
        if (!layers->empty()) {
            const auto& L = layers->front();
            CHECK(L.name == "far");
            CHECK(nearf(L.scrollPxPerM, 0.3f));
            CHECK(nearf(L.curveGain, 0.2f));
            CHECK(nearf(L.height, 0.18f));
            CHECK(L.hex == "#2B4066");
            CHECK(L.points.size() == 3);
            if (L.points.size() == 3) {
                CHECK(nearf(L.points[1].x, 0.5f));
                CHECK(nearf(L.points[1].h, 0.6f));
            }
        }
    }
    // 未知主題 → nullptr（不退回其他主題，避免畫錯關卡）
    CHECK(cfg.findSkyline("neon_city") == nullptr);
    CHECK(cfg.findSkyline("broken") == nullptr);
    // 未寫 enable_skyline → 預設 true
    const fs::path q = fs::temp_directory_path() / "gta_skyline_default_test.json";
    { std::ofstream o(q); o << R"({"stages":[{"id":"s1"}]})"; }
    gta::config::ConfigLoader l2(q);
    gta::config::GameConfig c2;
    std::string e2;
    CHECK(l2.load(c2, e2));
    CHECK(c2.background.enableSkyline);
    CHECK(c2.findSkyline("palms") == nullptr);
    std::error_code ec;
    fs::remove(p, ec);
    fs::remove(q, ec);
}

void testSkylineFillTriangles() {
    using gta::render::SkylineTopPoint;
    using gta::render::SkylineTriangle;
    auto triArea = [](const SkylineTriangle& t) {
        return 0.5f * std::fabs((t.b.x - t.a.x) * (t.c.y - t.a.y) - (t.c.x - t.a.x) * (t.b.y - t.a.y));
    };
    auto totalArea = [&](const std::vector<SkylineTriangle>& v) {
        float a = 0.0f;
        for (const auto& t : v) a += triArea(t);
        return a;
    };

    // 含「上坡 + 垂直邊」的輪廓（建築側邊 / 山的上坡）。底邊 baseY=200（y 向下）。
    // 面積必須等於折線下方的梯形積分：
    //   (0,200)→(100,190)：100×(0+10)/2 = 500；(100,190)→(100,120)：垂直、0；
    //   (100,120)→(200,120)：100×80 = 8000；(200,120)→(300,200)：100×(80+0)/2 = 4000
    const std::vector<SkylineTopPoint> top{{0, 200}, {100, 190}, {100, 120}, {200, 120}, {300, 200}};
    const auto tris = gta::render::skylineFillTriangles(top, 200.0f, 0.0f, 300.0f);
    CHECK(nearf(totalArea(tris), 12500.0f, 0.5f));
    // 垂直邊不產生三角形：4 段裡有 1 段寬度 0 → 3 段 × 2
    CHECK(tris.size() == 6);

    // 回歸：舊的「左下角扇形」在這種上坡輪廓會把面積算多（蓋到輪廓上方）。
    // 每個三角形的重心都不可高於上緣折線。
    auto topYAt = [&](float x) {
        float best = 1e9f;
        for (size_t i = 0; i + 1 < top.size(); ++i) {
            const auto &p0 = top[i], &p1 = top[i + 1];
            if (p1.x > p0.x && x >= p0.x && x <= p1.x)
                best = std::min(best, p0.y + (p1.y - p0.y) * (x - p0.x) / (p1.x - p0.x));
        }
        return best;
    };
    for (const auto& t : tris) {
        const float cx = (t.a.x + t.b.x + t.c.x) / 3.0f, cy = (t.a.y + t.b.y + t.c.y) / 3.0f;
        CHECK(cy >= topYAt(cx) - 0.01f);
    }

    // 繞向與道路條帶的 drawTrap 相同（左上→左下→右下），raylib DrawTriangle 才不會剔除
    for (const auto& t : tris) {
        const float cross = (t.b.x - t.a.x) * (t.c.y - t.a.y) - (t.b.y - t.a.y) * (t.c.x - t.a.x);
        CHECK(cross <= 0.001f);
    }

    // 水平裁切：山峰 (0,200)→(100,100)→(200,200)，只留 [50,150]
    //   [50,100]：上緣 y 150→100，高 50→100，面積 50×(50+100)/2 = 3750；[100,150] 對稱 → 合計 7500
    const std::vector<SkylineTopPoint> peak{{0, 200}, {100, 100}, {200, 200}};
    const auto clipped = gta::render::skylineFillTriangles(peak, 200.0f, 50.0f, 150.0f);
    CHECK(nearf(totalArea(clipped), 7500.0f, 0.5f));
    for (const auto& t : clipped) {
        for (const auto* q : {&t.a, &t.b, &t.c}) {
            CHECK(q->x >= 50.0f - 0.001f);
            CHECK(q->x <= 150.0f + 0.001f);
        }
    }
    // 完全在裁切範圍外 / 範圍無效 / 點不足 → 空
    CHECK(gta::render::skylineFillTriangles(peak, 200.0f, 300.0f, 400.0f).empty());
    CHECK(gta::render::skylineFillTriangles(peak, 200.0f, 150.0f, 50.0f).empty());
    CHECK(gta::render::skylineFillTriangles({{0, 100}}, 200.0f, 0.0f, 100.0f).empty());
    CHECK(gta::render::skylineFillTriangles({}, 200.0f, 0.0f, 100.0f).empty());

    // thumb 情境：天空矩形 (70, 298, 250, 75)，高度預算相對於天空高度（不是螢幕絕對 y）。
    // 回歸：舊版把 y+skyH=373 當成高度基準，層高變成約 5 倍，尖刺蓋過卡片文字。
    const std::vector<float> xs{0.0f, 0.5f, 1.0f}, hs{0.15f, 1.0f, 0.15f};
    const float x0 = 70.0f, y0 = 298.0f, w = 250.0f, skyH = 75.0f, layerHeight = 0.22f;
    const auto edge = gta::render::skylineTopEdge(xs, hs, w, y0 + skyH, layerHeight * skyH, x0);
    const auto thumbTris = gta::render::skylineFillTriangles(edge, y0 + skyH, x0, x0 + w);
    CHECK(!thumbTris.empty());
    for (const auto& t : thumbTris) {
        for (const auto* q : {&t.a, &t.b, &t.c}) {
            CHECK(q->x >= x0 - 0.001f && q->x <= x0 + w + 0.001f);       // 不溢到隔壁卡片
            CHECK(q->y >= y0 + skyH - layerHeight * skyH - 0.001f);      // 不超過層高預算
            CHECK(q->y <= y0 + skyH + 0.001f);                           // 不低於地平線
        }
    }
}

} // namespace

#ifdef USE_DOCTEST
TEST_CASE("FixedTimestep accumulator") { testFixedTimestep(); }
TEST_CASE("UTF-8 CJK codepoint collector") { testUtf8Codepoints(); }
TEST_CASE("OutRun projection & quadratic curve") { testProjectionAndCurve(); }
TEST_CASE("Car physics & 3-tier drift") { testCarPhysicsDriftAndHitstop(); }
TEST_CASE("Segmented OutRun track transitions") { testSegmentedTrackSmoothTransition(); }
TEST_CASE("Independent hitbox, Graze & 3-state cat AI") { testIndependentHitboxGrazeAndCatAI(); }
TEST_CASE("Dynamic obstacle MovementAI") { testDynamicObstacleMovementAI(); }
TEST_CASE("3-Phase Campus Police pursuit overtake & intercept") { testThreePhasePursuitOvertakeAndIntercept(); }
TEST_CASE("Dual-mode scoring, shield/HP & 4 RunOutcomes") { testDualModeScoringAndOutcomes(); }
TEST_CASE("C1 Track boundary continuity & OutRun per-strip LUT") { testC1TrackContinuityAndOutRunLUT(); }
TEST_CASE("4-Step Interactive Tutorial progression") { testFourStepInteractiveTutorial(); }
TEST_CASE("BackgroundLayout derives its rects from RoadGeometry") { testBackgroundLayoutFromRoadGeometry(); }
TEST_CASE("Card thumb rect matches real stage cards (250x140)") { testCardThumbRect(); }
TEST_CASE("skyWindow keeps aspect, wraps source X, degrades for narrow textures") { testSkyWindow(); }
TEST_CASE("roadStrip matches Projection mapping and keeps +1px overlap") { testRoadStripGeometry(); }
TEST_CASE("skyBandRects maps band tops to seamless pixel ranges") { testSkyBandRects(); }
TEST_CASE("skylineTopEdge maps normalized points to screen px within height budget") { testSkylineTopEdge(); }
TEST_CASE("skylineTileOffsets wraps scroll and always covers the viewport") { testSkylineTileOffsets(); }
TEST_CASE("skyline layers parse, bad layers dropped, unknown theme returns nullptr") { testSkylineConfigParse(); }
TEST_CASE("skylineFillTriangles fills under the outline without spilling above it") { testSkylineFillTriangles(); }
TEST_CASE("StageDef/BackgroundConfig image fields parse and default to empty") { testBackgroundConfigParse(); }
#else
int main() {
    testFixedTimestep();
    testUtf8Codepoints();
    testProjectionAndCurve();
    testCarPhysicsDriftAndHitstop();
    testSegmentedTrackSmoothTransition();
    testIndependentHitboxGrazeAndCatAI();
    testDynamicObstacleMovementAI();
    testThreePhasePursuitOvertakeAndIntercept();
    testDualModeScoringAndOutcomes();
    testC1TrackContinuityAndOutRunLUT();
    testFourStepInteractiveTutorial();
    testBackgroundLayoutFromRoadGeometry();
    testCardThumbRect();
    testSkyWindow();
    testRoadStripGeometry();
    testSkyBandRects();
    testSkylineTopEdge();
    testSkylineTileOffsets();
    testSkylineConfigParse();
    testSkylineFillTriangles();
    testBackgroundConfigParse();
    std::cout << "[PASS] All 17 M4 pure-C++17 headless unit tests succeeded!\n";
    return 0;
}
#endif
