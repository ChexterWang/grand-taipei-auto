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
#include <vector>

#include "config/ConfigLoader.hpp"
#include "core/CutsceneTimeline.hpp"
#include "render/BackgroundLayout.hpp"
#include "render/ScorePopup.hpp"
#include <functional>
#include "config/LeaderboardIO.hpp"
#include "core/FixedPool.hpp"
#include "core/GameExceptions.hpp"
#include "core/RoadCoord.hpp"
#include "core/Easing.hpp"
#include "core/FixedTimestep.hpp"
#include "core/Utf8Codepoints.hpp"
#include "sim/CarPhysics.hpp"
#include "sim/CollisionSystem.hpp"
#include "sim/DriftBar.hpp"
#include "sim/EventLog.hpp"
#include "sim/GpsLayout.hpp"
#include "sim/HpBarAnim.hpp"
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

// 與 main.cpp 同順序推進教學一個固定步長：tickTutorial → notifyTutorialSpeed → notifyTutorialSteer。
// 回傳 tickTutorial 的結果（true = 這一個步長剛進第 2 步）。
constexpr float kTutDt = 1.0f / 60.0f;

bool stepTut(gta::sim::TutorialState& t, float speedKmh, float steer) {
    const bool advanced = gta::sim::tickTutorial(t, kTutDt);
    gta::sim::notifyTutorialSpeed(t, speedKmh);
    gta::sim::notifyTutorialSteer(t, steer);
    return advanced;
}

// 把第 1 步整段跑完（車速一直夠高、左右輪流按）。回傳用掉的步長數；等於 maxTicks 代表卡住。
int runStep1ToEnd(gta::sim::TutorialState& t, int maxTicks = 3000) {
    int n = 0;
    while (t.step == gta::sim::TutorialStep::LaneSwitch && n < maxTicks) {
        const float steer = (((n / 30) % 2) == 0) ? -1.0f : 1.0f;
        stepTut(t, 80.0f, steer);
        ++n;
    }
    return n;
}

void testFourStepInteractiveTutorial() {
    using gta::sim::BandLine;
    using gta::sim::BandPhase;
    using gta::sim::TutorialStep;

    gta::sim::TutorialState tut{};
    gta::sim::resetTutorial(tut);
    CHECK(tut.active && tut.step == TutorialStep::LaneSwitch);
    CHECK(tut.band.line == BandLine::Speed);
    CHECK(tut.band.phase == BandPhase::In);

    // 目標車速 = 起步車速 + 12 = 54，不再是寫死的 60
    CHECK(std::fabs(gta::sim::kTutorialTargetSpeedKmh - (gta::sim::kPlayerStartSpeedKmh + 12.0f)) < 1e-4f);
    CHECK(std::fabs(gta::sim::kTutorialTargetSpeedKmh - 54.0f) < 1e-4f);
    CHECK(std::fabs(gta::sim::CarState{}.speedKmh - gta::sim::kPlayerStartSpeedKmh) < 1e-4f);

    // (1) 1.1 淡入期間車速就已經 100：整段 In 都不會提前判定；淡入一結束（進 Wait 的同一步長）才轉 Ok
    int n = 0;
    while (tut.band.phase == BandPhase::In && n < 600) {
        stepTut(tut, 100.0f, 0.0f);
        ++n;
    }
    CHECK(tut.band.phase == BandPhase::Ok);
    CHECK(n >= 41);
    CHECK(n <= 44);   // 0.7 s ÷ (1/60 s) ≈ 42 個步長
    CHECK(tut.band.line == BandLine::Speed);
    CHECK(tut.step == TutorialStep::LaneSwitch);

    // (2) 車速 53.9 在 Wait 不轉，54.0 才轉
    gta::sim::TutorialState b{};
    gta::sim::resetTutorial(b);
    n = 0;
    while (b.band.phase == BandPhase::In && n < 600) {
        stepTut(b, 42.0f, 0.0f);
        ++n;
    }
    CHECK(b.band.phase == BandPhase::Wait);
    for (int i = 0; i < 120; ++i) {
        stepTut(b, 53.9f, 0.0f);
        CHECK(b.band.phase == BandPhase::Wait);
    }
    stepTut(b, 54.0f, 0.0f);
    CHECK(b.band.phase == BandPhase::Ok);

    // (3) 1.1 全程（In、Wait、Ok、Out、Gap）一直按 A / D：旗標不記錄，進 1.2 的那一刻也是假
    gta::sim::TutorialState c{};
    gta::sim::resetTutorial(c);
    bool sawOk = false, sawOut = false, sawGap = false;
    n = 0;
    while (n < 3000) {
        const float steer = (((n / 5) % 2) == 0) ? -1.0f : 1.0f;
        gta::sim::tickTutorial(c, kTutDt);
        if (c.band.line == BandLine::Steer) break;   // 1.2 剛開始，這一個步長的轉向還沒通知
        gta::sim::notifyTutorialSpeed(c, 80.0f);
        gta::sim::notifyTutorialSteer(c, steer);
        sawOk  = sawOk  || (c.band.phase == BandPhase::Ok);
        sawOut = sawOut || (c.band.phase == BandPhase::Out);
        sawGap = sawGap || (c.band.phase == BandPhase::Gap);
        CHECK(!c.steeredLeft);
        CHECK(!c.steeredRight);
        ++n;
    }
    CHECK(sawOk);
    CHECK(sawOut);
    CHECK(sawGap);
    CHECK(c.band.line == BandLine::Steer);
    CHECK(c.band.phase == BandPhase::In);
    CHECK(!c.steeredLeft);
    CHECK(!c.steeredRight);
    CHECK(c.step == TutorialStep::LaneSwitch);

    // (4) 1.2：只按 A 不轉；D 補上才轉 Ok。Ok、Out、Gap 全程仍是第 1 步、沒有完成橫幅；
    //     Gap 結束的那一個步長 tickTutorial 回傳 true、進第 2 步、stepTimer 歸零
    for (int g = 0; g < 600 && c.band.phase == BandPhase::In; ++g) stepTut(c, 80.0f, 0.0f);
    CHECK(c.band.phase == BandPhase::Wait);
    for (int i = 0; i < 20; ++i) stepTut(c, 80.0f, -1.0f);   // 只按 A（向左）
    CHECK(c.steeredLeft);
    CHECK(!c.steeredRight);
    CHECK(c.band.phase == BandPhase::Wait);
    stepTut(c, 80.0f, 1.0f);                                  // 再按 D（向右）
    CHECK(c.band.phase == BandPhase::Ok);
    bool advanced = false;
    n = 0;
    while (n < 600 && !advanced) {
        advanced = stepTut(c, 80.0f, 0.0f);
        ++n;
        if (!advanced) {
            CHECK(c.step == TutorialStep::LaneSwitch);
            CHECK(c.clearSec == 0.0f);
            CHECK(!gta::sim::hudVisibilityFor(c).speedometer);   // 1.2 轉綠、淡出、空檔期間，第 2 步的 HUD 還不出現
            CHECK(!gta::sim::hudVisibilityFor(c).scorePanel);
            CHECK(!gta::sim::hudVisibilityFor(c).gps);
        }
    }
    CHECK(advanced);
    CHECK(c.step == TutorialStep::DriftBoost);
    CHECK(gta::sim::hudVisibilityFor(c).speedometer);        // 空檔結束的那一刻才一起出現
    CHECK(c.clearedStep == TutorialStep::LaneSwitch);
    CHECK(c.stepTimer == 0.0f);
    CHECK(c.clearSec == 0.0f);   // 第 1 步完成不顯示「完成」橫幅

    // 1.2 的 Wait 之前（In 期間）就按完 A、D：旗標照記，進 Wait 的同一步長轉 Ok
    gta::sim::TutorialState f{};
    gta::sim::resetTutorial(f);
    for (int g = 0; g < 3000 && f.band.line == BandLine::Speed; ++g) {
        gta::sim::tickTutorial(f, kTutDt);
        if (f.band.line == BandLine::Speed) {
            gta::sim::notifyTutorialSpeed(f, 80.0f);
            gta::sim::notifyTutorialSteer(f, 0.0f);
        }
    }
    CHECK(f.band.phase == BandPhase::In);
    gta::sim::notifyTutorialSteer(f, -1.0f);
    gta::sim::notifyTutorialSteer(f, 1.0f);
    CHECK(f.steeredLeft);
    CHECK(f.steeredRight);
    CHECK(f.band.phase == BandPhase::In);   // 淡入還沒結束，不提前轉 Ok
    for (int g = 0; g < 600 && f.band.phase == BandPhase::In; ++g) stepTut(f, 80.0f, 0.0f);
    CHECK(f.band.phase == BandPhase::Ok);

    // 離開第 1 步之後，車速與轉向通知都不再動橫條
    const auto bandBefore = c.band;
    gta::sim::notifyTutorialSpeed(c, 100.0f);
    gta::sim::notifyTutorialSteer(c, -1.0f);
    CHECK(c.band.phase == bandBefore.phase);
    CHECK(c.band.line == bandBefore.line);

    CHECK(gta::sim::notifyTutorialDriftBoost(c));
    CHECK(c.step == TutorialStep::MegaphonePursuit);

    CHECK(gta::sim::notifyTutorialMegaphoneHitPolice(c));
    CHECK(c.step == TutorialStep::RedLightYield);

    CHECK(gta::sim::notifyTutorialRedLightYield(c));
    CHECK(c.step == TutorialStep::FreePractice);

    // 重新開始教學會把橫條與旗標一起歸零
    gta::sim::resetTutorial(c);
    CHECK(c.band.line == BandLine::Speed);
    CHECK(c.band.phase == BandPhase::In);
    CHECK(c.band.t == 0.0f);
    CHECK(!c.steeredLeft);
    CHECK(!c.steeredRight);
}

