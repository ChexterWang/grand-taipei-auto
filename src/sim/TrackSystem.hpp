#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "core/Easing.hpp"

namespace gta::sim {

struct TrackSegment {
    float lengthM   = 120.0f;
    float curvature = 0.0f;   // -1.2 (sharp left) .. +1.2 (sharp right)
};

struct TrackSample {
    float curvature  = 0.0f;
    int segmentIndex = 0;
    float localRatio = 0.0f; // [0, 1] inside active segment
};

/// C1-continuous OutRun segmented track evaluator.
/// Guarantees both curvature value AND first derivative match identically across
/// every segment boundary (eliminating the M2 boundary snap/pop completely).
class TrackSystem {
public:
    void setSegments(std::vector<TrackSegment> segments) {
        segments_ = std::move(segments);
        totalLength_ = 0.0f;
        for (const auto& s : segments_) {
            totalLength_ += std::max(10.0f, s.lengthM);
        }
    }

    TrackSample sampleAt(float distanceM) const {
        if (segments_.empty() || totalLength_ <= 0.0f) {
            return TrackSample{};
        }
        const size_t n = segments_.size();
        float d = std::fmod(std::max(0.0f, distanceM), totalLength_);
        if (d < 0.0f) d += totalLength_;

        float acc = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const float len = std::max(10.0f, segments_[i].lengthM);
            if (d <= acc + len || i + 1 == n) {
                const float localT = core::clamp01((d - acc) / len);
                const float currC = segments_[i].curvature;
                const float prevC = segments_[(i + n - 1) % n].curvature;
                const float nextC = segments_[(i + 1) % n].curvature;

                // Boundary midpoints: end of seg i == start of seg i+1 with 0 slope!
                const float cStart = 0.5f * (prevC + currC);
                const float cEnd   = 0.5f * (currC + nextC);

                float c = currC;
                if (localT < 0.5f) {
                    const float u = core::smoothstep(0.0f, 0.5f, localT);
                    c = core::lerp(cStart, currC, u);
                } else {
                    const float u = core::smoothstep(0.5f, 1.0f, localT);
                    c = core::lerp(currC, cEnd, u);
                }
                return TrackSample{c, static_cast<int>(i), localT};
            }
            acc += len;
        }
        return TrackSample{};
    }

    size_t segmentCount() const { return segments_.size(); }
    float totalLengthM() const { return totalLength_; }

private:
    std::vector<TrackSegment> segments_;
    float totalLength_ = 0.0f;
};

} // namespace gta::sim
