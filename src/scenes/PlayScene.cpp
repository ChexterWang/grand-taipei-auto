#include "scenes/PlayScene.hpp"
#include "core/CutsceneTimeline.hpp"
#include "scenes/CutsceneScene.hpp"
#include "scenes/MenuScenes.hpp"
#include "core/GameExceptions.hpp"
#include "render/RoadRenderer.hpp"
#include "render/SpriteRenderer.hpp"
#include "sim/CollisionSystem.hpp"
#include <spdlog/spdlog.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace gta::scenes {

namespace {
struct DrawableSortItem {
    entt::entity entity;
    float zRel;
    int kind; // 0=prop, 1=obstacle, 2=powerup, 3=crosswalk
};
} // namespace

PlayScene::PlayScene(app::GameContext& ctx, bool asTutorial)
    : ctx_(ctx), asTutorial_(asTutorial) {
    policeVisual_.worldWidthLanes = 0.92f;
    policeVisual_.hitboxHalfLane  = 0.35f;
    policeVisual_.sprite.path     = "assets/sprites/obs_police_pursuit.png";
    policeVisual_.sprite.frameW   = 320;
    policeVisual_.sprite.frameH   = 240;

    guaiGuaiVisual_.worldWidthLanes = 0.36f;
    guaiGuaiVisual_.hitboxHalfLane  = 0.26f;
    guaiGuaiVisual_.sprite.path     = "assets/sprites/item_guai_guai.png";
    guaiGuaiVisual_.sprite.frameW   = 96;
    guaiGuaiVisual_.sprite.frameH   = 96;

    megaphoneVisual_.worldWidthLanes = 0.36f;
    megaphoneVisual_.hitboxHalfLane  = 0.26f;
    megaphoneVisual_.sprite.path     = "assets/sprites/item_megaphone.png";
    megaphoneVisual_.sprite.frameW   = 96;
    megaphoneVisual_.sprite.frameH   = 96;
}

void PlayScene::onEnter() {
    resetStageRun();
}

void PlayScene::onExit() {
    ctx_.audio.updateGameplayLoops(false, 0.0f, false);
}

void PlayScene::logEvent(sim::LogKind kind, std::string text, std::vector<sim::LogTag> tags) {
    sim::logPush(eventLog_, kind, std::move(text), std::move(tags));
}

void PlayScene::onScoreEvent(int delta, int combo) {
    if (delta == 0) return;
    const auto anchor = ctx_.roadGeo.projectWithLUT(car_.laneX, 1.15f, frameCurveLUT_);
    render::pushScorePopup(scorePopups_, anchor.screenX, anchor.screenY - 110.0f, delta, combo);
    scoreBounceSec_      = render::kScoreBounceSec;
    scoreBounceNegative_ = (delta < 0);
}

void PlayScene::resetStageRun() {
    const int stageIdx = asTutorial_ ? 0 : ctx_.selectedStageIdx;
    const auto& st = ctx_.stageAt(stageIdx);
    ctx_.debugUi.selectedStageIdx = stageIdx;

    std::vector<sim::TrackSegment> segs;
    for (const auto& s : st.trackSegments) segs.push_back(sim::TrackSegment{s.lengthM, s.curvature});
    if (segs.empty()) segs.push_back(sim::TrackSegment{150.0f, st.curveIntensity});
    track_.setSegments(std::move(segs));

    registry_.clear();
    bullets_.clear();
    particles_.clear();
    timestep_.reset();

    car_ = sim::CarState{};
    car_.speedKmh = sim::kPlayerStartSpeedKmh;
    runStats_ = sim::RunStats{};
    runStats_.mode = asTutorial_ ? sim::GameMode::Normal : ctx_.selectedMode;
    pursuit_ = sim::PursuitState{};

    if (asTutorial_) {
        sim::resetTutorial(tutorial_);
        runStats_.megaphoneCount = 2;
    } else {
        tutorial_ = sim::TutorialState{};
    }

    isPausedHelp_       = false;
    pendingRestart_     = false;
    endingActive_       = false;
    endingTimer_        = 0.0f;
    raceCountdownSec_   = asTutorial_ ? 0.0f : 3.0f;
    goBannerSec_        = 0.0f;
    lastCountdownDigit_ = asTutorial_ ? 0 : 4;
    spawnTimer_       = 1.2f;
    crosswalkTimer_   = 11.5f;
    isRedLight_       = false;
    redLightTimer_    = 0.0f;
    propSpawnAccum_   = 0.0f;
    speedFlashTimer_  = 0.0f;
    speedCamCooldown_ = 1.5f;
    stallTimer_       = 0.0f;

    scorePopups_.clear();
    scoreBounceSec_ = 0.0f;
    sim::hpBarReset(hpAnim_);
    sim::logClear(eventLog_);
    sim::driftBarReset(driftBarAnim_);
    ringPrimed_ = false;

    const auto* propDef = ctx_.cfg.findRoadsideProp(st.sideTheme);
    const float spacing = propDef ? propDef->spacingM : 13.0f;
    const float offset  = propDef ? propDef->sideLaneOffset : 2.45f;
    for (float z = 6.0f; z <= 62.0f; z += spacing) {
        for (float side : {-1.0f, 1.0f}) {
            auto e = registry_.create();
            registry_.emplace<TransformRoad>(e, core::RoadCoord{side * offset, z}, 0.0f);
            registry_.emplace<RoadsidePropComp>(e, st.sideTheme);
        }
    }

    frameCurveLUT_ = ctx_.roadGeo.buildCurveLUT(track_, car_.distanceM, ctx_.debugUi.manualCurveBias);
    if (!asTutorial_) {
        logEvent(sim::LogKind::Info, TextFormat("出發 Stage %d：%s", st.order, st.name.c_str()));
    }
}

sim::CarInput PlayScene::gatherInput() const {
    sim::CarInput in{};
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  in.steer -= 1.0f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) in.steer += 1.0f;
    in.accel = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
    in.brake = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
    in.drift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    return in;
}

void PlayScene::triggerMegaphone() {
    if (runStats_.megaphoneCount <= 0) return;
    if (!tutorial_.active) runStats_.megaphoneCount--;
    ctx_.audio.playMegaphone();
    car_.shakeTimer = 0.22f;
    bullets_.clear();

    std::vector<entt::entity> blasted;
    for (auto e : registry_.view<const TransformRoad, const ObstacleComp>()) {
        const auto& tr = registry_.get<const TransformRoad>(e);
        const auto& ob = registry_.get<const ObstacleComp>(e);
        if (ob.isHard && tr.pos.zRel > 0.0f && tr.pos.zRel < 45.0f && std::abs(tr.pos.laneX - car_.laneX) < 0.95f) {
            blasted.push_back(e);
        }
    }
    for (auto e : blasted) registry_.destroy(e);

    if (pursuit_.active) {
        sim::pushBackPolice(pursuit_, 20.0f);
        logEvent(sim::LogKind::Info, "大聲公發動", {{"校警退 20 m", sim::LogTagTone::Grey}});
        if (sim::notifyTutorialMegaphoneHitPolice(tutorial_)) {
            pursuit_.active = false;
            pursuit_.phase  = sim::PursuitPhase::Inactive;
            ctx_.audio.playPowerup();
        }
    } else {
        logEvent(sim::LogKind::Info, "大聲公發動", {{blasted.empty() ? "清空彈幕" : "震飛違停", sim::LogTagTone::Grey}});
    }
}

