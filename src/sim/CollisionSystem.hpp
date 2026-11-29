#pragma once
#include <algorithm>
#include <cmath>
#include <string>

namespace gta::sim {

enum class ContactOutcome { None, Graze, Hit };

struct ObstacleContactInput {
    float playerLaneX      = 0.0f;
    float playerHalfLane   = 0.28f;
    float obstacleLaneX    = 0.0f;
    float obstacleHalfLane = 0.35f;
    float obstacleZRel     = 10.0f;
    float grazeMarginLane  = 0.36f;
    bool alreadyGrazed     = false;
};

/// Evaluates independent per-obstacle hitbox collision & near-miss (Graze) detection.
inline ContactOutcome evaluateObstacleContact(const ObstacleContactInput& in) {
    // Direct longitudinal collision window around player zRel (~1.15)
    const bool inHitZ   = (in.obstacleZRel > 0.72f && in.obstacleZRel < 2.05f);
    const bool inGrazeZ = (in.obstacleZRel > 0.75f && in.obstacleZRel < 2.75f);

    const float dx = std::abs(in.obstacleLaneX - in.playerLaneX);
    const float hitThreshold = in.playerHalfLane + in.obstacleHalfLane;

    if (inHitZ && dx < hitThreshold) {
        return ContactOutcome::Hit;
    }
    if (!in.alreadyGrazed && inGrazeZ && dx >= hitThreshold && dx < (hitThreshold + in.grazeMarginLane)) {
        return ContactOutcome::Graze;
    }
    return ContactOutcome::None;
}

/// Three-state NTU Campus Cat AI: calm -> shock (approaching < 16m) -> hit (impacted).
inline std::string updateThreeStateCatAI(const std::string& currentState, float zRel, bool wasHit) {
    if (wasHit || currentState == "hit") {
        return "hit";
    }
    if (zRel < 16.0f && currentState == "calm") {
        return "shock";
    }
    return currentState;
}

} // namespace gta::sim
