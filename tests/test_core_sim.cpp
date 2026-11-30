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
#include "render/ScorePopup.hpp"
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
    // 集氣門檻（2026-11-30 加快）：藍 0.40 s、橘 0.90 s、粉 1.40 s。這裡鎖住三階的邊界，避免有人改回舊值卻沒發現。
    CHECK(std::fabs(cfg.drift.tier1BlueSec - 0.40f) < 1e-4f);
    CHECK(std::fabs(cfg.drift.tier2OrangeSec - 0.90f) < 1e-4f);
    CHECK(std::fabs(cfg.drift.tier3PinkSec - 1.40f) < 1e-4f);
    int frame = 0;
    const auto holdUntil = [&](int frames) {
        for (; frame < frames; ++frame) gta::sim::stepCarPhysics(car, driftIn, cfg, 0.5f, 1.0f / 60.0f);
    };
    holdUntil(18);  // 0.30 s
    CHECK(car.driftTier == gta::sim::DriftTier::None);
    holdUntil(30);  // 0.50 s
    CHECK(car.driftTier == gta::sim::DriftTier::Blue);
    holdUntil(48);  // 0.80 s
    CHECK(car.driftTier == gta::sim::DriftTier::Blue);
    holdUntil(60);  // 1.00 s
    CHECK(car.driftTier == gta::sim::DriftTier::Orange);
    holdUntil(78);  // 1.30 s
    CHECK(car.driftTier == gta::sim::DriftTier::Orange);
    holdUntil(90);  // 1.50 s
    CHECK(car.driftTier == gta::sim::DriftTier::Pink);
    for (; frame < 126; ++frame) {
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

    // 第 1 步「加速與換道」：左右各換道一次，而且車速曾達到目標，三項都滿足才完成
    CHECK(!gta::sim::notifyTutorialSteer(tut, -1.0f));
    CHECK(!gta::sim::notifyTutorialSteer(tut, 1.0f));   // 左右都換過了，但還沒加速到目標車速
    CHECK(tut.step == gta::sim::TutorialStep::LaneSwitch);
    gta::sim::notifyTutorialSpeed(tut, gta::sim::kTutorialTargetSpeedKmh - 0.1f);
    CHECK(!tut.reachedSpeed);
    CHECK(!gta::sim::notifyTutorialSteer(tut, 0.0f));   // 差一點點，不算
    gta::sim::notifyTutorialSpeed(tut, gta::sim::kTutorialTargetSpeedKmh);
    CHECK(tut.reachedSpeed);
    CHECK(gta::sim::notifyTutorialSteer(tut, 0.0f));    // 最後一項是換道之後才滿足，下一次呼叫就會完成
    CHECK(tut.step == gta::sim::TutorialStep::DriftBoost);

    // 先加速、後換道的順序也可以；離開第 1 步之後車速通知不再有作用
    gta::sim::TutorialState other{};
    gta::sim::resetTutorial(other);
    gta::sim::notifyTutorialSpeed(other, 100.0f);
    CHECK(!gta::sim::notifyTutorialSteer(other, 1.0f));
    CHECK(gta::sim::notifyTutorialSteer(other, -1.0f));
    CHECK(other.step == gta::sim::TutorialStep::DriftBoost);
    other.reachedSpeed = false;
    gta::sim::notifyTutorialSpeed(other, 100.0f);
    CHECK(!other.reachedSpeed);

    CHECK(gta::sim::notifyTutorialDriftBoost(tut));
    CHECK(tut.step == gta::sim::TutorialStep::MegaphonePursuit);

    CHECK(gta::sim::notifyTutorialMegaphoneHitPolice(tut));
    CHECK(tut.step == gta::sim::TutorialStep::RedLightYield);

    CHECK(gta::sim::notifyTutorialRedLightYield(tut));
    CHECK(tut.step == gta::sim::TutorialStep::FreePractice);
}