// C4：第 2 到 4 步完成時先顯示「完成」橫幅（clearSec 倒數），之後才換下一步說明；第 1 步完成不設橫幅
void testTutorialClearBanner() {
    gta::sim::TutorialState tut{};
    gta::sim::resetTutorial(tut);
    CHECK(tut.clearSec == 0.0f);

    const int ticks = runStep1ToEnd(tut);
    CHECK(ticks < 3000);
    CHECK(tut.step == gta::sim::TutorialStep::DriftBoost);
    CHECK(tut.clearedStep == gta::sim::TutorialStep::LaneSwitch);
    CHECK(tut.clearSec == 0.0f);
    CHECK(gta::sim::getTutorialClearedLabel(gta::sim::TutorialStep::LaneSwitch).empty());

    // 第 2 步完成：橫幅倒數，半途仍大於 0，累計超過後停在 0，不會變負
    CHECK(gta::sim::notifyTutorialDriftBoost(tut));
    CHECK(tut.clearedStep == gta::sim::TutorialStep::DriftBoost);
    CHECK(tut.clearSec == gta::sim::kTutorialClearSec);
    CHECK(tut.stepTimer == 0.0f);
    CHECK(gta::sim::getTutorialClearedLabel(tut.clearedStep) == "教學 2/4 完成！");
    gta::sim::tickTutorial(tut, gta::sim::kTutorialClearSec * 0.5f);
    CHECK(tut.clearSec > 0.0f);
    CHECK(tut.clearSec < gta::sim::kTutorialClearSec);
    gta::sim::tickTutorial(tut, gta::sim::kTutorialClearSec);
    CHECK(tut.clearSec == 0.0f);
    gta::sim::tickTutorial(tut, 1.0f);
    CHECK(tut.clearSec == 0.0f);
    CHECK(tut.stepTimer > gta::sim::kTutorialClearSec);

    // 每一步完成都會重新開始倒數，且記住被完成的是哪一步
    CHECK(gta::sim::notifyTutorialMegaphoneHitPolice(tut));
    CHECK(tut.clearedStep == gta::sim::TutorialStep::MegaphonePursuit);
    CHECK(tut.clearSec == gta::sim::kTutorialClearSec);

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

    // 1/4 加速與換道：五項全部隱藏（畫面上只有中央橫條與 [Esc] 標籤），也沒有任何「新出現」
    auto v = gta::sim::hudVisibilityFor(tut);
    CHECK(!v.speedometer);
    CHECK(!v.scorePanel);
    CHECK(!v.gps);
    CHECK(!v.statusPanel);
    CHECK(!v.pursuitRadar);
    CHECK(countVisible(v) == 0);
    CHECK(countVisible(gta::sim::hudNewlyUnlocked(tut)) == 0);

    // 2/4 飄移：速度表、分數、GPS 一起出現（第 1 步由橫條跑完才進來）
    CHECK(runStep1ToEnd(tut) < 3000);
    CHECK(tut.step == TutorialStep::DriftBoost);
    v = gta::sim::hudVisibilityFor(tut);
    CHECK(v.speedometer);
    CHECK(v.scorePanel);
    CHECK(v.gps);
    CHECK(!v.statusPanel);
    CHECK(!v.pursuitRadar);
    CHECK(countVisible(v) == 3);
    auto fresh = gta::sim::hudNewlyUnlocked(tut);
    CHECK(fresh.speedometer);
    CHECK(fresh.scorePanel);
    CHECK(fresh.gps);
    CHECK(countVisible(fresh) == 3);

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

    // 重新開始教學會回到第 1 步的可見狀態（全部隱藏）
    gta::sim::resetTutorial(tut);
    CHECK(countVisible(gta::sim::hudVisibilityFor(tut)) == 0);

    // 解鎖說明掛在「上一步完成」橫幅上：第 1 步沒有完成橫幅，進第 2 步不出說明；進第 3 步（狀態欄、追捕圓圈）才有
    CHECK(gta::sim::getHudUnlockNote(TutorialStep::DriftBoost).empty());
    CHECK(!gta::sim::getHudUnlockNote(TutorialStep::MegaphonePursuit).empty());
    CHECK(gta::sim::getHudUnlockNote(TutorialStep::LaneSwitch).empty());
    CHECK(gta::sim::getHudUnlockNote(TutorialStep::RedLightYield).empty());
}