void PlayScene::beginEndingSequence(sim::RunOutcome outcome) {
    runStats_.outcome   = outcome;
    runStats_.distanceM = car_.distanceM;
    const bool isWin    = (outcome == sim::RunOutcome::Completed);
    ctx_.lastRunStats   = runStats_;
    ctx_.lastTitleBadge = sim::computeDrivingTitle(runStats_, isWin);

    if (isWin) ctx_.audio.playStageClear();
    else ctx_.audio.playCrash();

    if (!tutorial_.active) {
        const auto& st = ctx_.stageAt(ctx_.selectedStageIdx);
        if (isWin && ctx_.selectedStageIdx >= ctx_.profile.unlockedMaxStageIdx &&
            ctx_.selectedStageIdx < static_cast<int>(ctx_.cfg.stages.size()) - 1) {
            ctx_.profile.unlockedMaxStageIdx = ctx_.selectedStageIdx + 1;
        }
        ctx_.profile.lastPlayerId = (std::strlen(ctx_.playerIdBuf) > 0) ? std::string(ctx_.playerIdBuf) : "無名車神";
        config::LeaderboardIO::recordScore(ctx_.profile, st.id, config::LeaderboardEntry{
            ctx_.profile.lastPlayerId,
            ctx_.selectedMode == sim::GameMode::Villain ? "VILLAIN" : "NORMAL",
            runStats_.score,
            ctx_.lastTitleBadge
        });
        try {
            ctx_.leaderboardIO.saveOrThrow(ctx_.profile);
        } catch (const core::SaveDataException& e) {
            spdlog::error("{}", e.what());
        }
    }

    endingActive_   = true;
    endingTimer_    = 1.65f;
    scorePopups_.clear();
    scoreBounceSec_ = 0.0f;
}

void PlayScene::updateTutorialTriggers(const sim::CarInput& input, float fdt) {
    if (!tutorial_.active) return;
    if (sim::tickTutorial(tutorial_, fdt)) {
        ctx_.audio.playPowerup();
    }
    sim::notifyTutorialSpeed(tutorial_, car_.speedKmh);
    sim::notifyTutorialSteer(tutorial_, input.steer);

    const bool stepIntroDone = (tutorial_.clearSec <= 0.0f);
    if (stepIntroDone && tutorial_.step == sim::TutorialStep::MegaphonePursuit && !tutorial_.spawnedStepObj) {
        tutorial_.spawnedStepObj = true;
        runStats_.megaphoneCount = std::max(1, runStats_.megaphoneCount);
        sim::forceOvertakingPursuit(pursuit_, car_.laneX);
    }
    if (tutorial_.step == sim::TutorialStep::MegaphonePursuit && pursuit_.active) {
        pursuit_.distanceBehindM = std::clamp(pursuit_.distanceBehindM, 3.5f, 6.5f);
    }
    if (stepIntroDone && tutorial_.step == sim::TutorialStep::RedLightYield && !tutorial_.spawnedStepObj) {
        tutorial_.spawnedStepObj = true;
        isRedLight_    = true;
        redLightTimer_ = 14.0f;
        auto e = registry_.create();
        registry_.emplace<TransformRoad>(e, core::RoadCoord{0.0f, 36.0f}, 0.0f);
        registry_.emplace<CrosswalkComp>(e, false);
    }
}

void PlayScene::updateSpawners(float deltaDist, float fdt) {
    const auto& stage   = ctx_.stageAt(tutorial_.active ? 0 : ctx_.selectedStageIdx);
    const auto* propDef = ctx_.cfg.findRoadsideProp(stage.sideTheme);
    const float spacing = propDef ? propDef->spacingM : 13.0f;
    const float sideOff = propDef ? propDef->sideLaneOffset : 2.45f;

    propSpawnAccum_ += deltaDist;
    if (propSpawnAccum_ >= spacing) {
        propSpawnAccum_ -= spacing;
        for (float side : {-1.0f, 1.0f}) {
            auto e = registry_.create();
            registry_.emplace<TransformRoad>(e, core::RoadCoord{side * sideOff, 62.0f}, 0.0f);
            registry_.emplace<RoadsidePropComp>(e, stage.sideTheme);
        }
    }

    if (tutorial_.active && tutorial_.step != sim::TutorialStep::FreePractice) return;

    spawnTimer_ -= fdt;
    if (spawnTimer_ > 0.0f) return;
    spawnTimer_ = stage.spawnIntervalSec * (0.72f + 0.48f * static_cast<float>(GetRandomValue(0, 100)) / 100.0f);

    const float lanes[4] = {-1.5f, -0.5f, 0.5f, 1.5f};
    const float lx = lanes[GetRandomValue(0, 3)];
    const int roll = GetRandomValue(0, 99);

    if (roll < 18) {
        auto e = registry_.create();
        registry_.emplace<TransformRoad>(e, core::RoadCoord{lx, 58.0f}, 0.0f);
        const int pPick = GetRandomValue(0, 99);
        registry_.emplace<PowerupComp>(e, (pPick < 45) ? "guai_guai" : (pPick < 85 ? "megaphone" : "ambulance_star"));
    } else if (roll < 64) {
        const int sPick = GetRandomValue(0, 3);
        auto e = registry_.create();
        sim::ObstacleMotionState m{};
        m.laneX = lx; m.baseLaneX = lx; m.zRel = 60.0f;
        ObstacleComp ob{};
        ob.isHard = false;
        if (sPick == 0) {
            ob.defId = "ntu_bike"; ob.state = "idle"; m.pattern = sim::MotionPattern::BikeWeave; m.speedZ = 5.5f;
        } else if (sPick == 1) {
            ob.defId = "jaywalker"; ob.state = "idle"; m.pattern = sim::MotionPattern::CrossRoad;
            m.lateralVx = (GetRandomValue(0, 1) == 0 ? 1.0f : -1.0f) * 0.55f;
        } else if (sPick == 2) {
            ob.defId = "cat_three_state"; ob.isProtectedAnimal = true; ob.state = "calm";
            m.pattern = sim::MotionPattern::CrossRoad;
            m.lateralVx = (GetRandomValue(0, 1) == 0 ? 1.0f : -1.0f) * 0.72f;
        } else {
            ob.defId = "blue_magpie"; ob.isProtectedAnimal = true; ob.state = "idle";
            m.pattern = sim::MotionPattern::MagpieSwoop; m.speedZ = 3.0f;
        }
        ob.motion = m;
        registry_.emplace<TransformRoad>(e, core::RoadCoord{lx, 60.0f}, m.speedZ);
        registry_.emplace<ObstacleComp>(e, std::move(ob));
    } else {
        const bool isBus = (GetRandomValue(0, 1) == 0);
        auto e = registry_.create();
        sim::ObstacleMotionState m{};
        m.laneX = lx; m.baseLaneX = lx; m.zRel = 62.0f;
        m.pattern = isBus ? sim::MotionPattern::TrafficLane : sim::MotionPattern::Static;
        m.speedZ  = isBus ? 9.0f : 0.0f;
        ObstacleComp ob{};
        ob.defId = isBus ? "campus_bus" : "illegal_truck";
        ob.isHard = true; ob.state = "idle"; ob.motion = m;
        registry_.emplace<TransformRoad>(e, core::RoadCoord{lx, 62.0f}, m.speedZ);
        registry_.emplace<ObstacleComp>(e, std::move(ob));
    }
}

