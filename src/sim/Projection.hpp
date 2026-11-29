#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "sim/TrackSystem.hpp"

namespace gta::sim {

struct ProjectedPoint {
    float screenX = 0.0f;
    float screenY = 0.0f;
    float scale   = 0.0f;
    float roadW   = 0.0f;
};

/// Per-frame 64-slice OutRun spatial double-integration lookup table.
/// Integrates road curvature along true world depth Z from near camera to horizon,
/// so upcoming S-curves visibly bend at the horizon first and flow smoothly toward the car.
struct RoadCurveLUT {
    static constexpr int kSlices = 64;
    std::array<float, kSlices> offsetAtPIndex{}; // index 0 -> p=0 (horizon), index kSlices-1 -> p=1 (near)

    float offsetAtP(float p) const {
        const float clamped = std::clamp(p, 0.0f, 1.0f);
        const float fIdx = clamped * static_cast<float>(kSlices - 1);
        const int i0 = std::clamp(static_cast<int>(std::floor(fIdx)), 0, kSlices - 1);
        const int i1 = std::min(kSlices - 1, i0 + 1);
        const float frac = fIdx - static_cast<float>(i0);
        return offsetAtPIndex[static_cast<size_t>(i0)] * (1.0f - frac) +
               offsetAtPIndex[static_cast<size_t>(i1)] * frac;
    }
};

struct RoadGeometry {
    float viewportW   = 1280.0f;
    float viewportH   = 720.0f;
    float horizonY    = 215.0f;
    float roadNearW   = 1080.0f;
    float roadFarW    = 210.0f;
    float zMin        = 0.95f;
    float zMax        = 65.0f;
    float exponent    = 0.78f;
    float curveScaleX = 320.0f;

    float perspectiveFactor(float zRel) const {
        const float zClamped = std::max(0.35f, zRel);
        const float invZ   = std::pow(zClamped, -exponent);
        const float invMax = std::pow(zMax, -exponent);
        const float invMin = std::pow(zMin, -exponent);
        const float p = (invZ - invMax) / (invMin - invMax);
        return std::clamp(p, 0.0f, 1.15f);
    }

    /// Inverse of perspectiveFactor: returns world zRel for a given p in [0, 1].
    float zRelFromP(float p) const {
        const float clamped = std::clamp(p, 0.0f, 1.0f);
        const float invMax = std::pow(zMax, -exponent);
        const float invMin = std::pow(zMin, -exponent);
        const float invZ   = invMax + clamped * (invMin - invMax);
        return std::pow(std::max(1e-5f, invZ), -1.0f / exponent);
    }

    /// Build true OutRun per-strip integrated curve LUT from near camera (p=1) to horizon (p=0).
    RoadCurveLUT buildCurveLUT(const TrackSystem& track, float carDistanceM, float manualBias = 0.0f) const {
        RoadCurveLUT lut{};
        const float dp = 1.0f / static_cast<float>(RoadCurveLUT::kSlices - 1);
        float dx = 0.0f;
        float xAcc = 0.0f;
        lut.offsetAtPIndex[RoadCurveLUT::kSlices - 1] = 0.0f;

        for (int i = RoadCurveLUT::kSlices - 2; i >= 0; --i) {
            const float p = static_cast<float>(i) * dp;
            const float zRel = zRelFromP(p);
            const float c = track.sampleAt(carDistanceM + zRel).curvature + manualBias;
            dx   += c * dp;
            xAcc += dx * dp * curveScaleX * 2.0f;
            lut.offsetAtPIndex[static_cast<size_t>(i)] = xAcc;
        }
        return lut;
    }

    /// Project a 4-lane world coordinate using the per-strip integrated OutRun LUT.
    ProjectedPoint projectWithLUT(float laneX, float zRel, const RoadCurveLUT& lut) const {
        const float p = perspectiveFactor(zRel);
        const float sy = horizonY + p * (viewportH - horizonY);
        const float rw = roadFarW + p * (roadNearW - roadFarW);
        const float cx = (viewportW * 0.5f) + lut.offsetAtP(p);
        const float sx = cx + laneX * (rw * 0.25f);
        return ProjectedPoint{sx, sy, std::max(0.08f, p), rw};
    }

    /// Legacy single-curvature helper retained for backward compatibility.
    float curveOffsetAtP(float p, float curvature) const {
        const float depth = 1.0f - std::clamp(p, 0.0f, 1.0f);
        return curvature * depth * depth * curveScaleX;
    }

    ProjectedPoint project(float laneX, float zRel, float curvature = 0.0f) const {
        const float p = perspectiveFactor(zRel);
        const float sy = horizonY + p * (viewportH - horizonY);
        const float rw = roadFarW + p * (roadNearW - roadFarW);
        const float cx = (viewportW * 0.5f) + curveOffsetAtP(p, curvature);
        const float sx = cx + laneX * (rw * 0.25f);
        return ProjectedPoint{sx, sy, std::max(0.08f, p), rw};
    }

    static float laneWidthToPixels(float worldWidthLanes, float roadW) {
        return worldWidthLanes * (roadW * 0.25f);
    }
};

} // namespace gta::sim