bool nearf(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

// V2-1a：事件 log 佇列
void testEventLogQueue() {
    using namespace gta::sim;
    EventLog log;
    for (int i = 0; i < 6; ++i) logPush(log, LogKind::Info, "事件" + std::to_string(i));
    CHECK(log.rows.size() == kLogMaxRows);
    CHECK(log.rows.front().text == "事件1");   // 第 6 筆進來，最舊的被擠掉
    CHECK(log.rows.back().text == "事件5");

    // 小標最多 3 個，多的被截掉
    logPush(log, LogKind::Loss, "撞上公車",
            {{"耐久 -1", LogTagTone::Red}, {"-$1200", LogTagTone::Orange}, {"a", LogTagTone::Grey}, {"b", LogTagTone::Grey}});
    CHECK(log.rows.back().tags.size() == kLogMaxTags);
    CHECK(log.rows.back().kind == LogKind::Loss);
    CHECK(log.rows.back().tags[0].text == "耐久 -1");
    CHECK(log.rows.back().tags[1].tone == LogTagTone::Orange);

    // 存活 4.5 秒、最後 0.6 秒淡出
    EventLog l2;
    logPush(l2, LogKind::Gain, "擦彈 x2", {{"+300", LogTagTone::Gold}});
    logTick(l2, 3.8f);
    CHECK(l2.rows.size() == 1);
    CHECK(nearf(logRowAlpha(l2.rows[0]), 1.0f));          // 淡出還沒開始（3.9 s 才開始）
    logTick(l2, 0.4f);                                      // 4.2 s
    const float a42 = logRowAlpha(l2.rows[0]);
    CHECK(a42 < 1.0f);
    CHECK(a42 > 0.0f);
    CHECK(nearf(a42, 0.5f, 0.01f));
    logTick(l2, 0.29f);                                     // 4.49 s：還在
    CHECK(l2.rows.size() == 1);
    logTick(l2, 0.02f);                                     // 4.51 s：移除
    CHECK(l2.rows.empty());

    // 各行的存活時間各算各的
    EventLog l3;
    logPush(l3, LogKind::Info, "A");
    logTick(l3, 3.0f);
    logPush(l3, LogKind::Shield, "B");
    logTick(l3, 1.6f);   // A 4.6 s 移除、B 1.6 s 保留
    CHECK(l3.rows.size() == 1);
    CHECK(l3.rows[0].text == "B");

    logClear(l3);
    CHECK(l3.rows.empty());
}

// V2-1b：追捕圓圈的方位角與距離分級
void testPursuitBearingAndTier() {
    using namespace gta::sim;
    PursuitState p{};
    p.active = true;
    // carLaneX 固定 0，policeLaneX 就是橫向差；階段照距離設（與 stepPursuit 的門檻一致）
    auto bearing = [&](float d, float lat) {
        p.distanceBehindM = d;
        p.policeLaneX     = lat;
        p.phase = (d <= 0.0f) ? PursuitPhase::Intercepting
                : (d <= 8.0f) ? PursuitPhase::Overtaking
                              : PursuitPhase::Chasing;
        return pursuitBearingDeg(p, 0.0f);
    };

    // 後方逼近：正下方，隨橫向最多偏 ±30°
    CHECK(nearf(bearing(30.0f, 0.0f), 180.0f, 0.01f));
    CHECK(nearf(bearing(30.0f, 0.7f), 166.0f, 0.01f));
    CHECK(nearf(bearing(30.0f, -0.7f), 194.0f, 0.01f));
    CHECK(nearf(bearing(30.0f, 3.0f), 150.0f, 0.01f));
    CHECK(nearf(bearing(30.0f, -3.0f), 210.0f, 0.01f));

    // 並排超車：從正下方轉向校警所在的那一側
    CHECK(nearf(bearing(4.0f, -1.05f), 225.0f, 0.01f));    // 校警在左：左下
    CHECK(nearf(bearing(4.0f, 1.05f), 135.0f, 0.01f));     // 校警在右：右下
    CHECK(nearf(bearing(7.9f, -1.05f), 181.125f, 0.01f));
    CHECK(nearf(bearing(0.5f, 1.05f), 95.625f, 0.01f));    // 接近 0 m：右側
    CHECK(nearf(bearing(0.5f, -1.05f), 264.375f, 0.01f));  // 左側

    // 8 m 前後連續（橫向 0）：7.9 m 與 8.1 m 差不到 2°
    CHECK(std::fabs(bearing(7.9f, 0.0f) - bearing(8.1f, 0.0f)) < 2.0f);

    // 切入攔截：正上方（階段是 Intercepting，或距離已不到 0.2 m）
    CHECK(nearf(bearing(0.1f, 0.0f), 0.0f, 0.01f));
    CHECK(nearf(bearing(0.0f, 0.0f), 0.0f, 0.01f));

    // 距離分級邊界：20.0 在中間級（8 到 20 m）、8.0 在最近級
    CHECK(pursuitCloseTier(36.0f) == 0);
    CHECK(pursuitCloseTier(20.01f) == 0);
    CHECK(pursuitCloseTier(20.0f) == 1);
    CHECK(pursuitCloseTier(12.0f) == 1);
    CHECK(pursuitCloseTier(8.01f) == 1);
    CHECK(pursuitCloseTier(8.0f) == 2);
    CHECK(pursuitCloseTier(0.0f) == 2);
}

// V2-6：圓圈三角形轉動用的角度函式
void testBearingEase() {
    using namespace gta::sim;
    CHECK(nearf(wrapDeg360(-10.0f), 350.0f, 0.001f));
    CHECK(nearf(wrapDeg360(370.0f), 10.0f, 0.001f));
    CHECK(nearf(wrapDeg360(360.0f), 0.0f, 0.001f));

    // 最短角差：350° → 10° 是順時針 +20°、10° → 350° 是 -20°；剛好差 180° 時回傳 -180
    CHECK(nearf(shortestAngleDiffDeg(350.0f, 10.0f), 20.0f, 0.001f));
    CHECK(nearf(shortestAngleDiffDeg(10.0f, 350.0f), -20.0f, 0.001f));
    CHECK(nearf(shortestAngleDiffDeg(180.0f, 90.0f), -90.0f, 0.001f));
    CHECK(nearf(shortestAngleDiffDeg(0.0f, 180.0f), -180.0f, 0.001f));

    // 一個步長（1/60 s）走 1 - exp(-14/60) 約 20.8% 的差；跨 0° 走短邊
    const float step = easeBearingDeg(180.0f, 90.0f, 1.0f / 60.0f);
    CHECK(nearf(step, 180.0f - 90.0f * (1.0f - std::exp(-14.0f / 60.0f)), 0.01f));
    CHECK(step < 180.0f);
    CHECK(step > 90.0f);
    const float across = easeBearingDeg(350.0f, 10.0f, 1.0f / 60.0f);
    CHECK(across > 350.0f || across < 10.0f);                     // 往 0° 方向，不是倒著繞 340°
    CHECK(std::fabs(shortestAngleDiffDeg(350.0f, across)) < 20.0f);

    // 約 0.1 秒後追上 75% 以上（1 - exp(-1.4) ≈ 75.3%）；0.5 秒後幾乎重合；dt = 0 不動
    float th = 180.0f;
    for (int i = 0; i < 6; ++i) th = easeBearingDeg(th, 0.0f, 1.0f / 60.0f);
    CHECK(std::fabs(shortestAngleDiffDeg(th, 0.0f)) < 180.0f * 0.25f + 1.0f);
    for (int i = 0; i < 30; ++i) th = easeBearingDeg(th, 0.0f, 1.0f / 60.0f);
    CHECK(std::fabs(shortestAngleDiffDeg(th, 0.0f)) < 1.0f);
    CHECK(nearf(easeBearingDeg(123.0f, 45.0f, 0.0f), 123.0f, 0.001f));
}

// V2-1d：血條格數（紅 3 固定、綠 0 到 3，綠先消失）
void testHpSlots() {
    using namespace gta::sim;
    RunStats s{};
    s.hp     = 3;
    s.shield = 2;
    auto h = hpSlots(s);
    CHECK(h.redLit == 3);
    CHECK(h.greenLit == 2);
    CHECK(h.remainingHits == 5);

    // 連撞：綠格先消失，綠格用完才扣紅格
    resolveHardImpact(s);
    h = hpSlots(s);
    CHECK(h.greenLit == 1);
    CHECK(h.redLit == 3);
    resolveHardImpact(s);
    h = hpSlots(s);
    CHECK(h.greenLit == 0);
    CHECK(h.redLit == 3);
    CHECK(h.remainingHits == 3);
    resolveHardImpact(s);
    h = hpSlots(s);
    CHECK(h.greenLit == 0);
    CHECK(h.redLit == 2);
    CHECK(h.remainingHits == 2);

    // 超過上限的輸入夾在 3 格，不足 0 的夾在 0 格
    s.shield = 4;
    s.hp     = 0;
    h = hpSlots(s);
    CHECK(h.greenLit == 3);
    CHECK(h.redLit == 0);
    s.shield = -1;
    s.hp     = 7;
    h = hpSlots(s);
    CHECK(h.greenLit == 0);
    CHECK(h.redLit == 3);
}

// V2-3：放開飄移時的加速量與校警退距（事件 log、飄移條效果字都讀這兩個函式）
void testDriftReleaseValues() {
    using gta::sim::DriftTier;
    CHECK(nearf(gta::sim::driftReleaseSpeedBonusKmh(DriftTier::None), 0.0f));
    CHECK(nearf(gta::sim::driftReleaseSpeedBonusKmh(DriftTier::Blue), 12.0f));
    CHECK(nearf(gta::sim::driftReleaseSpeedBonusKmh(DriftTier::Orange), 18.0f));
    CHECK(nearf(gta::sim::driftReleaseSpeedBonusKmh(DriftTier::Pink), 28.0f));
    CHECK(nearf(gta::sim::driftReleasePushBackM(DriftTier::None), 0.0f));
    CHECK(nearf(gta::sim::driftReleasePushBackM(DriftTier::Blue), 6.0f));
    CHECK(nearf(gta::sim::driftReleasePushBackM(DriftTier::Orange), 9.5f));
    CHECK(nearf(gta::sim::driftReleasePushBackM(DriftTier::Pink), 14.0f));

    // 函式的值就是物理真的加的值：三階各放開一次，車速增量與函式一致（dt 取很小，排除其他加減速）
    for (auto tier : {DriftTier::Blue, DriftTier::Orange, DriftTier::Pink}) {
        gta::config::PhysicsConfig cfg;
        gta::sim::CarState car;
        car.speedKmh   = 50.0f;
        car.driftTier  = tier;
        car.driftTimer = 2.0f;
        const gta::sim::CarInput idle{0.0f, false, false, false};
        const auto res = gta::sim::stepCarPhysics(car, idle, cfg, 0.0f, 0.0001f);
        CHECK(res.releasedBoost == tier);
        CHECK(std::fabs(car.speedKmh - (50.0f + gta::sim::driftReleaseSpeedBonusKmh(tier))) < 0.5f);
    }
}

// V2-4：飄移條的幾何、填滿程度、淡出與效果字
void testDriftBar() {
    using namespace gta::sim;
    gta::config::PhysicsConfig cfg;   // 預設門檻 0.40 / 0.90 / 1.40
    const float t1 = cfg.drift.tier1BlueSec, t2 = cfg.drift.tier2OrangeSec, t3 = cfg.drift.tier3PinkSec;

    // 三段寬度正比於各階所需秒數（0.40 : 0.50 : 0.50），含兩個 2 px 間隙總寬 200
    const auto g = driftBarGeometry(t1, t2, t3);
    CHECK(nearf(g.w[0] + g.w[1] + g.w[2] + 2.0f * kDriftBarGapPx, kDriftBarWidthPx, 0.01f));
    CHECK(nearf(g.w[0] / g.w[1], 0.40f / 0.50f, 0.001f));
    CHECK(nearf(g.w[1], g.w[2], 0.001f));
    CHECK(nearf(g.x[0], 0.0f));
    CHECK(nearf(g.x[1], g.w[0] + kDriftBarGapPx, 0.001f));
    CHECK(nearf(g.x[2] + g.w[2], kDriftBarWidthPx, 0.01f));   // 最後一段貼齊右緣

    // 門檻改了，條自己重新分段，總寬不變
    const auto g2 = driftBarGeometry(0.55f, 1.25f, 2.0f);
    CHECK(nearf(g2.w[0] + g2.w[1] + g2.w[2] + 2.0f * kDriftBarGapPx, kDriftBarWidthPx, 0.01f));
    CHECK(nearf(g2.w[0] / g2.w[1], 0.55f / 0.70f, 0.001f));

    // 各段填滿：0.2 s 藍段一半；0.4 s 藍段滿、橘段空；0.65 s 橘段一半；1.4 s 以上全滿
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 0.2f, 0), 0.5f, 0.001f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 0.2f, 1), 0.0f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 0.4f, 0), 1.0f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 0.4f, 1), 0.0f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 0.65f, 1), 0.5f, 0.001f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 0.65f, 2), 0.0f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 1.15f, 2), 0.5f, 0.001f));
    CHECK(nearf(driftBarSegmentFill(t1, t2, t3, 5.0f, 2), 1.0f));

    // 顯示狀態：集氣中 alpha 為 1 並記下進度與階；放開後淡出 0.12 s，淡出期間仍顯示最後的進度與階
    DriftBarAnim a{};
    CHECK(a.alpha == 0.0f);
    driftBarTick(a, 0.7f, DriftTier::Orange, 1.0f / 60.0f);
    CHECK(nearf(a.alpha, 1.0f));
    CHECK(nearf(a.shownTimer, 0.7f));
    CHECK(a.shownTier == DriftTier::Orange);
    driftBarTick(a, 0.0f, DriftTier::None, 0.06f);   // 放開：driftTimer 被物理歸零
    CHECK(nearf(a.alpha, 0.5f, 0.01f));
    CHECK(nearf(a.shownTimer, 0.7f));                 // 淡出期間進度不變
    CHECK(a.shownTier == DriftTier::Orange);
    driftBarTick(a, 0.0f, DriftTier::None, 0.07f);
    CHECK(a.alpha == 0.0f);
    driftBarReset(a);
    CHECK(a.alpha == 0.0f);
    CHECK(a.shownTimer == 0.0f);

    // 效果字：數字取自 driftRelease* 函式；沒有校警追捕就不寫「校警退」
    CHECK(driftBarEffectText(DriftTier::None, true) == "繼續按住集氣");
    CHECK(driftBarEffectText(DriftTier::Blue, true) == "放開：+12 km/h  校警退 6 m");
    CHECK(driftBarEffectText(DriftTier::Orange, true) == "放開：+18 km/h  校警退 9.5 m");
    CHECK(driftBarEffectText(DriftTier::Pink, true) == "放開：+28 km/h  校警退 14 m");
    CHECK(driftBarEffectText(DriftTier::Pink, false) == "放開：+28 km/h");

    // 位置：以車的畫面 x 為中心；左緣不小於 16、右緣不超過 1076
    CHECK(nearf(driftBarLeftX(760.0f, 16.0f, 1076.0f), 660.0f));
    CHECK(nearf(driftBarLeftX(1050.0f, 16.0f, 1076.0f), 876.0f));   // 右緣被夾在 1076
    CHECK(nearf(driftBarLeftX(40.0f, 16.0f, 1076.0f), 16.0f));      // 左緣被夾在 16
}