bool PlayScene::updateEntitiesAndCollisions(float deltaDist, float fdt) {
    using sim::LogKind;
    using sim::LogTag;
    using sim::LogTagTone;
    std::vector<entt::entity> toDestroy;
    bool runEnded = false;

    for (auto e : registry_.view<TransformRoad>()) {
        auto& tr = registry_.get<TransformRoad>(e);

        if (auto* ob = registry_.try_get<ObstacleComp>(e)) {
            sim::stepObstacleMotion(ob->motion, deltaDist, car_.laneX, ob->state, fdt);
            tr.pos = core::RoadCoord{ob->motion.laneX, ob->motion.zRel};

            const auto* def = ctx_.cfg.findObstacle(ob->defId);
            const float obsHalf = def ? def->visual.hitboxHalfLane : 0.35f;

            if (!ob->hit) {
                const auto outcome = sim::evaluateObstacleContact(sim::ObstacleContactInput{
                    car_.laneX, ctx_.cfg.playerVisual.hitboxHalfLane,
                    tr.pos.laneX, obsHalf, tr.pos.zRel, 0.36f, ob->grazed
                });

                if (outcome == sim::ContactOutcome::Graze) {
                    ob->grazed = true;
                    ctx_.audio.playGraze();
                    runStats_.grazeCount++;
                    runStats_.combo++;
                    const int base = (runStats_.mode == sim::GameMode::Normal) ? 150 : 50;
                    const int pts  = base * std::min(5, 1 + runStats_.combo / 3);
                    runStats_.score += pts;
                    const auto tmpLut = ctx_.roadGeo.buildCurveLUT(track_, car_.distanceM, ctx_.debugUi.manualCurveBias);
                    const auto pProj = ctx_.roadGeo.projectWithLUT(car_.laneX, 1.15f, tmpLut);
                    particles_.emitGrazeBurst(pProj.screenX, pProj.screenY - 50.0f);
                    onScoreEvent(pts, runStats_.combo);
                    logEvent(LogKind::Gain, TextFormat("擦彈 x%d", runStats_.combo), {{TextFormat("+%d", pts), LogTagTone::Gold}});
                } else if (outcome == sim::ContactOutcome::Hit) {
                    ob->hit = true;
                    if (runStats_.invincibleTimer > 0.0f || tutorial_.active) {
                        ctx_.audio.playPowerup();
                        logEvent(LogKind::Info, tutorial_.active ? "練習模式：無傷" : "無敵撞飛障礙");
                        toDestroy.push_back(e);
                    } else if (ob->isHard) {
                        ctx_.audio.playCrash();
                        car_.hitstopTimer = 0.075f;
                        car_.shakeTimer   = 0.25f;
                        car_.speedKmh     = std::max(18.0f, car_.speedKmh * 0.45f);
                        const auto imp = sim::resolveHardImpact(runStats_);
                        const std::string obName = def ? def->name : std::string("障礙");
                        if (imp.shieldAbsorbed) logEvent(LogKind::Loss, "撞上" + obName, {{"護盾 -1", LogTagTone::Green}});
                        else                    logEvent(LogKind::Loss, "撞上" + obName, {{"耐久 -1", LogTagTone::Red}});
                        toDestroy.push_back(e);
                        if (imp.gameOver) {
                            beginEndingSequence(sim::RunOutcome::Crashed);
                            runEnded = true;
                            break;
                        }
                    } else {
                        ctx_.audio.playCrash();
                        car_.shakeTimer = 0.14f;
                        car_.speedKmh  *= (1.0f - (def ? def->speedLossPct : 0.18f));
                        const int scoreBefore = runStats_.score;
                        const auto imp = sim::resolveSoftImpact(runStats_, ob->isProtectedAnimal, def ? def->bounty : 600);
                        const int softDelta = runStats_.score - scoreBefore;
                        onScoreEvent(softDelta, runStats_.mode == sim::GameMode::Villain ? runStats_.combo : 0);
                        sim::addWantedHeat(pursuit_, imp.wantedHeat);
                        if (runStats_.mode == sim::GameMode::Villain) {
                            logEvent(LogKind::Gain, TextFormat("惡棍連擊 x%d", runStats_.combo), {{TextFormat("+%d", softDelta), LogTagTone::Gold}});
                        } else {
                            std::vector<LogTag> tags;
                            if (softDelta < 0) tags.push_back({TextFormat("%d 分", softDelta), LogTagTone::Red});
                            tags.push_back({TextFormat("-$%d", imp.fineDelta), LogTagTone::Orange});
                            logEvent(LogKind::Loss, std::string("撞到") + (def ? def->name : std::string("障礙")), std::move(tags));
                        }
                    }
                }
            }
            if (ob->defId == "cat_three_state") {
                ob->state = sim::updateThreeStateCatAI(ob->state, tr.pos.zRel, ob->hit);
            }
        } else {
            tr.pos.zRel -= std::max(0.0f, deltaDist - tr.speedZ * fdt);

            if (auto* pw = registry_.try_get<PowerupComp>(e)) {
                if (tr.pos.zRel > 0.7f && tr.pos.zRel < 2.2f && std::abs(tr.pos.laneX - car_.laneX) < 0.50f) {
                    ctx_.audio.playPowerup();
                    if (pw->type == "guai_guai") {
                        const int before = runStats_.shield;
                        runStats_.shield = std::min(3, runStats_.shield + 1);
                        logEvent(LogKind::Shield, "獲得綠色乖乖", {{runStats_.shield > before ? "護盾 +1" : "護盾已滿", LogTagTone::Green}});
                    } else if (pw->type == "megaphone") {
                        runStats_.megaphoneCount = std::min(3, runStats_.megaphoneCount + 1);
                        logEvent(LogKind::Info, "獲得大聲公", {{TextFormat("x%d", runStats_.megaphoneCount), LogTagTone::Grey}});
                    } else {
                        runStats_.invincibleTimer = 7.0f;
                        logEvent(LogKind::Info, "無敵鳴笛啟動", {{"7 秒", LogTagTone::Grey}});
                    }
                    toDestroy.push_back(e);
                }
            } else if (auto* cw = registry_.try_get<CrosswalkComp>(e)) {
                if (!cw->resolved && tr.pos.zRel < 7.0f && tr.pos.zRel > 0.8f) {
                    if (isRedLight_ && car_.speedKmh < 12.0f) {
                        cw->resolved = true;
                        ctx_.audio.playPowerup();
                        if (sim::notifyTutorialRedLightYield(tutorial_)) {
                            isRedLight_ = false;
                        } else if (runStats_.mode == sim::GameMode::Normal) {
                            runStats_.score += 1000;
                            onScoreEvent(1000);
                            const int before = runStats_.shield;
                            runStats_.shield = std::min(3, runStats_.shield + 1);
                            logEvent(LogKind::Gain, "完美紅燈停讓行人",
                                     {{"+1000", LogTagTone::Gold},
                                      {runStats_.shield > before ? "護盾 +1" : "護盾已滿", LogTagTone::Green}});
                        }
                    } else if (!tutorial_.active && isRedLight_ && car_.speedKmh > 32.0f && tr.pos.zRel < 2.2f) {
                        cw->resolved = true;
                        ctx_.audio.playCamera();
                        runStats_.tickets++;
                        runStats_.finesNtd += 3600;
                        sim::addWantedHeat(pursuit_, 35.0f);
                        logEvent(LogKind::Loss, "闖紅燈未禮讓行人", {{"罰單 -$3600", LogTagTone::Orange}});
                    }
                }
                if (tutorial_.active && tutorial_.step == sim::TutorialStep::RedLightYield && tr.pos.zRel < -1.0f && !cw->resolved) {
                    tutorial_.spawnedStepObj = false;
                }
            }
        }

        if (tr.pos.zRel < -2.0f) toDestroy.push_back(e);
    }

    for (auto e : toDestroy) {
        if (registry_.valid(e)) registry_.destroy(e);
    }
    return runEnded;
}

