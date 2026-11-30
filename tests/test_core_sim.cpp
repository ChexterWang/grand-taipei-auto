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
    testBackgroundConfigParse();
    std::cout << "[PASS] All 17 M4 pure-C++17 headless unit tests succeeded!\n";
    return 0;
}
#endif