// V2-5：GPS 進度條與雷達的座標換算
void testGpsLayout() {
    using namespace gta::sim;

    // 進度：0.0、中間、超過終點都夾在 0 到 1；目標距離為 0 時不除以零
    CHECK(nearf(gpsProgress(0.0f, 450.0f), 0.0f));
    CHECK(nearf(gpsProgress(160.0f, 450.0f), 160.0f / 450.0f));
    CHECK(nearf(gpsProgress(500.0f, 450.0f), 1.0f));
    CHECK(nearf(gpsProgress(-5.0f, 450.0f), 0.0f));
    CHECK(gpsProgress(10.0f, 0.0f) <= 1.0f);

    // 藍點 x：起點 36、終點 364、160/450 處約 152.6
    CHECK(nearf(gpsTrackCarX(0.0f), 36.0f));
    CHECK(nearf(gpsTrackCarX(1.0f), 364.0f));
    CHECK(nearf(gpsTrackCarX(gpsProgress(160.0f, 450.0f)), 36.0f + 160.0f / 450.0f * 328.0f, 0.01f));
    CHECK(nearf(gpsTrackCarX(gpsProgress(160.0f, 450.0f)), 152.6f, 0.1f));

    // 前方 56 m 括弧線：56 / 450 × 328 = 40.8 px；接近終點時不超出終點（x = 364）
    CHECK(nearf(gpsLookAheadLenPx(0.3556f, 450.0f), 56.0f / 450.0f * 328.0f, 0.01f));
    CHECK(nearf(gpsLookAheadLenPx(0.95f, 450.0f), 364.0f - gpsTrackCarX(0.95f), 0.01f));
    CHECK(gpsLookAheadLenPx(0.95f, 450.0f) < 40.8f);
    CHECK(nearf(gpsLookAheadLenPx(1.0f, 450.0f), 0.0f, 0.001f));

    // 障礙小色點：與藍點相距 zRel / 目標距離 × 軌道長
    const float p = gpsProgress(160.0f, 450.0f);
    CHECK(nearf(gpsObstacleTickX(p, 0.0f, 450.0f), gpsTrackCarX(p)));
    CHECK(nearf(gpsObstacleTickX(p, 56.0f, 450.0f) - gpsTrackCarX(p), 56.0f / 450.0f * 328.0f, 0.01f));

    // 雷達：laneX -2 與 +2 在繪圖區兩端，0 在中間；zRel 0 在玩家列（y = 410）、56 m 在最上方（y = 52）
    CHECK(nearf(gpsRadarX(-2.0f), 12.0f));
    CHECK(nearf(gpsRadarX(2.0f), 168.0f));
    CHECK(nearf(gpsRadarX(0.0f), 90.0f));
    CHECK(nearf(gpsRadarX(0.5f), 12.0f + 2.5f / 4.0f * 156.0f, 0.001f));
    CHECK(nearf(gpsRadarY(0.0f), 410.0f));
    CHECK(nearf(gpsRadarY(56.0f), 52.0f));
    CHECK(nearf(gpsRadarY(28.0f), 231.0f));
    CHECK(nearf(gpsRadarPlayerY(), 410.0f));
    CHECK(gpsRadarY(56.0f) >= kGpsRadarSY);                        // 最遠的點仍在繪圖區內
    CHECK(gpsRadarPlayerY() <= kGpsRadarSY + kGpsRadarSH);
}