void PlayScene::updateBullets(float deltaDist, float fdt) {
    for (auto& b : bullets_) {
        b.pos += core::RoadCoord{b.vx * fdt, -(deltaDist * 0.5f + b.vz * fdt)};
    }
    bullets_.removeIf([&](const BulletComp& b) {
        if (b.pos.zRel > 0.8f && b.pos.zRel < 1.9f && std::abs(b.pos.laneX - car_.laneX) < 0.34f &&
            runStats_.invincibleTimer <= 0.0f && !tutorial_.active) {
            ctx_.audio.playCrash();
            const float before = car_.speedKmh;
            car_.speedKmh   = std::max(14.0f, car_.speedKmh - 12.0f);
            car_.shakeTimer = 0.12f;
            std::vector<sim::LogTag> tags;
            if (before - car_.speedKmh >= 0.5f) {
                tags.push_back({TextFormat("車速 -%.0f km/h", before - car_.speedKmh), sim::LogTagTone::Red});
            }
            logEvent(sim::LogKind::Loss, "被校警彈幕擊中", std::move(tags));
            return true;
        }
        return b.pos.zRel < -1.0f || std::abs(b.pos.laneX) > 2.6f;
    });
}

void PlayScene::stepSimulation(const sim::CarInput& rawInput, float fdt) {
    using sim::LogKind;
    using sim::LogTag;
    using sim::LogTagTone;
    const auto& stage = ctx_.stageAt(tutorial_.active ? 0 : ctx_.selectedStageIdx);

    runStats_.elapsedSec += fdt;
    if (runStats_.invincibleTimer > 0.0f) runStats_.invincibleTimer = std::max(0.0f, runStats_.invincibleTimer - fdt);
    if (speedFlashTimer_ > 0.0f) speedFlashTimer_ = std::max(0.0f, speedFlashTimer_ - fdt);
    if (speedCamCooldown_ > 0.0f) speedCamCooldown_ = std::max(0.0f, speedCamCooldown_ - fdt);

    ctx_.debugUi.trackSample = track_.sampleAt(car_.distanceM);
    const float localCurvature = ctx_.debugUi.trackSample.curvature + ctx_.debugUi.manualCurveBias;

    updateTutorialTriggers(rawInput, fdt);

    sim::CarInput input = rawInput;
    if (runStats_.invincibleTimer > 0.0f) input.accel = true;

    const float prevDist = car_.distanceM;
    const auto stepRes = sim::stepCarPhysics(car_, input, ctx_.cfg.physics, localCurvature, fdt);
    const float deltaDist = std::max(0.0f, car_.distanceM - prevDist);

    if (!tutorial_.active && runStats_.mode == sim::GameMode::Normal && car_.hitstopTimer <= 0.0f) {
        runStats_.score += static_cast<int>(car_.speedKmh * fdt * 0.75f);
    }

    if (stepRes.releasedBoost != sim::DriftTier::None) {
        const int tier = static_cast<int>(stepRes.releasedBoost);
        ctx_.audio.playBoost(tier);
        const float pushM = sim::driftReleasePushBackM(stepRes.releasedBoost);
        const bool policeWasChasing = pursuit_.active;
        sim::pushBackPolice(pursuit_, pushM);

        std::vector<LogTag> tags;
        tags.push_back({TextFormat("+%.0f km/h", sim::driftReleaseSpeedBonusKmh(stepRes.releasedBoost)), LogTagTone::Gold});
        if (policeWasChasing) {
            tags.push_back({(pushM == std::floor(pushM)) ? TextFormat("校警退 %.0f m", pushM)
                                                         : TextFormat("校警退 %.1f m", pushM), LogTagTone::Grey});
        }
        logEvent(tier == 3 ? LogKind::DriftPink : (tier == 2 ? LogKind::DriftOrange : LogKind::DriftBlue),
                 tier == 3 ? "飄移加速（粉）" : (tier == 2 ? "飄移加速（橘）" : "飄移加速（藍）"), std::move(tags));

        if (sim::notifyTutorialDriftBoost(tutorial_)) {
            ctx_.audio.playPowerup();
        }
    }

    if (stepRes.emitDriftSparks) {
        const auto tmpLut = ctx_.roadGeo.buildCurveLUT(track_, car_.distanceM, ctx_.debugUi.manualCurveBias);
        const auto pProj = ctx_.roadGeo.projectWithLUT(car_.laneX, 1.15f, tmpLut);
        Color sparkCol = SKYBLUE;
        if (car_.driftTier == sim::DriftTier::Pink) sparkCol = Color{244, 114, 182, 255};
        else if (car_.driftTier == sim::DriftTier::Orange) sparkCol = ORANGE;
        particles_.emitDriftSparks(pProj.screenX - 68.0f, pProj.screenY - 6.0f, sparkCol, input.steer);
        particles_.emitDriftSparks(pProj.screenX + 68.0f, pProj.screenY - 6.0f, sparkCol, input.steer);
    }

    if (!tutorial_.active && runStats_.invincibleTimer <= 0.0f && speedCamCooldown_ <= 0.0f &&
        car_.speedKmh > stage.speedLimitKmh + 8.0f && GetRandomValue(0, 1000) < 10) {
        speedCamCooldown_ = 4.0f;
        speedFlashTimer_  = 0.25f;
        ctx_.audio.playCamera();
        runStats_.tickets++;
        const int fine = (runStats_.mode == sim::GameMode::Villain) ? 2400 : 1800;
        runStats_.finesNtd += fine;
        sim::addWantedHeat(pursuit_, 24.0f);
        logEvent(LogKind::Loss, "超速測速照相", {{"罰單 +1", LogTagTone::Red}, {TextFormat("-$%d", fine), LogTagTone::Orange}});
    }

    if (!tutorial_.active) {
        crosswalkTimer_ -= fdt;
        if (crosswalkTimer_ <= 0.0f) {
            crosswalkTimer_ = 19.0f;
            isRedLight_     = true;
            redLightTimer_  = 4.5f;
            auto e = registry_.create();
            registry_.emplace<TransformRoad>(e, core::RoadCoord{0.0f, 52.0f}, 0.0f);
            registry_.emplace<CrosswalkComp>(e, false);
            logEvent(LogKind::Info, "前方斑馬線紅燈：減速停讓");
        }
    }
    if (isRedLight_) {
        redLightTimer_ -= fdt;
        if (redLightTimer_ <= 0.0f) isRedLight_ = false;
    }

    const auto pRes = sim::stepPursuit(pursuit_, car_.speedKmh, car_.laneX, stage.speedLimitKmh,
                                       runStats_.mode == sim::GameMode::Villain, fdt);
    if (pRes.firePoliceShot && !tutorial_.active) {
        bullets_.push(BulletComp{core::RoadCoord{pursuit_.policeLaneX, 34.0f}, (car_.laneX - pursuit_.policeLaneX) * 0.4f, 15.0f, RED});
    }
    if (pRes.escapedPursuit && !tutorial_.active) {
        ctx_.audio.playPowerup();
        runStats_.score += 800;
        onScoreEvent(800);
        logEvent(LogKind::Gain, "成功甩開追捕校警", {{"+800", LogTagTone::Gold}});
    }
    if (pRes.caughtPlayer && !tutorial_.active && runStats_.invincibleTimer <= 0.0f) {
        runStats_.tickets++;
        runStats_.finesNtd += 3000;
        beginEndingSequence(sim::RunOutcome::Caught);
        return;
    }

    updateSpawners(deltaDist, fdt);
    if (updateEntitiesAndCollisions(deltaDist, fdt)) return;
    updateBullets(deltaDist, fdt);

    if (!tutorial_.active && runStats_.elapsedSec > 3.0f && car_.speedKmh <= 0.8f && !input.accel && !isRedLight_) {
        stallTimer_ += fdt;
        if (stallTimer_ >= 2.5f) {
            beginEndingSequence(sim::RunOutcome::Stalled);
            return;
        }
    } else {
        stallTimer_ = 0.0f;
    }

    if (!tutorial_.active && car_.distanceM >= stage.targetDistanceM) {
        beginEndingSequence(sim::RunOutcome::Completed);
        return;
    }

    particles_.update(fdt);
    render::stepScorePopups(scorePopups_, fdt);
    if (scoreBounceSec_ > 0.0f) scoreBounceSec_ = std::max(0.0f, scoreBounceSec_ - fdt);
    sim::logTick(eventLog_, fdt);
}