// C4：完成一步後先顯示「完成」橫幅（clearSec 倒數），之後才換下一步說明
void testTutorialClearBanner() {
    gta::sim::TutorialState tut{};
    gta::sim::resetTutorial(tut);
    CHECK(tut.clearSec == 0.0f);

    gta::sim::notifyTutorialSpeed(tut, 80.0f);
    CHECK(gta::sim::notifyTutorialSteer(tut, -1.0f) == false);
    CHECK(gta::sim::notifyTutorialSteer(tut, 1.0f));
    CHECK(tut.step == gta::sim::TutorialStep::DriftBoost);
    CHECK(tut.clearedStep == gta::sim::TutorialStep::LaneSwitch);
    CHECK(tut.clearSec == gta::sim::kTutorialClearSec);
    CHECK(gta::sim::getTutorialClearedLabel(tut.clearedStep) == "教學 1/4 完成！");

    // 倒數：半途仍大於 0，累計超過後停在 0，不會變負
    gta::sim::tickTutorial(tut, gta::sim::kTutorialClearSec * 0.5f);
    CHECK(tut.clearSec > 0.0f);
    CHECK(tut.clearSec < gta::sim::kTutorialClearSec);
    gta::sim::tickTutorial(tut, gta::sim::kTutorialClearSec);
    CHECK(tut.clearSec == 0.0f);
    gta::sim::tickTutorial(tut, 1.0f);
    CHECK(tut.clearSec == 0.0f);
    CHECK(tut.stepTimer > gta::sim::kTutorialClearSec);

    // 每一步完成都會重新開始倒數，且記住被完成的是哪一步
    CHECK(gta::sim::notifyTutorialDriftBoost(tut));
    CHECK(tut.clearedStep == gta::sim::TutorialStep::DriftBoost);
    CHECK(tut.clearSec == gta::sim::kTutorialClearSec);
    CHECK(tut.stepTimer == 0.0f);

    // 重新開始教學（resetTutorial）會清掉完成橫幅
    gta::sim::resetTutorial(tut);
    CHECK(tut.clearSec == 0.0f);
    CHECK(tut.step == gta::sim::TutorialStep::LaneSwitch);
}

// C5：教學中 HUD 元件隨步驟逐一出現；正式關卡全部顯示
int countVisible(const gta::sim::HudVisibility& v) {
    return int(v.statusPanel) + int(v.gps) + int(v.pursuitRadar) + int(v.speedometer) + int(v.scorePanel);
}

void testTutorialHudVisibility() {
    using gta::sim::TutorialStep;

    // 教學未啟用：五項全部可見，沒有任何「新出現」
    gta::sim::TutorialState off{};
    CHECK(countVisible(gta::sim::hudVisibilityFor(off)) == 5);
    CHECK(countVisible(gta::sim::hudNewlyUnlocked(off)) == 0);

    gta::sim::TutorialState tut{};
    gta::sim::resetTutorial(tut);

    // 1/4 加速與換道：只有速度表與分數
    auto v = gta::sim::hudVisibilityFor(tut);
    CHECK(v.speedometer);
    CHECK(v.scorePanel);
    CHECK(!v.gps);
    CHECK(!v.statusPanel);
    CHECK(!v.pursuitRadar);
    CHECK(countVisible(gta::sim::hudNewlyUnlocked(tut)) == 2);

    // 2/4 飄移：+ GPS
    gta::sim::notifyTutorialSpeed(tut, 80.0f);
    CHECK(gta::sim::notifyTutorialSteer(tut, -1.0f) == false);
    CHECK(gta::sim::notifyTutorialSteer(tut, 1.0f));
    v = gta::sim::hudVisibilityFor(tut);
    CHECK(v.gps);
    CHECK(!v.statusPanel);
    CHECK(countVisible(v) == 3);
    auto fresh = gta::sim::hudNewlyUnlocked(tut);
    CHECK(fresh.gps);
    CHECK(countVisible(fresh) == 1);

    // 3/4 大聲公：+ 狀態欄、追捕雷達
    CHECK(gta::sim::notifyTutorialDriftBoost(tut));
    v = gta::sim::hudVisibilityFor(tut);
    CHECK(countVisible(v) == 5);
    fresh = gta::sim::hudNewlyUnlocked(tut);
    CHECK(fresh.statusPanel);
    CHECK(fresh.pursuitRadar);
    CHECK(countVisible(fresh) == 2);

    // 4/4 紅燈與自由練習：不再新增
    CHECK(gta::sim::notifyTutorialMegaphoneHitPolice(tut));
    CHECK(countVisible(gta::sim::hudNewlyUnlocked(tut)) == 0);
    CHECK(gta::sim::notifyTutorialRedLightYield(tut));
    CHECK(tut.step == TutorialStep::FreePractice);
    CHECK(countVisible(gta::sim::hudVisibilityFor(tut)) == 5);
    CHECK(countVisible(gta::sim::hudNewlyUnlocked(tut)) == 0);

    // 每個元件在整段教學中恰好「新出現」一次（逐步累加 = 5 項、沒有重複）
    int total = 0;
    for (auto s : {TutorialStep::LaneSwitch, TutorialStep::DriftBoost, TutorialStep::MegaphonePursuit,
                   TutorialStep::RedLightYield, TutorialStep::FreePractice}) {
        gta::sim::TutorialState t{};
        gta::sim::resetTutorial(t);
        t.step = s;
        total += countVisible(gta::sim::hudNewlyUnlocked(t));
    }
    CHECK(total == 5);

    // 重新開始教學會回到第 1 步的可見狀態
    gta::sim::resetTutorial(tut);
    CHECK(countVisible(gta::sim::hudVisibilityFor(tut)) == 2);

    // 解鎖說明只在有新元件的步驟出現
    CHECK(!gta::sim::getHudUnlockNote(TutorialStep::DriftBoost).empty());
    CHECK(!gta::sim::getHudUnlockNote(TutorialStep::MegaphonePursuit).empty());
    CHECK(gta::sim::getHudUnlockNote(TutorialStep::LaneSwitch).empty());
    CHECK(gta::sim::getHudUnlockNote(TutorialStep::RedLightYield).empty());
}

