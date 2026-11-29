#ifdef USE_DOCTEST
  #define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
  #include <doctest/doctest.h>
#else
  #include <cmath>
  #include <iostream>
  #include <stdexcept>
  #define CHECK(expr) do { if (!(expr)) { throw std::runtime_error("CHECK failed: " #expr); } } while (0)
#endif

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
    std::cout << "[PASS] All 11 M4 pure-C++17 headless unit tests succeeded!\n";
    return 0;
}
#endif
