#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include "config/GameConfig.hpp"
#include "core/Easing.hpp"
#include "sim/ScoringRules.hpp"

namespace gta::core {

/// Pure-C++ (zero raylib) cutscene playback & animation math aligned 1:1 with stage00-intro-mock.
struct PanelAnimState {
    bool visible   = false;
    float alpha    = 0.0f;
    float offsetX  = 0.0f; // in virtual pixels
    float scale    = 1.0f;
};

struct CutsceneStepResult {
    int nodeIndex      = 0;
    float localTimeSec = 0.0f;
    float pageAlpha    = 1.0f;
    bool finished      = false;
};

inline float cutsceneRamp(float x, float dur) {
    if (dur <= 0.0f) return x >= 0.0f ? 1.0f : 0.0f;
    return std::clamp(x / dur, 0.0f, 1.0f);
}

inline PanelAnimState evaluatePanelAnim(
    float localTimeSec,
    float enterSec,
    const std::string& enterFx,
    int panelIdx,
    float viewportW,
    float enterDurSec = 0.30f
) {
    PanelAnimState st{};
    const float elapsed = localTimeSec - enterSec;
    if (elapsed < 0.0f) return st;

    st.visible = true;
    const float p = cutsceneRamp(elapsed, enterDurSec);
    if (enterFx == "cut") {
        st.alpha = 1.0f;
    } else if (enterFx == "fade") {
        st.alpha = p;
    } else if (enterFx == "pop") {
        st.alpha = std::min(1.0f, p * 3.0f);
        st.scale = 0.80f + 0.20f * easeOutBack(p);
    } else {
        // Default "slide": left panels slide in from left, right panels from right (10% viewport width)
        const float dir = (panelIdx % 2 == 0) ? -1.0f : 1.0f;
        st.alpha   = std::min(1.0f, p * 3.0f);
        st.offsetX = dir * (1.0f - easeOutCubic(p)) * (viewportW * 0.10f);
    }
    return st;
}

inline float evaluatePageFadeAlpha(
    int nodeIdx,
    int nodeCount,
    float localTimeSec,
    float durationSec,
    float fadeBetweenSec = 0.30f,
    float fadeEndSec = 0.30f
) {
    const float fin  = (nodeIdx == 0) ? 1.0f : cutsceneRamp(localTimeSec, fadeBetweenSec);
    const float fout = cutsceneRamp(durationSec - localTimeSec,
                                    (nodeIdx == nodeCount - 1) ? fadeEndSec : fadeBetweenSec);
    return std::min(fin, fout);
}

inline CutsceneStepResult evaluateSequenceAt(
    const config::CutsceneSequenceDef& seq,
    float totalElapsedSec,
    float fadeBetweenSec = 0.30f,
    float fadeEndSec = 0.30f
) {
    CutsceneStepResult res{};
    const int n = static_cast<int>(seq.nodes.size());
    if (n == 0) {
        res.finished = true;
        return res;
    }
    float acc = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float dur = std::max(0.2f, seq.nodes[static_cast<size_t>(i)].durationSec);
        if (totalElapsedSec < acc + dur) {
            res.nodeIndex    = i;
            res.localTimeSec = std::max(0.0f, totalElapsedSec - acc);
            res.pageAlpha    = evaluatePageFadeAlpha(i, n, res.localTimeSec, dur, fadeBetweenSec, fadeEndSec);
            res.finished     = false;
            return res;
        }
        acc += dur;
    }
    res.nodeIndex    = n - 1;
    res.localTimeSec = seq.nodes.back().durationSec;
    res.pageAlpha    = 0.0f;
    res.finished     = true;
    return res;
}

inline float nodeStartTimeSec(const config::CutsceneSequenceDef& seq, int targetIdx) {
    float acc = 0.0f;
    const int limit = std::clamp(targetIdx, 0, static_cast<int>(seq.nodes.size()));
    for (int i = 0; i < limit; ++i) {
        acc += std::max(0.2f, seq.nodes[static_cast<size_t>(i)].durationSec);
    }
    return acc;
}

/// Decides which ending cutscene to play after completing the final stage.
/// Returns "" if no ending cutscene applies (non-final stage or non-victory outcome).
inline std::string resolveEndingCutsceneId(
    int stageIdx,
    int totalStages,
    sim::RunOutcome outcome,
    sim::GameMode mode
) {
    if (totalStages <= 0 || stageIdx != totalStages - 1) return "";
    if (outcome != sim::RunOutcome::Completed) return "";
    return (mode == sim::GameMode::Villain) ? "ending_villain" : "ending_normal";
}

} // namespace gta::core