void PlayScene::update(float dt) {
    if (IsKeyPressed(KEY_F1)) ctx_.debugUi.visible = !ctx_.debugUi.visible;

    if (pendingRestart_) {
        pendingRestart_ = false;
        resetStageRun();
        return;
    }

    if (endingActive_) {
        ctx_.audio.updateGameplayLoops(false, 0.0f, false);
        endingTimer_ -= dt;
        if (endingTimer_ <= 0.0f || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
            const std::string endingId = core::resolveEndingCutsceneId(
                ctx_.selectedStageIdx, static_cast<int>(ctx_.cfg.stages.size()),
                runStats_.outcome, runStats_.mode);
            if (!endingId.empty() && ctx_.cfg.findCutscene(endingId)) {
                ctx_.scenes.requestTransition(std::make_unique<CutsceneScene>(
                    ctx_, endingId, [&ctx = ctx_]() { return std::make_unique<ResultScene>(ctx); }));
            } else {
                ctx_.scenes.requestTransition(std::make_unique<ResultScene>(ctx_));
            }
        }
        return;
    }

    if (IsKeyPressed(KEY_H) || IsKeyPressed(KEY_ESCAPE)) {
        isPausedHelp_ = !isPausedHelp_;
    }

    if (isPausedHelp_) {
        ctx_.audio.updateGameplayLoops(false, 0.0f, false);
        return;
    }

    if (raceCountdownSec_ > 0.0f) {
        ctx_.audio.updateGameplayLoops(false, 0.0f, false);
        raceCountdownSec_ -= dt;
        const int digit = static_cast<int>(std::ceil(std::max(0.0f, raceCountdownSec_)));
        if (digit > 0 && digit != lastCountdownDigit_) {
            lastCountdownDigit_ = digit;
            ctx_.audio.playPowerup();
        }
        if (raceCountdownSec_ <= 0.0f) {
            raceCountdownSec_   = 0.0f;
            goBannerSec_        = 0.65f;
            lastCountdownDigit_ = 0;
            ctx_.audio.playBoost(2);
        }
        frameCurveLUT_ = ctx_.roadGeo.buildCurveLUT(track_, car_.distanceM, ctx_.debugUi.manualCurveBias);
        return;
    }

    if (goBannerSec_ > 0.0f) {
        goBannerSec_ = std::max(0.0f, goBannerSec_ - dt);
    }

    ctx_.audio.updateGameplayLoops(true, car_.speedKmh, pursuit_.active);

    if (IsKeyPressed(KEY_SPACE)) triggerMegaphone();

    const auto input = gatherInput();
    const int steps = timestep_.accumulate(dt);
    const float fdt = static_cast<float>(timestep_.stepSeconds());
    for (int s = 0; s < steps && !endingActive_; ++s) {
        stepSimulation(input, fdt);
    }

    // Teammate V2 HUD frame-rate animations
    sim::hpBarObserve(hpAnim_, sim::hpSlots(runStats_));
    sim::hpBarTick(hpAnim_, dt);
    sim::driftBarTick(driftBarAnim_, car_.driftTimer, car_.driftTier, dt);
    if (!pursuit_.active) {
        ringPrimed_ = false;
    } else {
        const float ringTarget = sim::pursuitBearingDeg(pursuit_, car_.laneX);
        ringAngleDeg_ = ringPrimed_ ? sim::easeBearingDeg(ringAngleDeg_, ringTarget, dt) : ringTarget;
        ringPrimed_   = true;
    }

    frameCurveLUT_ = ctx_.roadGeo.buildCurveLUT(track_, car_.distanceM, ctx_.debugUi.manualCurveBias);
}

std::vector<render::GpsMarker> PlayScene::collectGpsMarkers() const {
    std::vector<render::GpsMarker> markers;
    markers.reserve(32);
    for (auto e : registry_.view<const TransformRoad, const ObstacleComp>()) {
        const auto& tr = registry_.get<const TransformRoad>(e);
        const auto& ob = registry_.get<const ObstacleComp>(e);
        markers.push_back(render::GpsMarker{tr.pos.laneX, tr.pos.zRel, ob.isHard ? 1 : 0});
    }
    for (auto e : registry_.view<const TransformRoad, const PowerupComp>()) {
        const auto& tr = registry_.get<const TransformRoad>(e);
        markers.push_back(render::GpsMarker{tr.pos.laneX, tr.pos.zRel, 2});
    }
    return markers;
}