// V2-2：血條動態（被扣的格閃白、面板抖動、邊緣紅暈、撿到護盾的金色外框）
void testHpBarAnim() {
    using namespace gta::sim;

    // 亮格靠右填：綠 1 → 只有第 2 格亮；紅 3 → 第 3 到 5 格都亮；綠 0、紅 2 → 第 3 格暗、第 4 與 5 格亮
    HpSlots s{};
    s.greenLit = 1;
    s.redLit   = 3;
    CHECK(!hpBarSlotLit(s, 0));
    CHECK(!hpBarSlotLit(s, 1));
    CHECK(hpBarSlotLit(s, 2));
    CHECK(hpBarSlotLit(s, 3));
    CHECK(hpBarSlotLit(s, 5));
    s.greenLit = 0;
    s.redLit   = 2;
    CHECK(!hpBarSlotLit(s, 2));
    CHECK(!hpBarSlotLit(s, 3));
    CHECK(hpBarSlotLit(s, 4));
    CHECK(hpBarSlotLit(s, 5));

    // 第一次觀察只記起點，不觸發任何動態
    RunStats rs{};
    rs.hp     = 3;
    rs.shield = 1;
    HpBarAnim anim{};
    hpBarObserve(anim, hpSlots(rs));
    CHECK(anim.primed);
    CHECK(anim.flashSlot == -1);
    CHECK(anim.shakeSec == 0.0f);
    CHECK(anim.edgeSec == 0.0f);

    // 硬撞：先扣護盾。被扣的是綠區最右邊那格（第 2 格），同時抖動與邊緣紅暈
    resolveHardImpact(rs);
    hpBarObserve(anim, hpSlots(rs));
    CHECK(anim.flashSlot == 2);
    CHECK(nearf(anim.flashSec, kHpFlashSec));
    CHECK(nearf(anim.shakeSec, kPanelShakeSec));
    CHECK(nearf(hpEdgeFlashAlpha(anim), 1.0f));

    // 時間過了：閃白在 0.17 秒後結束，抖動 0.28 秒後結束，紅暈 0.26 秒後結束
    hpBarTick(anim, 0.10f);
    CHECK(anim.flashSlot == 2);
    hpBarTick(anim, 0.08f);
    CHECK(anim.flashSlot == -1);
    CHECK(anim.shakeSec > 0.0f);
    hpBarTick(anim, 0.12f);
    CHECK(anim.shakeSec == 0.0f);
    CHECK(hpEdgeFlashAlpha(anim) == 0.0f);

    // 護盾沒了，再撞：扣紅區最左邊的亮格（紅 3 → 第 3 格），再撞一次是第 4 格
    resolveHardImpact(rs);
    hpBarObserve(anim, hpSlots(rs));
    CHECK(anim.flashSlot == 3);
    resolveHardImpact(rs);
    hpBarObserve(anim, hpSlots(rs));
    CHECK(anim.flashSlot == 4);

    // 撿到護盾：新亮起的是綠區最左邊那格；沒有受傷動態
    hpBarTick(anim, 1.0f);
    RunStats rs2{};
    rs2.hp     = 3;
    rs2.shield = 0;
    HpBarAnim a2{};
    hpBarObserve(a2, hpSlots(rs2));
    rs2.shield = 1;
    hpBarObserve(a2, hpSlots(rs2));
    CHECK(a2.gainSlot == 2);
    CHECK(a2.flashSlot == -1);
    CHECK(a2.shakeSec == 0.0f);
    CHECK(nearf(hpGainPulseProgress(a2), 0.0f));
    hpBarTick(a2, 0.3f);
    CHECK(nearf(hpGainPulseProgress(a2), 0.4f, 0.01f));   // 第一輪 0.75 秒的 0.3 秒處
    hpBarTick(a2, 0.6f);                                    // 0.9 秒：第二輪的 0.15 秒處
    CHECK(nearf(hpGainPulseProgress(a2), 0.2f, 0.01f));
    hpBarTick(a2, 0.7f);                                    // 1.6 秒 > 1.5：結束
    CHECK(a2.gainSlot == -1);
    CHECK(hpGainPulseProgress(a2) < 0.0f);
    rs2.shield = 2;
    hpBarObserve(a2, hpSlots(rs2));
    CHECK(a2.gainSlot == 1);

    // 面板抖動位移：起點與終點為 0，20% 處 -7、40% 處 +6，整段都在 ±7 px 內
    HpBarAnim sh{};
    sh.shakeSec = kPanelShakeSec;
    CHECK(nearf(hpPanelShakeOffsetPx(sh), 0.0f, 0.01f));   // 起點（shakeSec 滿）是 0
    sh.shakeSec = kPanelShakeSec * 0.8f;
    CHECK(nearf(hpPanelShakeOffsetPx(sh), -7.0f, 0.05f));
    sh.shakeSec = kPanelShakeSec * 0.6f;
    CHECK(nearf(hpPanelShakeOffsetPx(sh), 6.0f, 0.05f));
    sh.shakeSec = 0.0f;
    CHECK(hpPanelShakeOffsetPx(sh) == 0.0f);
    float maxAbs = 0.0f;
    for (int i = 0; i <= 280; ++i) {
        sh.shakeSec = kPanelShakeSec * (1.0f - static_cast<float>(i) / 280.0f);
        maxAbs = std::max(maxAbs, std::fabs(hpPanelShakeOffsetPx(sh)));
    }
    CHECK(maxAbs <= 7.001f);
    CHECK(maxAbs >= 6.9f);

    // 重開：hpBarReset 後第一次觀察不觸發（上一局的狀態不會造成誤閃）
    hpBarReset(a2);
    RunStats fresh{};
    hpBarObserve(a2, hpSlots(fresh));
    CHECK(a2.flashSlot == -1);
    CHECK(a2.gainSlot == -1);

    // 「可撞 N 次」的文字分級
    HpSlots n{};
    n.remainingHits = 5;
    CHECK(hpNeedLevel(n) == 0);
    n.remainingHits = 2;
    CHECK(hpNeedLevel(n) == 0);
    n.remainingHits = 1;
    CHECK(hpNeedLevel(n) == 1);
    n.remainingHits = 0;
    CHECK(hpNeedLevel(n) == 2);
}

