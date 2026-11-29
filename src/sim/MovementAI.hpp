#pragma once
#include <algorithm>
#include <cmath>
#include <string>

namespace gta::sim {

enum class MotionPattern {
    Static,      // Parked road hogs / cones / crosswalks
    TrafficLane, // Buses & trucks driving forward slower than player
    BikeWeave,   // NTU bikes riding forward then suddenly swerving into adjacent lane
    CrossRoad,   // Jaywalkers & 3-state cats crossing laterally across the 4 lanes
    MagpieSwoop  // Taiwan blue magpie weaving sinusoidally
};

struct ObstacleMotionState {
    MotionPattern pattern = MotionPattern::Static;
    float laneX           = 0.0f;
    float zRel            = 55.0f;
    float speedZ          = 0.0f;  // forward world m/s
    float lateralVx       = 0.0f;  // lane units / sec
    float baseLaneX       = 0.0f;
    float phase           = 0.0f;
    bool swerveTriggered  = false;
};

/// Advances an obstacle's free-roaming movement on the 4-lane road.
inline void stepObstacleMotion(
    ObstacleMotionState& m,
    float playerDeltaDistM,
    float playerLaneX,
    const std::string& entityState,
    float dt
) {
    // Longitudinal relative motion: positive speedZ means moving forward in same direction
    m.zRel -= std::max(0.0f, playerDeltaDistM - m.speedZ * dt);
    m.phase += dt;

    switch (m.pattern) {
        case MotionPattern::Static:
        case MotionPattern::TrafficLane:
            break;

        case MotionPattern::BikeWeave: {
            // Sudden NTU "ghost-cut" swerve when approaching within [14m, 26m]
            if (!m.swerveTriggered && m.zRel < 26.0f && m.zRel > 12.0f) {
                m.swerveTriggered = true;
                // Swerve 1 lane toward the player (or away from road edge)
                const float dir = (playerLaneX >= m.laneX) ? 1.0f : -1.0f;
                m.lateralVx = dir * 1.35f;
            }
            if (m.swerveTriggered) {
                m.laneX = std::clamp(m.laneX + m.lateralVx * dt, -1.65f, 1.65f);
                if (std::abs(m.laneX - m.baseLaneX) >= 0.95f) {
                    m.lateralVx = 0.0f;
                }
            }
            break;
        }

        case MotionPattern::CrossRoad: {
            // Shocked cat freezes momentarily; hit cat tumbles off to the side
            if (entityState == "shock") {
                m.laneX = std::clamp(m.laneX + m.lateralVx * 0.25f * dt, -1.75f, 1.75f);
            } else if (entityState == "hit") {
                m.laneX += (m.lateralVx >= 0.0f ? 2.8f : -2.8f) * dt;
            } else {
                m.laneX += m.lateralVx * dt;
                if (m.laneX > 1.75f) {
                    m.laneX = 1.75f;
                    m.lateralVx = -std::abs(m.lateralVx);
                } else if (m.laneX < -1.75f) {
                    m.laneX = -1.75f;
                    m.lateralVx = std::abs(m.lateralVx);
                }
            }
            break;
        }

        case MotionPattern::MagpieSwoop: {
            m.laneX = std::clamp(m.baseLaneX + std::sin(m.phase * 3.8f) * 0.85f, -1.70f, 1.70f);
            break;
        }
    }
}

} // namespace gta::sim
