#pragma once
#include <cmath>

namespace gta::core {

/// 2D road-space coordinate (laneX in [-2, 2], zRel in meters) with operator overloading.
struct RoadCoord {
    float laneX = 0.0f;
    float zRel  = 0.0f;

    constexpr RoadCoord operator+(const RoadCoord& rhs) const noexcept {
        return RoadCoord{laneX + rhs.laneX, zRel + rhs.zRel};
    }

    constexpr RoadCoord operator-(const RoadCoord& rhs) const noexcept {
        return RoadCoord{laneX - rhs.laneX, zRel - rhs.zRel};
    }

    constexpr RoadCoord operator*(float scalar) const noexcept {
        return RoadCoord{laneX * scalar, zRel * scalar};
    }

    RoadCoord& operator+=(const RoadCoord& rhs) noexcept {
        laneX += rhs.laneX;
        zRel  += rhs.zRel;
        return *this;
    }

    bool operator==(const RoadCoord& rhs) const noexcept {
        return std::abs(laneX - rhs.laneX) < 1e-4f && std::abs(zRel - rhs.zRel) < 1e-4f;
    }
};

} // namespace gta::core
