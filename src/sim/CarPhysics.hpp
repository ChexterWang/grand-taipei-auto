#pragma once
#include <algorithm>
#include <cmath>
#include "config/GameConfig.hpp"

namespace gta::sim {

enum class DriftTier { None = 0, Blue = 1, Orange = 2, Pink = 3 };

struct CarInput {
    float steer = 0.0f;   // -1 (left) .. +1 (right)
    bool accel  = false;
    bool brake  = false;
    bool drift  = false;
};

/// 每局起步車速（km/h）。教學第 1 步的目標車速由它推算（見 TutorialSystem.hpp），所以抽成共用常數。
inline constexpr float kPlayerStartSpeedKmh = 42.0f;

struct CarState {
    float laneX        = 0.5f;   // [-1.65, +1.65]
    float targetLaneX  = 0.5f;
    float lateralVx    = 0.0f;
    float bodyRollDeg  = 0.0f;
    float speedKmh     = kPlayerStartSpeedKmh;
    float distanceM    = 0.0f;
    float driftTimer   = 0.0f;
    DriftTier driftTier = DriftTier::None;
    float boostTimer   = 0.0f;
    float boostPower   = 0.0f;
    float hitstopTimer = 0.0f;   // M1: brief freeze-frame on hard impact
    float shakeTimer   = 0.0f;   // M1: camera screen shake duration
    int hp             = 3;
    int shield         = 1;
    int score          = 1000;
    int combo          = 0;
    int grazeCount     = 0;
    bool braking       = false;
};

/// 放開飄移的瞬間：依集到的階層立刻加的車速（km/h），以及校警被逼退的距離（m）。
/// 事件 log 與飄移條的效果字都要顯示這兩個數字，所以集中在這裡，不寫死在字串裡。
inline constexpr float driftReleaseSpeedBonusKmh(DriftTier t) {
    return t == DriftTier::Pink ? 28.0f : (t == DriftTier::Orange ? 18.0f : (t == DriftTier::Blue ? 12.0f : 0.0f));
}
inline constexpr float driftReleasePushBackM(DriftTier t) {
    return t == DriftTier::Pink ? 14.0f : (t == DriftTier::Orange ? 9.5f : (t == DriftTier::Blue ? 6.0f : 0.0f));
}

struct CarStepResult {
    DriftTier releasedBoost = DriftTier::None;
    bool emitDriftSparks    = false;
};

/// Pure C++ vehicle physics step (zero Raylib dependency; unit-testable headlessly).
inline CarStepResult stepCarPhysics(
    CarState& car,
    const CarInput& in,
    const config::PhysicsConfig& cfg,
    float roadCurvature,
    float dt
) {
    CarStepResult result{};
    car.braking = in.brake;

    if (car.shakeTimer > 0.0f) {
        car.shakeTimer = std::max(0.0f, car.shakeTimer - dt);
    }
    if (car.hitstopTimer > 0.0f) {
        car.hitstopTimer = std::max(0.0f, car.hitstopTimer - dt);
        return result; // Freeze simulation briefly for arcade impact punch
    }
    if (car.boostTimer > 0.0f) {
        car.boostTimer = std::max(0.0f, car.boostTimer - dt);
    }

    const float maxSpd = cfg.maxSpeedKmh + (car.boostTimer > 0.0f ? car.boostPower : 0.0f);

    // 1. Longitudinal acceleration / braking / drag
    if (in.accel) {
        car.speedKmh += cfg.accelRate * dt;
    } else if (in.brake) {
        car.speedKmh -= cfg.brakeRate * dt;
    } else {
        car.speedKmh -= cfg.naturalDrag * dt;
    }

    // 2. Drift charge & 3-tier mini-turbo release
    if (in.drift && std::abs(in.steer) > 0.01f && car.speedKmh > 25.0f) {
        car.driftTimer += dt;
        result.emitDriftSparks = (car.driftTimer > 0.12f);
        const float retentionDrag = (1.0f - cfg.drift.speedRetention);
        car.speedKmh = std::max(20.0f, car.speedKmh * (1.0f - retentionDrag * dt));

        if (car.driftTimer >= cfg.drift.tier3PinkSec) {
            car.driftTier = DriftTier::Pink;
        } else if (car.driftTimer >= cfg.drift.tier2OrangeSec) {
            car.driftTier = DriftTier::Orange;
        } else if (car.driftTimer >= cfg.drift.tier1BlueSec) {
            car.driftTier = DriftTier::Blue;
        } else {
            car.driftTier = DriftTier::None;
        }
    } else {
        if (car.driftTier != DriftTier::None) {
            result.releasedBoost = car.driftTier;
            if (car.driftTier == DriftTier::Pink) {
                car.boostTimer = 1.6f;
                car.boostPower = cfg.drift.tier3BoostKmh;
                car.speedKmh += driftReleaseSpeedBonusKmh(DriftTier::Pink);
            } else if (car.driftTier == DriftTier::Orange) {
                car.boostTimer = 1.1f;
                car.boostPower = cfg.drift.tier2BoostKmh;
                car.speedKmh += driftReleaseSpeedBonusKmh(DriftTier::Orange);
            } else if (car.driftTier == DriftTier::Blue) {
                car.boostTimer = 0.7f;
                car.boostPower = cfg.drift.tier1BoostKmh;
                car.speedKmh += driftReleaseSpeedBonusKmh(DriftTier::Blue);
            }
        }
        car.driftTimer = 0.0f;
        car.driftTier = DriftTier::None;
    }

    car.speedKmh = std::clamp(car.speedKmh, 0.0f, maxSpd);

    // 3. Smooth damped lane switching + OutRun centrifugal pull on curves
    const float speedNorm = car.speedKmh / std::max(1.0f, cfg.maxSpeedKmh);
    const float centrifugal = -roadCurvature * speedNorm * speedNorm * cfg.centrifugalFactor;
    const float steerRate = in.drift ? 3.05f : 2.55f;
    car.targetLaneX = std::clamp(car.targetLaneX + (in.steer * steerRate + centrifugal) * dt, -1.65f, 1.65f);

    const float prevX = car.laneX;
    const float alpha = 1.0f - std::exp(-cfg.laneSwitchDamping * dt);
    car.laneX += (car.targetLaneX - car.laneX) * alpha;
    car.lateralVx = (car.laneX - prevX) / std::max(0.0001f, dt);

    // 4. Visual roll angle & distance integration
    car.bodyRollDeg = std::clamp(car.lateralVx * 6.5f, -cfg.maxBodyRollDeg, cfg.maxBodyRollDeg);
    const float worldMetersPerSec = (car.speedKmh / 3.6f) * 1.45f;
    car.distanceM += worldMetersPerSec * dt;

    return result;
}

} // namespace gta::sim
