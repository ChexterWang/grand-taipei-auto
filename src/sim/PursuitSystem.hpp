#pragma once
#include <algorithm>
#include <cmath>

namespace gta::sim {

enum class PursuitPhase {
    Inactive,     // Not being chased
    Chasing,      // Behind player (distanceBehindM > 8m), visible in radar & rearview mirror
    Overtaking,   // Pulled into adjacent lane side-by-side (0 < distanceBehindM <= 8m), final reaction window!
    Intercepting  // Cut in front of player (zRel ~ 2.7m) to block & force CAUGHT ending
};

struct PursuitState {
    bool active              = false;
    PursuitPhase phase       = PursuitPhase::Inactive;
    float wantedLevel        = 0.0f;   // 0..100 (triggers pursuit at >= 35)
    float distanceBehindM    = 28.0f;  // 0 = overtaking complete -> Intercepting; >= 36 = escaped
    float policeLaneX        = 0.0f;
    float policeRenderZRel   = 0.5f;   // Visual zRel for side-by-side / front intercept rendering
    float interceptTimer     = 0.0f;   // Dramatic 0.85s cut-in before triggering CAUGHT
    float bulletTimer        = 1.8f;
    float sirenPhase         = 0.0f;
};

struct PursuitStepResult {
    bool caughtPlayer    = false;
    bool escapedPursuit  = false;
    bool firePoliceShot  = false;
};

inline void addWantedHeat(PursuitState& p, float heat) {
    p.wantedLevel = std::clamp(p.wantedLevel + heat, 0.0f, 100.0f);
    if (!p.active && p.wantedLevel >= 35.0f) {
        p.active          = true;
        p.phase           = PursuitPhase::Chasing;
        p.distanceBehindM = 24.0f;
        p.interceptTimer  = 0.0f;
        p.bulletTimer     = 1.6f;
    }
}

/// Immediately starts a close-range overtaking pursuit (used in Tutorial Step 3).
inline void forceOvertakingPursuit(PursuitState& p, float playerLaneX) {
    p.active          = true;
    p.phase           = PursuitPhase::Overtaking;
    p.wantedLevel     = 60.0f;
    p.distanceBehindM = 6.5f;
    p.policeLaneX     = (playerLaneX > 0.0f) ? (playerLaneX - 1.0f) : (playerLaneX + 1.0f);
    p.policeRenderZRel = 0.95f;
    p.interceptTimer  = 0.0f;
}

inline void pushBackPolice(PursuitState& p, float meters) {
    if (!p.active) return;
    p.distanceBehindM += meters;
    p.interceptTimer = 0.0f;
    if (p.distanceBehindM > 8.0f) {
        p.phase = PursuitPhase::Chasing;
    } else if (p.distanceBehindM > 0.0f) {
        p.phase = PursuitPhase::Overtaking;
    }
}

inline PursuitStepResult stepPursuit(
    PursuitState& p,
    float playerSpeedKmh,
    float playerLaneX,
    float stageSpeedLimitKmh,
    bool isVillainMode,
    float dt
) {
    PursuitStepResult res{};
    p.sirenPhase += dt * 7.5f;

    if (!p.active) {
        p.phase = PursuitPhase::Inactive;
        p.wantedLevel = std::max(0.0f, p.wantedLevel - 3.5f * dt);
        return res;
    }

    // Intercepting phase: police car visibly cuts ahead into player's lane to block them!
    if (p.phase == PursuitPhase::Intercepting) {
        p.interceptTimer += dt;
        // Smoothly pull ahead to zRel = 2.8m and cut directly in front of player's lane
        p.policeRenderZRel += (2.8f - p.policeRenderZRel) * (1.0f - std::exp(-7.0f * dt));
        p.policeLaneX      += (playerLaneX - p.policeLaneX) * (1.0f - std::exp(-8.0f * dt));
        if (p.interceptTimer >= 0.85f) {
            res.caughtPlayer = true;
        }
        return res;
    }

    // Police cruise speed scales with wanted level & mode
    const float policeCruiseKmh = std::clamp(
        std::min(stageSpeedLimitKmh, 75.0f) + 25.0f + (p.wantedLevel * 0.16f) + (isVillainMode ? 6.0f : 0.0f),
        52.0f,
        94.0f
    );

    const float relSpeedMps = ((playerSpeedKmh - policeCruiseKmh) / 3.6f) * 1.10f;
    p.distanceBehindM += relSpeedMps * dt;

    // Phase transitions & lane positioning
    if (p.distanceBehindM <= 0.0f) {
        p.distanceBehindM = 0.0f;
        p.phase = PursuitPhase::Intercepting;
        p.interceptTimer = 0.0f;
        return res;
    } else if (p.distanceBehindM <= 8.0f) {
        p.phase = PursuitPhase::Overtaking;
        // Pull into adjacent lane to overtake side-by-side!
        const float targetAdjLane = (playerLaneX >= 0.0f)
            ? std::max(-1.55f, playerLaneX - 1.05f)
            : std::min(1.55f, playerLaneX + 1.05f);
        p.policeLaneX += (targetAdjLane - p.policeLaneX) * (1.0f - std::exp(-5.0f * dt));
        // Visual zRel rises from 0.65 (rear bumper) to 1.45 (side-by-side nose ahead)
        const float t = 1.0f - (p.distanceBehindM / 8.0f);
        p.policeRenderZRel = 0.65f + t * 0.90f;
    } else {
        p.phase = PursuitPhase::Chasing;
        p.policeLaneX += (playerLaneX - p.policeLaneX) * (1.0f - std::exp(-3.2f * dt));
        p.policeRenderZRel = 0.55f;
    }

    // Fire warning danmaku shots while chasing in mid-range
    p.bulletTimer -= dt;
    if (p.phase == PursuitPhase::Chasing && p.bulletTimer <= 0.0f && p.distanceBehindM < 22.0f) {
        p.bulletTimer = isVillainMode ? 1.65f : 2.25f;
        res.firePoliceShot = true;
    }

    // Escaped!
    if (p.distanceBehindM >= 36.0f) {
        res.escapedPursuit = true;
        p.active = false;
        p.phase  = PursuitPhase::Inactive;
        p.wantedLevel = std::max(0.0f, p.wantedLevel - 45.0f);
    }

    return res;
}

/// 追捕圓圈的三角形方位角（度）：從正上方起算、順時針，0 = 正上方、90 = 右側、180 = 正下方。
/// 依距離分三段，與 stepPursuit 的階段門檻一致：
///   > 8 m（後方逼近）：在正下方，隨校警橫向位置最多偏 ±30°；
///   0 到 8 m（並排超車）：從正下方轉向校警切進的那一側，8 m 時 180°、接近 0 m 時 90°；
///   ≤ 0.2 m（切入攔截）：0°（正上方）。
/// 橫向差 = policeLaneX - carLaneX，正值表示校警在右側。
inline float pursuitBearingDeg(const PursuitState& p, float carLaneX) {
    const float lat = p.policeLaneX - carLaneX;
    const float d   = p.distanceBehindM;
    if (p.phase == PursuitPhase::Intercepting || d <= 0.2f) return 0.0f;
    if (d <= 8.0f) {
        const float f = 1.0f - d / 8.0f;
        return (lat >= 0.0f) ? (180.0f - 90.0f * f) : (180.0f + 90.0f * f);
    }
    return 180.0f - std::clamp(lat * 20.0f, -30.0f, 30.0f);
}

/// 把角度包到 [0, 360)。
inline float wrapDeg360(float a) {
    float r = std::fmod(a, 360.0f);
    if (r < 0.0f) r += 360.0f;
    return r;
}

/// 從 from 轉到 to 的最短角差，範圍 [-180, 180)；正值表示順時針（剛好差 180° 時回傳 -180）。
inline float shortestAngleDiffDeg(float from, float to) {
    return std::fmod(to - from + 540.0f + 360.0f * 4.0f, 360.0f) - 180.0f;
}

/// 圓圈三角形的轉動：沿最短弧指數趨近目標角度（rate 14 約 0.1 秒追上）。跨過 0°／360° 時走短邊，不會繞一大圈。
inline float easeBearingDeg(float current, float target, float dt, float rate = 14.0f) {
    const float diff = shortestAngleDiffDeg(current, target);
    return wrapDeg360(current + diff * (1.0f - std::exp(-rate * dt)));
}

/// 距離分級，給圓圈的邊線與距離字選顏色：0 = 超過 20 m、1 = 8 到 20 m、2 = 8 m 以內（含 8.0，要閃爍）。
inline int pursuitCloseTier(float distanceM) {
    if (distanceM > 20.0f) return 0;
    if (distanceM > 8.0f)  return 1;
    return 2;
}

} // namespace gta::sim