void PlayScene::renderWorld() {
    const auto& stage = ctx_.stageAt(tutorial_.active ? 0 : ctx_.selectedStageIdx);
    const float shakeX = (!endingActive_ && car_.shakeTimer > 0.0f) ? static_cast<float>(GetRandomValue(-8, 8)) : 0.0f;
    const float shakeY = (!endingActive_ && car_.shakeTimer > 0.0f) ? static_cast<float>(GetRandomValue(-6, 6)) : 0.0f;

    Camera2D shakeCam{};
    shakeCam.offset = Vector2{shakeX, shakeY};
    shakeCam.zoom   = 1.0f;
    BeginMode2D(shakeCam);

    render::drawOutRunRoadLUT(ctx_.assets, ctx_.bgLayout(), ctx_.bgParams(), ctx_.roadGeo, stage,
                              car_.distanceM, frameCurveLUT_, !tutorial_.active,
                              stage.targetDistanceM - car_.distanceM, ctx_.cfg.findSkyline(stage.sideTheme));

    std::vector<DrawableSortItem> drawList;
    drawList.reserve(128);
    for (auto e : registry_.view<const TransformRoad, const CrosswalkComp>()) {
        const float z = registry_.get<const TransformRoad>(e).pos.zRel;
        if (z > 0.5f && z <= 62.0f) drawList.push_back({e, z, 3});
    }
    for (auto e : registry_.view<const TransformRoad, const ObstacleComp>()) {
        const float z = registry_.get<const TransformRoad>(e).pos.zRel;
        if (z > 0.5f && z <= 62.0f) drawList.push_back({e, z, 1});
    }
    for (auto e : registry_.view<const TransformRoad, const PowerupComp>()) {
        const float z = registry_.get<const TransformRoad>(e).pos.zRel;
        if (z > 0.5f && z <= 62.0f) drawList.push_back({e, z, 2});
    }
    if (ctx_.debugUi.enableRoadProps) {
        for (auto e : registry_.view<const TransformRoad, const RoadsidePropComp>()) {
            const float z = registry_.get<const TransformRoad>(e).pos.zRel;
            if (z > 0.6f && z <= 62.0f) drawList.push_back({e, z, 0});
        }
    }
    std::sort(drawList.begin(), drawList.end(),
              [](const DrawableSortItem& a, const DrawableSortItem& b) { return a.zRel > b.zRel; });

    for (const auto& item : drawList) {
        const auto& tr = registry_.get<const TransformRoad>(item.entity);
        const auto proj = ctx_.roadGeo.projectWithLUT(tr.pos.laneX, tr.pos.zRel, frameCurveLUT_);

        if (item.kind == 3) {
            for (int k = -4; k <= 4; ++k) {
                DrawRectangle(static_cast<int>(proj.screenX + k * (proj.roadW / 9.0f) - 10.0f * proj.scale),
                              static_cast<int>(proj.screenY - 14.0f * proj.scale),
                              static_cast<int>(20.0f * proj.scale),
                              static_cast<int>(28.0f * proj.scale),
                              isRedLight_ ? Color{255, 220, 220, 235} : Color{255, 255, 255, 210});
            }
        } else if (item.kind == 0) {
            const auto& prop = registry_.get<const RoadsidePropComp>(item.entity);
            if (const auto* propDef = ctx_.cfg.findRoadsideProp(prop.themeId)) {
                render::SpriteDrawOptions opts;
                opts.drawGroundShadow = true;
                render::drawRoadSprite(ctx_.assets, propDef->visual, proj, opts);
            }
        } else if (item.kind == 2) {
            const auto& pw = registry_.get<const PowerupComp>(item.entity);
            render::SpriteDrawOptions opts;
            opts.drawGroundShadow = true;
            if (pw.type == "guai_guai") {
                opts.fallbackColor = GREEN;
                render::drawRoadSprite(ctx_.assets, guaiGuaiVisual_, proj, opts);
            } else if (pw.type == "megaphone") {
                opts.fallbackColor = GOLD;
                render::drawRoadSprite(ctx_.assets, megaphoneVisual_, proj, opts);
            } else {
                DrawCircle(static_cast<int>(proj.screenX), static_cast<int>(proj.screenY - 24 * proj.scale),
                           std::max(8.0f, 22.0f * proj.scale), Color{56, 189, 248, 255});
                DrawCircleLines(static_cast<int>(proj.screenX), static_cast<int>(proj.screenY - 24 * proj.scale),
                                std::max(10.0f, 26.0f * proj.scale), WHITE);
            }
        } else {
            const auto& ob = registry_.get<const ObstacleComp>(item.entity);
            if (const auto* def = ctx_.cfg.findObstacle(ob.defId)) {
                render::SpriteDrawOptions opts;
                opts.stateName       = ob.state;
                opts.fallbackColor   = assets::parseHexColor(def->colorHex);
                opts.debugLabel      = def->name;
                opts.showDebugBounds = ctx_.debugUi.showDebugBounds;
                render::drawRoadSprite(ctx_.assets, def->visual, proj, opts);
            }
        }
    }

    for (const auto& b : bullets_) {
        if (b.pos.zRel > 0.5f && b.pos.zRel < 60.0f) {
            const auto bp = ctx_.roadGeo.projectWithLUT(b.pos.laneX, b.pos.zRel, frameCurveLUT_);
            const float r = std::max(5.0f, 13.0f * bp.scale);
            DrawCircle(static_cast<int>(bp.screenX), static_cast<int>(bp.screenY - 16 * bp.scale), r, b.color);
            DrawCircle(static_cast<int>(bp.screenX), static_cast<int>(bp.screenY - 16 * bp.scale), r * 0.45f, WHITE);
        }
    }

    const bool policeAhead = pursuit_.active &&
        (pursuit_.phase == sim::PursuitPhase::Intercepting ||
         (pursuit_.phase == sim::PursuitPhase::Overtaking && pursuit_.policeRenderZRel > 1.15f));
    if (policeAhead) {
        const auto polProj = ctx_.roadGeo.projectWithLUT(pursuit_.policeLaneX, pursuit_.policeRenderZRel, frameCurveLUT_);
        render::SpriteDrawOptions polOpts;
        polOpts.drawGroundShadow = true;
        render::drawRoadSprite(ctx_.assets, policeVisual_, polProj, polOpts);
        const Color sCol = (static_cast<int>(pursuit_.sirenPhase) % 2 == 0) ? RED : BLUE;
        DrawCircle(static_cast<int>(polProj.screenX), static_cast<int>(polProj.screenY - 165 * polProj.scale), 14 * polProj.scale, Fade(sCol, 0.7f));
    }

    {
        const auto pProj = ctx_.roadGeo.projectWithLUT(car_.laneX, 1.15f, frameCurveLUT_);
        render::SpriteDrawOptions pOpts;
        pOpts.stateName       = "idle";
        pOpts.rotationDeg     = car_.bodyRollDeg;
        pOpts.tint            = (runStats_.invincibleTimer > 0.0f) ? Color{254, 240, 138, 255} : WHITE;
        pOpts.showDebugBounds = ctx_.debugUi.showDebugBounds;
        render::drawRoadSprite(ctx_.assets, ctx_.cfg.playerVisual, pProj, pOpts);
    }

    if (pursuit_.active && pursuit_.phase == sim::PursuitPhase::Overtaking && !policeAhead) {
        const auto polProj = ctx_.roadGeo.projectWithLUT(pursuit_.policeLaneX, pursuit_.policeRenderZRel, frameCurveLUT_);
        render::SpriteDrawOptions polOpts;
        polOpts.drawGroundShadow = true;
        render::drawRoadSprite(ctx_.assets, policeVisual_, polProj, polOpts);
        const Color sCol = (static_cast<int>(pursuit_.sirenPhase) % 2 == 0) ? RED : BLUE;
        DrawCircle(static_cast<int>(polProj.screenX), static_cast<int>(polProj.screenY - 165 * polProj.scale), 14 * polProj.scale, Fade(sCol, 0.7f));
    }

    particles_.draw();
    EndMode2D();
}