bool nearf(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

// B1：分數跳字的生命週期、疊放與彈跳倍率
void testScorePopups() {
    using namespace gta::render;
    std::vector<ScorePopup> pops;

    // delta 為 0（例如分數已在 0 又被扣分）不產生跳字
    pushScorePopup(pops, 100.0f, 200.0f, 0);
    CHECK(pops.empty());

    // 加分與扣分都會產生；扣分以負號辨識
    pushScorePopup(pops, 100.0f, 200.0f, 450, 3);
    CHECK(pops.size() == 1);
    CHECK(pops[0].delta == 450);
    CHECK(pops[0].combo == 3);
    CHECK(pops[0].stackIdx == 0);
    CHECK(pops[0].ttl == kScorePopupLifeSec);

    // 0.25 秒內連續產生：第二則往上疊
    stepScorePopups(pops, 0.1f);
    pushScorePopup(pops, 100.0f, 200.0f, -500);
    CHECK(pops.size() == 2);
    CHECK(pops[1].delta < 0);
    CHECK(pops[1].stackIdx == 1);

    // 超過疊放時間窗後再產生，不再疊（第一則已過 0.3 秒；第二則剛產生所以仍算在窗內）
    stepScorePopups(pops, 0.2f);
    pushScorePopup(pops, 100.0f, 200.0f, 150);
    CHECK(pops.size() == 3);
    CHECK(pops[2].stackIdx == 1); // 只有第二則仍在 0.25 秒窗內

    // 上飄進度與淡出
    ScorePopup fresh;
    fresh.ttl = fresh.maxTtl = kScorePopupLifeSec;
    CHECK(nearf(scorePopupRise(fresh), 0.0f));
    CHECK(nearf(scorePopupAlpha(fresh), 1.0f));
    ScorePopup dying = fresh;
    dying.ttl = 0.0f;
    CHECK(nearf(scorePopupRise(dying), 1.0f));
    CHECK(nearf(scorePopupAlpha(dying), 0.0f));
    ScorePopup fading = fresh;
    fading.ttl = kScorePopupFadeSec * 0.5f;
    CHECK(nearf(scorePopupAlpha(fading), 0.5f));

    // 生命結束後全部清空
    stepScorePopups(pops, kScorePopupLifeSec + 0.1f);
    CHECK(pops.empty());

    // 分數面板彈跳：開頭、結尾為 1.0，中途放大但不超過 1.25
    CHECK(nearf(scoreBounceScale(0.0f), 1.0f));
    CHECK(nearf(scoreBounceScale(kScoreBounceSec), 1.0f));
    const float mid = scoreBounceScale(kScoreBounceSec * 0.5f);
    CHECK(mid > 1.2f);
    CHECK(mid <= 1.25f + 1e-4f);
}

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
               "sky_scroll_rate":0.5,"sky_parallax_factor":0.1},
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
    }
    std::error_code ec;
    fs::remove(p, ec);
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
TEST_CASE("Tutorial step-clear banner countdown (C4)") { testTutorialClearBanner(); }
TEST_CASE("Tutorial HUD elements unlock step by step (C5)") { testTutorialHudVisibility(); }
TEST_CASE("Score popups: lifetime, stacking, fade and bounce (B1)") { testScorePopups(); }
TEST_CASE("BackgroundLayout derives its rects from RoadGeometry") { testBackgroundLayoutFromRoadGeometry(); }
TEST_CASE("Card thumb rect matches real stage cards (250x140)") { testCardThumbRect(); }
TEST_CASE("skyWindow keeps aspect, wraps source X, degrades for narrow textures") { testSkyWindow(); }
TEST_CASE("roadStrip matches Projection mapping and keeps +1px overlap") { testRoadStripGeometry(); }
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
    testTutorialClearBanner();
    testTutorialHudVisibility();
    testScorePopups();
    testBackgroundLayoutFromRoadGeometry();
    testCardThumbRect();
    testSkyWindow();
    testRoadStripGeometry();
    testBackgroundConfigParse();
    std::cout << "[PASS] All 19 M4 pure-C++17 headless unit tests succeeded!\n";
    return 0;
}
#endif