// V2-1c：教學第 1 步橫條的時間軸（固定 dt 推進，十個階段依序出現，各階段秒數落在參數值 ± 一個步長）
void testTutorialBandTimeline() {
    using namespace gta::sim;

    // 不透明度曲線
    TutorialBand tb{};
    tb.phase = BandPhase::In;   tb.t = 0.0f;                   CHECK(nearf(tutorialBandAlpha(tb), 0.0f));
    tb.t = kBandFadeInSec * 0.5f;                                CHECK(nearf(tutorialBandAlpha(tb), 0.5f));
    tb.phase = BandPhase::Wait; tb.t = 3.0f;                   CHECK(nearf(tutorialBandAlpha(tb), 1.0f));
    tb.phase = BandPhase::Ok;                                    CHECK(nearf(tutorialBandAlpha(tb), 1.0f));
    tb.phase = BandPhase::Out;  tb.t = kBandFadeOutSec * 0.5f; CHECK(nearf(tutorialBandAlpha(tb), 0.5f));
    tb.phase = BandPhase::Gap;  tb.t = 0.1f;                   CHECK(nearf(tutorialBandAlpha(tb), 0.0f));

    TutorialState t{};
    resetTutorial(t);
    struct Seg { BandLine line; BandPhase phase; int ticks; };
    std::vector<Seg> segs;
    int waitTicks = 0;   // 1.2 的 Wait 已經過幾個步長
    int n = 0;
    bool advanced = false;
    while (n < 4000 && !advanced) {
        // 1.1：前 1.2 s 車速 42（達不到），之後 80；1.2：Wait 之後等 0.5 s 按 A、再等 0.3 s 按 D
        const float speed = (n < 72) ? 42.0f : 80.0f;
        float steer = 0.0f;
        if (t.band.line == BandLine::Steer && t.band.phase == BandPhase::Wait) {
            if (waitTicks >= 30 && waitTicks < 40) steer = -1.0f;
            if (waitTicks >= 48 && waitTicks < 58) steer = 1.0f;
            ++waitTicks;
        }
        advanced = stepTut(t, speed, steer);
        ++n;
        if (advanced) break;
        if (segs.empty() || segs.back().line != t.band.line || segs.back().phase != t.band.phase) {
            segs.push_back({t.band.line, t.band.phase, 0});
        }
        segs.back().ticks += 1;
    }
    CHECK(advanced);
    CHECK(t.step == TutorialStep::DriftBoost);
    CHECK(segs.size() == 10);
    if (segs.size() == 10) segs.back().ticks += 1;   // 進第 2 步的那一個步長補回 Gap

    const BandLine S = BandLine::Speed, T = BandLine::Steer;
    const BandPhase seqPhase[10] = {BandPhase::In, BandPhase::Wait, BandPhase::Ok, BandPhase::Out, BandPhase::Gap,
                                    BandPhase::In, BandPhase::Wait, BandPhase::Ok, BandPhase::Out, BandPhase::Gap};
    const BandLine seqLine[10] = {S, S, S, S, S, T, T, T, T, T};
    if (segs.size() == 10) {
        for (int i = 0; i < 10; ++i) {
            CHECK(segs[i].line == seqLine[i]);
            CHECK(segs[i].phase == seqPhase[i]);
        }
        const float sec = kTutDt;
        // 有固定秒數的階段：In 0.7、Ok 0.85、Out 0.4、Gap 0.4
        CHECK(std::fabs(segs[0].ticks * sec - kBandFadeInSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[2].ticks * sec - kBandHoldSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[3].ticks * sec - kBandFadeOutSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[4].ticks * sec - kBandGapSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[5].ticks * sec - kBandFadeInSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[7].ticks * sec - kBandHoldSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[8].ticks * sec - kBandFadeOutSec) <= sec * 1.5f);
        CHECK(std::fabs(segs[9].ticks * sec - kBandGapSec) <= sec * 1.5f);
        // 等玩家的階段：1.1 在第 72 步車速才夠（Wait 從第 ~42 步起）；1.2 在 D 按下時才轉 Ok
        CHECK(segs[1].ticks >= 29);
        CHECK(segs[1].ticks <= 31);
        CHECK(segs[6].ticks >= 48);
        CHECK(segs[6].ticks <= 50);
    }
}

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


