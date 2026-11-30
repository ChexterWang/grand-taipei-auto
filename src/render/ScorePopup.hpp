#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/Easing.hpp"

namespace gta::render {

/// 分數變化的浮動跳字（B1）。只放狀態與計時，不引入 raylib，方便無頭測試；繪製寫在 main.cpp。
/// 只用於「一次性的加扣分事件」（擦彈、逃脫、紅燈停讓、賞金、撞擊扣分），
/// 不用於每幀累積的距離分數，否則畫面會一直跳。
struct ScorePopup {
    float x        = 0.0f; // 螢幕座標：起點（車頭上方）
    float y        = 0.0f;
    int   delta    = 0;    // 實際發生的分數變化；負數 = 扣分
    int   combo    = 0;    // 連擊數；>= 2 時跳字下方多印一行 COMBO
    float ttl      = 0.0f;
    float maxTtl   = 1.0f;
    int   stackIdx = 0;    // 短時間內連續出現時錯開高度，避免疊在一起
};

inline constexpr float kScorePopupLifeSec        = 1.0f;
inline constexpr float kScorePopupFadeSec        = 0.3f;  // 最後這段時間淡出
inline constexpr float kScorePopupStackWindowSec = 0.25f; // 這段時間內產生的跳字會往上疊
inline constexpr float kScoreBounceSec           = 0.28f; // 分數面板彈跳時間

/// 新增一則跳字；delta 為 0（例如分數已在 0 又被扣分）時不產生。
inline void pushScorePopup(std::vector<ScorePopup>& popups, float x, float y, int delta, int combo = 0) {
    if (delta == 0) return;
    int recent = 0;
    for (const auto& p : popups) {
        if ((p.maxTtl - p.ttl) < kScorePopupStackWindowSec) ++recent;
    }
    ScorePopup p;
    p.x        = x;
    p.y        = y;
    p.delta    = delta;
    p.combo    = combo;
    p.maxTtl   = kScorePopupLifeSec;
    p.ttl      = p.maxTtl;
    p.stackIdx = recent;
    popups.push_back(p);
}

/// 每個固定步長呼叫一次，生命結束的跳字會被移除。
inline void stepScorePopups(std::vector<ScorePopup>& popups, float dt) {
    for (auto& p : popups) p.ttl -= dt;
    popups.erase(std::remove_if(popups.begin(), popups.end(),
                                [](const ScorePopup& p) { return p.ttl <= 0.0f; }),
                 popups.end());
}

/// 上飄進度：剛產生為 0，生命結束為 1（先快後慢）。
inline float scorePopupRise(const ScorePopup& p) {
    const float t = 1.0f - p.ttl / std::max(0.0001f, p.maxTtl);
    return core::easeOutCubic(t);
}

/// 透明度：大部分時間為 1，最後 kScorePopupFadeSec 秒線性淡出到 0。
inline float scorePopupAlpha(const ScorePopup& p) {
    return std::clamp(p.ttl / kScorePopupFadeSec, 0.0f, 1.0f);
}

/// 分數面板彈跳的縮放倍率。剩餘時間 remainSec 從 kScoreBounceSec 倒數到 0，
/// 中途最大放大 1.25 倍，開頭與結尾都是 1.0。
inline float scoreBounceScale(float remainSec) {
    if (remainSec <= 0.0f) return 1.0f;
    const float t = 1.0f - std::clamp(remainSec / kScoreBounceSec, 0.0f, 1.0f); // 0 → 1
    constexpr float kPi = 3.14159265f;
    return 1.0f + 0.25f * std::sin(kPi * t);
}

} // namespace gta::render