void PlayScene::renderHud() {
    const float W = ctx_.viewportW(), H = ctx_.viewportH();
    const auto& stage = ctx_.stageAt(tutorial_.active ? 0 : ctx_.selectedStageIdx);

    if (stage.visibilityFog > 0.01f) {
        DrawRectangle(0, 0, ctx_.cfg.viewport.width, ctx_.cfg.viewport.height, render::stageFogColor(stage));
    }
    if (speedFlashTimer_ > 0.0f) {
        DrawRectangle(0, 0, ctx_.cfg.viewport.width, ctx_.cfg.viewport.height, Fade(WHITE, speedFlashTimer_ * 2.5f));
    }
    if (pursuit_.active) {
        const Color sirenGlow = (static_cast<int>(pursuit_.sirenPhase) % 2 == 0) ? Fade(RED, 0.14f) : Fade(BLUE, 0.14f);
        DrawRectangleLinesEx(Rectangle{0, 0, W, H}, 10.0f, sirenGlow);
    }

    if (!endingActive_) render::drawScorePopups(ctx_.assets, scorePopups_);

    const auto hud    = sim::hudVisibilityFor(tutorial_);
    const auto hudNew = sim::hudNewlyUnlocked(tutorial_);
    const bool showUnlockGlow = tutorial_.active && tutorial_.stepTimer < 1.5f;
    auto unlockGlow = [&](bool isNew, Rectangle r) {
        if (!(showUnlockGlow && isNew)) return;
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 9.0f);
        DrawRectangleLinesEx(Rectangle{r.x - 4, r.y - 4, r.width + 8, r.height + 8}, 4.0f, Fade(GOLD, 0.35f + 0.65f * pulse));
    };

    const bool tutorialStep1 = tutorial_.active && tutorial_.step == sim::TutorialStep::LaneSwitch;
    if (!endingActive_ && !tutorialStep1) {
        const auto barAnchor = ctx_.roadGeo.projectWithLUT(car_.laneX, 1.15f, frameCurveLUT_);
        render::drawDriftBar(ctx_.assets, driftBarAnim_,
                             ctx_.cfg.physics.drift.tier1BlueSec, ctx_.cfg.physics.drift.tier2OrangeSec, ctx_.cfg.physics.drift.tier3PinkSec,
                             barAnchor.screenX, barAnchor.screenY, pursuit_.active);
    }

    if (const float edgeA = sim::hpEdgeFlashAlpha(hpAnim_); edgeA > 0.0f) {
        const Color c0 = Fade(Color{220, 38, 38, 255}, 0.65f * edgeA);
        const Color c1 = Fade(Color{220, 38, 38, 255}, 0.0f);
        const int iw = static_cast<int>(W), ih = static_cast<int>(H);
        DrawRectangleGradientV(0, 0, iw, 120, c0, c1);
        DrawRectangleGradientV(0, ih - 120, iw, 120, c1, c0);
        DrawRectangleGradientH(0, 0, 120, ih, c0, c1);
        DrawRectangleGradientH(iw - 120, 0, 120, ih, c1, c0);
    }

    if (hud.statusPanel) {
        render::drawHpStatusPanel(ctx_.assets, runStats_, hpAnim_, tutorial_.active);
        unlockGlow(hudNew.statusPanel, Rectangle{16, 14, 270, 94});
    }

    if (hud.gps) {
        const auto markers = collectGpsMarkers();
        if (!tutorial_.active) render::drawGpsProgressBar(ctx_.assets, markers, car_, pursuit_, stage, W);
        render::drawGpsRadar(ctx_.assets, markers, car_, pursuit_, W);
        unlockGlow(hudNew.gps, render::gpsRadarRect(W));
    }
    if (hud.pursuitRadar) {
        render::drawPursuitRingAndMirror(ctx_.assets, pursuit_, ringAngleDeg_, W, H);
    }

    if (hud.scorePanel) {
        DrawRectangle(static_cast<int>(W - 310), 14, 294, 92, Color{15, 23, 42, 225});
        DrawRectangleLines(static_cast<int>(W - 310), 14, 294, 92, GOLD);
        const float bounce  = render::scoreBounceScale(scoreBounceSec_);
        const float flash   = (scoreBounceSec_ > 0.0f) ? (scoreBounceSec_ / render::kScoreBounceSec) : 0.0f;
        const Color flashTo = scoreBounceNegative_ ? Color{248, 113, 113, 255} : WHITE;
        const Color scoreColor = Color{
            static_cast<unsigned char>(GOLD.r + (flashTo.r - GOLD.r) * flash),
            static_cast<unsigned char>(GOLD.g + (flashTo.g - GOLD.g) * flash),
            static_cast<unsigned char>(GOLD.b + (flashTo.b - GOLD.b) * flash), 255};
        const float scoreSize = 26.0f * bounce;
        DrawTextEx(ctx_.assets.uiFont(), TextFormat("SCORE: %d", runStats_.score),
                   Vector2{W - 294, 24 - (scoreSize - 26.0f) * 0.5f}, scoreSize, 1, scoreColor);
        DrawTextEx(ctx_.assets.uiFont(), TextFormat("罰單：%d 張 ($%d)", runStats_.tickets, runStats_.finesNtd),
                   Vector2{W - 294, 62}, 19, 1, Color{251, 113, 133, 255});
        unlockGlow(hudNew.scorePanel, Rectangle{W - 310, 14, 294, 92});
    }

    if (!endingActive_ && !isPausedHelp_ && !tutorial_.active) {
        if (pursuit_.active && pursuit_.distanceBehindM <= 12.0f) {
            const bool flash = (static_cast<int>(GetTime() * 8.0) % 2 == 0);
            const char* prompt = (runStats_.megaphoneCount > 0)
                ? "按 [Space 空白鍵] 發射大聲公擊退校警！"
                : "按住 [Shift + A/D] 飄移集氣加速甩開校警！";
            DrawRectangleRounded(Rectangle{W * 0.5f - 245, 178, 490, 44}, 0.2f, 6, flash ? Color{180, 83, 9, 240} : Color{15, 23, 42, 235});
            DrawRectangleRoundedLinesEx(Rectangle{W * 0.5f - 245, 178, 490, 44}, 0.2f, 6, 2.5f, GOLD);
            DrawTextEx(ctx_.assets.uiFont(), prompt, Vector2{W * 0.5f - 216, 188}, 21, 1, WHITE);
        } else if (stallTimer_ > 0.15f) {
            DrawRectangleRounded(Rectangle{W * 0.5f - 200, 178, 400, 44}, 0.2f, 6, Color{153, 27, 27, 240});
            DrawTextEx(ctx_.assets.uiFont(), TextFormat("即將熄火！快按 [W] 加速 (%.1f s)", std::max(0.0f, 2.5f - stallTimer_)),
                       Vector2{W * 0.5f - 172, 188}, 21, 1, YELLOW);
        } else if (isRedLight_) {
            DrawRectangle(static_cast<int>(W * 0.5f - 155), 234, 310, 36, Color{153, 27, 27, 230});
            DrawTextEx(ctx_.assets.uiFont(), "前方紅燈！按 [S] 減速禮讓行人", Vector2{W * 0.5f - 135, 241}, 20, 1, YELLOW);
        }
    }

    if (tutorial_.active && !endingActive_ && tutorialStep1) {
        render::drawTutorialBand(ctx_.assets, tutorial_, IsKeyDown(KEY_W) || IsKeyDown(KEY_UP), W);
    }

    if (tutorial_.active && !endingActive_ && !tutorialStep1) {
        const bool showCleared = (tutorial_.clearSec > 0.0f);
        if (showCleared) {
            DrawRectangleRounded(Rectangle{16, 150, 480, 108}, 0.1f, 6, Color{20, 83, 45, 240});
            DrawRectangleRoundedLinesEx(Rectangle{16, 150, 480, 108}, 0.1f, 6, 2.5f, Color{134, 239, 172, 255});
            const std::string unlockNote = sim::getHudUnlockNote(tutorial_.step);
            DrawTextEx(ctx_.assets.uiFont(), sim::getTutorialClearedLabel(tutorial_.clearedStep).c_str(),
                       Vector2{28, unlockNote.empty() ? 182.0f : 166.0f}, 30, 1, Color{134, 239, 172, 255});
            if (!unlockNote.empty()) {
                DrawTextEx(ctx_.assets.uiFont(), unlockNote.c_str(), Vector2{28, 214}, 19, 1, Color{254, 240, 138, 255});
            }
        } else {
            const auto tp = sim::getTutorialPrompt(tutorial_);
            DrawRectangleRounded(Rectangle{16, 150, 480, 108}, 0.1f, 6, Color{6, 78, 59, 235});
            DrawRectangleRoundedLinesEx(Rectangle{16, 150, 480, 108}, 0.1f, 6, 2.0f, Color{52, 211, 153, 255});
            DrawTextEx(ctx_.assets.uiFont(), TextFormat("[%s] %s", tp.stepBadge.c_str(), tp.title.c_str()), Vector2{28, 160}, 21, 1, GOLD);
            DrawTextEx(ctx_.assets.uiFont(), tp.instruction.c_str(), Vector2{28, 194}, 18, 1, WHITE);
        }
        if (tutorial_.step == sim::TutorialStep::FreePractice && !showCleared) {
            if (render::uiButton(ctx_.assets.uiFont(), ctx_.virtualMousePos(), Rectangle{16, 268, 220, 42}, "前往正式選關 >>", Color{2, 132, 199, 255}, SKYBLUE, WHITE, 19)) {
                ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
            }
        }
    }

    const float spX = W - 196.0f, spY = H - 148.0f;
    const bool overspeed = !tutorial_.active && (car_.speedKmh > stage.speedLimitKmh);
    if (hud.speedometer) {
        DrawRectangle(static_cast<int>(spX), static_cast<int>(spY), 180, 132, Color{15, 23, 42, 228});
        DrawRectangleLinesEx(Rectangle{spX, spY, 180, 132}, 3.0f, overspeed ? RED : SKYBLUE);
        DrawTextEx(ctx_.assets.uiFont(), TextFormat("%.0f km/h", car_.speedKmh),
                   Vector2{spX + 24.0f, spY + 26.0f}, 34, 1, overspeed ? Color{248, 113, 113, 255} : Color{74, 222, 128, 255});
        if (!tutorial_.active) {
            DrawTextEx(ctx_.assets.uiFont(),
                       stage.speedLimitKmh >= 900.0f ? "速限：無限制" : TextFormat("速限：%.0f km/h", stage.speedLimitKmh),
                       Vector2{spX + 22.0f, spY + 88.0f}, 19, 1, GOLD);
        }
        unlockGlow(hudNew.speedometer, Rectangle{spX, spY, 180, 132});
    }

    if (!endingActive_ && !tutorialStep1) render::drawEventLog(ctx_.assets, eventLog_);

    if (!endingActive_ && !isPausedHelp_) {
        const Rectangle escTag{16, H - 42.0f, 132, 32};
        const bool attract = tutorial_.active ? tutorialStep1 : (runStats_.elapsedSec < 6.0f);
        const float pulse  = attract ? (0.55f + 0.45f * std::sin(static_cast<float>(GetTime()) * 7.0f)) : 0.85f;
        DrawRectangleRounded(escTag, 0.3f, 6, Color{15, 23, 42, 225});
        DrawRectangleRoundedLinesEx(escTag, 0.3f, 6, 2.0f, Fade(GOLD, pulse));
        DrawTextEx(ctx_.assets.uiFont(), "[Esc] 暫停", Vector2{escTag.x + 12.0f, escTag.y + 6.0f}, 20, 1, WHITE);
    }

    if (endingActive_) {
        const bool isWin = (runStats_.outcome == sim::RunOutcome::Completed);
        DrawRectangle(0, static_cast<int>(H * 0.5f - 82), static_cast<int>(W), 164, Color{9, 13, 22, 230});
        DrawLineEx(Vector2{0, H * 0.5f - 82}, Vector2{W, H * 0.5f - 82}, 4.0f, isWin ? Color{52, 211, 153, 255} : RED);
        DrawLineEx(Vector2{0, H * 0.5f + 82}, Vector2{W, H * 0.5f + 82}, 4.0f, isWin ? Color{52, 211, 153, 255} : RED);
        const std::string hl = sim::outcomeHeadline(runStats_.outcome);
        const std::string dt = sim::outcomeDetail(runStats_.outcome);
        const Vector2 hlSz = MeasureTextEx(ctx_.assets.uiFont(), hl.c_str(), 44, 1.5f);
        const Vector2 dtSz = MeasureTextEx(ctx_.assets.uiFont(), dt.c_str(), 21, 1.0f);
        DrawTextEx(ctx_.assets.uiFont(), hl.c_str(), Vector2{(W - hlSz.x) * 0.5f, H * 0.5f - 48}, 44, 1.5f, isWin ? GOLD : Color{251, 113, 133, 255});
        DrawTextEx(ctx_.assets.uiFont(), dt.c_str(), Vector2{(W - dtSz.x) * 0.5f, H * 0.5f + 18}, 21, 1.0f, WHITE);
    }

    if (!endingActive_ && isPausedHelp_) {
        bool closeHelp = false, retMenu = false, restartRun = false;
        render::drawHelpOverlay(ctx_.assets, W, H, ctx_.virtualMousePos(), true, closeHelp, retMenu, restartRun,
                                TextFormat("模式：%s ｜ ID：%s ｜ 音效：%s (按 M)",
                                           runStats_.mode == sim::GameMode::Villain ? "惡棍三寶" : "正常防禦",
                                           ctx_.playerIdBuf, ctx_.audio.isMuted() ? "靜音" : "開啟"));
        if (closeHelp) isPausedHelp_ = false;
        if (restartRun) pendingRestart_ = true;
        if (retMenu) ctx_.scenes.requestTransition(std::make_unique<MapSelectScene>(ctx_));
    }

    if (!endingActive_ && !isPausedHelp_) {
        render::drawRaceCountdownOverlay(ctx_.assets, W, H, raceCountdownSec_, goBannerSec_);
    }
}

void PlayScene::render() {
    renderWorld();
    renderHud();
}

void PlayScene::renderImGui() {
    if (endingActive_ || isPausedHelp_) return;
    ctx_.debugUi.ecsEntityCount = registry_.view<TransformRoad>().size();
    ctx_.debugUi.particleCount  = particles_.activeCount();
    bool stageChanged = false;
    ui::drawM1DebugPanel(ctx_.debugUi, ctx_.cfg, ctx_.configLoader, ctx_.assets, car_, stageChanged);
    if (ctx_.debugUi.testScorePopupDelta != 0) {
        onScoreEvent(ctx_.debugUi.testScorePopupDelta, ctx_.debugUi.testScorePopupDelta > 0 ? 3 : 0);
        ctx_.debugUi.testScorePopupDelta = 0;
    }
    if (stageChanged) {
        ctx_.selectedStageIdx = ctx_.debugUi.selectedStageIdx;
        asTutorial_ = false;
        resetStageRun();
    }
}

} // namespace gta::scenes