void testFixedPoolTemplate() {
    gta::core::FixedPool<int, 4> pool;
    CHECK(pool.empty());
    CHECK(pool.push(10));
    CHECK(pool.push(20));
    CHECK(pool.push(30));
    CHECK(pool.push(40));
    CHECK(!pool.push(50));
    CHECK(pool.size() == 4);
    pool.removeIf([](int v) { return v % 20 == 0; });
    CHECK(pool.size() == 2);
}

void testRoadCoordAndLeaderboardOperators() {
    const gta::core::RoadCoord a{1.0f, 10.0f};
    const gta::core::RoadCoord b{0.5f, 5.0f};
    const gta::core::RoadCoord sum = a + b;
    const gta::core::RoadCoord expSum{1.5f, 15.0f};
    CHECK(sum == expSum);
    const gta::core::RoadCoord scaled = (a - b) * 2.0f;
    const gta::core::RoadCoord expScaled{1.0f, 10.0f};
    CHECK(scaled == expScaled);

    std::vector<gta::config::LeaderboardEntry> rows{
        {"A", "NORMAL", 5000, "T1"},
        {"B", "VILLAIN", 12000, "T2"},
        {"C", "NORMAL", 8000, "T3"}
    };
    std::sort(rows.begin(), rows.end(), std::greater<>{});
    CHECK(rows[0].score == 12000);
    CHECK(rows[2].score == 5000);
}

void testCustomExceptionHierarchy() {
    bool caughtBase = false;
    try {
        throw gta::core::SaveDataException("corrupted json");
    } catch (const gta::core::GameException& e) {
        caughtBase = (std::string(e.what()).find("SaveDataException") != std::string::npos);
    }
    CHECK(caughtBase);
}

void testViewportScaleAndVirtualMouse() {
    // 1. Native 1280x720 -> 1:1
    const auto native = gta::render::computeViewportScale(1280.0f, 720.0f);
    CHECK(std::abs(native.scale - 1.0f) < 1e-5f);
    CHECK(std::abs(native.dst.x) < 1e-5f && std::abs(native.dst.y) < 1e-5f);
    CHECK(std::abs(native.dst.w - 1280.0f) < 1e-4f && std::abs(native.dst.h - 720.0f) < 1e-4f);

    // 2. Fullscreen 16:9 (1920x1080) -> exact 1.5x, zero bars
    const auto fhd = gta::render::computeViewportScale(1920.0f, 1080.0f);
    CHECK(std::abs(fhd.scale - 1.5f) < 1e-5f);
    CHECK(std::abs(fhd.dst.x) < 1e-5f && std::abs(fhd.dst.y) < 1e-5f);
    const auto fhdCenter = gta::render::screenToVirtualPoint(fhd, 960.0f, 540.0f);
    CHECK(std::abs(fhdCenter.x - 640.0f) < 1e-4f && std::abs(fhdCenter.y - 360.0f) < 1e-4f);

    // 3. Ultrawide 21:9 (2560x1080) -> pillarbox, 320px black bar each side
    const auto uw = gta::render::computeViewportScale(2560.0f, 1080.0f);
    CHECK(std::abs(uw.scale - 1.5f) < 1e-5f);
    CHECK(std::abs(uw.dst.x - 320.0f) < 1e-4f && std::abs(uw.dst.y) < 1e-5f);
    const auto uwLeftBar = gta::render::screenToVirtualPoint(uw, 100.0f, 540.0f);
    CHECK(std::abs(uwLeftBar.x - 0.0f) < 1e-4f && std::abs(uwLeftBar.y - 360.0f) < 1e-4f);
    const auto uwCenter = gta::render::screenToVirtualPoint(uw, 1280.0f, 540.0f);
    CHECK(std::abs(uwCenter.x - 640.0f) < 1e-4f && std::abs(uwCenter.y - 360.0f) < 1e-4f);

    // 4. 4:3 (1024x768) -> letterbox, 96px black bar top/bottom
    const auto r43 = gta::render::computeViewportScale(1024.0f, 768.0f);
    CHECK(std::abs(r43.scale - 0.8f) < 1e-5f);
    CHECK(std::abs(r43.dst.x) < 1e-5f && std::abs(r43.dst.y - 96.0f) < 1e-4f);
    const auto r43BotRight = gta::render::screenToVirtualPoint(r43, 1024.0f, 672.0f);
    CHECK(std::abs(r43BotRight.x - 1280.0f) < 1e-3f && std::abs(r43BotRight.y - 720.0f) < 1e-3f);

    // 5. Degenerate minimized window (0x0) -> safe fallback without NaN/div0
    const auto zero = gta::render::computeViewportScale(0.0f, 0.0f);
    CHECK(std::abs(zero.scale - 1.0f) < 1e-5f);
}

} // namespace


void testCutsceneTimelineAndEndingBranch() {
    using namespace gta;
    const auto before = core::evaluatePanelAnim(0.2f, 0.5f, "slide", 0, 1280.0f);
    CHECK(!before.visible);
    const auto doneL = core::evaluatePanelAnim(0.90f, 0.5f, "slide", 0, 1280.0f, 0.30f);
    CHECK(doneL.visible);
    CHECK(std::abs(doneL.offsetX) < 1e-4f);
    CHECK(std::abs(doneL.alpha - 1.0f) < 1e-4f);

    const auto popDone = core::evaluatePanelAnim(0.90f, 0.5f, "pop", 3, 1280.0f, 0.30f);
    CHECK(popDone.visible);
    CHECK(std::abs(popDone.scale - 1.0f) < 1e-4f);

    config::CutsceneSequenceDef seq;
    seq.id = "opening";
    config::CutsceneNodeDef n0; n0.id = "g1"; n0.durationSec = 4.0f;
    config::CutsceneNodeDef n1; n1.id = "g2"; n1.durationSec = 3.0f;
    seq.nodes = {n0, n1};
    const auto s0 = core::evaluateSequenceAt(seq, 0.05f, 0.3f, 0.3f);
    CHECK(!s0.finished);
    CHECK(s0.nodeIndex == 0);
    CHECK(std::abs(s0.pageAlpha - 1.0f) < 1e-4f);
    CHECK(std::abs(core::nodeStartTimeSec(seq, 1) - 4.0f) < 1e-4f);
    CHECK(core::evaluateSequenceAt(seq, 7.1f, 0.3f, 0.3f).finished);

    CHECK(core::resolveEndingCutsceneId(0, 4, sim::RunOutcome::Completed, sim::GameMode::Normal).empty());
    CHECK(core::resolveEndingCutsceneId(3, 4, sim::RunOutcome::Caught, sim::GameMode::Villain).empty());
    CHECK(core::resolveEndingCutsceneId(3, 4, sim::RunOutcome::Completed, sim::GameMode::Normal) == "ending_normal");
    CHECK(core::resolveEndingCutsceneId(3, 4, sim::RunOutcome::Completed, sim::GameMode::Villain) == "ending_villain");
}

#ifdef USE_DOCTEST
TEST_CASE("CutsceneTimelineAndEndingBranch") { testCutsceneTimelineAndEndingBranch(); }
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
TEST_CASE("Event log queue: max rows, tags, lifetime and fade (V2-1a)") { testEventLogQueue(); }
TEST_CASE("Pursuit ring bearing and distance tiers (V2-1b)") { testPursuitBearingAndTier(); }
TEST_CASE("HP bar slots: red fixed, green first (V2-1d)") { testHpSlots(); }
TEST_CASE("HP bar animation: flash, shake, edge glow, shield pulse (V2-2)") { testHpBarAnim(); }
TEST_CASE("Drift release speed bonus and police push-back values (V2-3)") { testDriftReleaseValues(); }
TEST_CASE("Drift charge bar: geometry, fill, fade and effect text (V2-4)") { testDriftBar(); }
TEST_CASE("GPS progress bar and radar coordinate mapping (V2-5)") { testGpsLayout(); }
TEST_CASE("Pursuit ring bearing easing helpers (V2-6)") { testBearingEase(); }
TEST_CASE("Tutorial step-1 band timeline (V2-1c)") { testTutorialBandTimeline(); }
TEST_CASE("Score popups: lifetime, stacking, fade and bounce (B1)") { testScorePopups(); }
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
TEST_CASE("FixedPool<T, N> zero-heap template pool (M4.5)") { testFixedPoolTemplate(); }
TEST_CASE("RoadCoord & LeaderboardEntry operator overloading (M4.5)") { testRoadCoordAndLeaderboardOperators(); }
TEST_CASE("Custom GameException inheritance hierarchy (M4.5)") { testCustomExceptionHierarchy(); }
TEST_CASE("ViewportScale letterbox/pillarbox scaling and coordinate mapping") {
    using doctest::Approx;
    using gta::render::computeViewportScale;
    using gta::render::screenToVirtualPoint;

    SUBCASE("Native 16:9 (1280x720) -> 1:1 scale, zero offset") {
        const auto native = computeViewportScale(1280.0f, 720.0f);
        CHECK(native.scale == Approx(1.0f).epsilon(1e-5f));
        CHECK(native.dst.x == Approx(0.0f).epsilon(1e-5f));
        CHECK(native.dst.y == Approx(0.0f).epsilon(1e-5f));
        CHECK(native.dst.w == Approx(1280.0f).epsilon(1e-4f));
        CHECK(native.dst.h == Approx(720.0f).epsilon(1e-4f));
    }

    SUBCASE("Full HD 16:9 (1920x1080) -> 1.5x scale, zero offset") {
        const auto fhd = computeViewportScale(1920.0f, 1080.0f);
        CHECK(fhd.scale == Approx(1.5f).epsilon(1e-5f));
        CHECK(fhd.dst.x == Approx(0.0f).epsilon(1e-5f));
        CHECK(fhd.dst.y == Approx(0.0f).epsilon(1e-5f));

        const auto fhdCenter = screenToVirtualPoint(fhd, 960.0f, 540.0f);
        CHECK(fhdCenter.x == Approx(640.0f).epsilon(1e-4f));
        CHECK(fhdCenter.y == Approx(360.0f).epsilon(1e-4f));
    }

    SUBCASE("Ultrawide 21:9 (2560x1080) -> 1.5x scale, horizontal pillarbox") {
        const auto uw = computeViewportScale(2560.0f, 1080.0f);
        CHECK(uw.scale == Approx(1.5f).epsilon(1e-5f));
        CHECK(uw.dst.x == Approx(320.0f).epsilon(1e-4f));
        CHECK(uw.dst.y == Approx(0.0f).epsilon(1e-5f));

        // 左側黑邊內點擊會被 std::clamp 夾限在虛擬座標左緣 x = 0
        const auto uwLeftBar = screenToVirtualPoint(uw, 100.0f, 540.0f);
        CHECK(uwLeftBar.x == Approx(0.0f).epsilon(1e-4f));
        CHECK(uwLeftBar.y == Approx(360.0f).epsilon(1e-4f));

        // 畫面正中央 (1280, 540) 映射回虛擬中心 (640, 360)
        const auto uwCenter = screenToVirtualPoint(uw, 1280.0f, 540.0f);
        CHECK(uwCenter.x == Approx(640.0f).epsilon(1e-4f));
        CHECK(uwCenter.y == Approx(360.0f).epsilon(1e-4f));
    }

    SUBCASE("Standard 4:3 (1280x960) -> 0.8x scale, vertical letterbox") {
        // 註：1280x960 時 scale = min(1280/1280=1.0, 960/720=1.333) = 1.0；
        // 若 scale = 0.8f 且 dst.y = 96.0f，對應的實體視窗為 1024x768 (1024/1280 = 0.8, (768 - 576)/2 = 96)
        const auto r43 = computeViewportScale(1024.0f, 768.0f);
        CHECK(r43.scale == Approx(0.8f).epsilon(1e-5f));
        CHECK(r43.dst.x == Approx(0.0f).epsilon(1e-5f));
        CHECK(r43.dst.y == Approx(96.0f).epsilon(1e-4f));

        // 點擊下方黑邊區域會被夾限在虛擬右下角 (1280, 720)
        const auto r43BotRight = screenToVirtualPoint(r43, 1024.0f, 768.0f);
        CHECK(r43BotRight.x == Approx(1280.0f).epsilon(1e-3f));
        CHECK(r43BotRight.y == Approx(720.0f).epsilon(1e-3f));
    }

    SUBCASE("Zero / degenerate window dimensions fallback") {
        const auto zero = computeViewportScale(0.0f, 0.0f);
        CHECK(zero.scale == Approx(1.0f).epsilon(1e-5f));
    }
}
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
    testEventLogQueue();
    testPursuitBearingAndTier();
    testHpSlots();
    testHpBarAnim();
    testDriftReleaseValues();
    testDriftBar();
    testGpsLayout();
    testBearingEase();
    testTutorialBandTimeline();
    testScorePopups();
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
    testFixedPoolTemplate();
    testRoadCoordAndLeaderboardOperators();
    testCustomExceptionHierarchy();
    testViewportScaleAndVirtualMouse();
    testCutsceneTimelineAndEndingBranch();
    std::cout << "[PASS] All 38 pure-C++17 headless unit tests succeeded!\n";
    return 0;
}
#endif
