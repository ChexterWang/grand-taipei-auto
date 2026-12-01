#pragma once
#include <algorithm>
#include <cstdio>
#include <string>

#include "sim/CarPhysics.hpp"

namespace gta::sim {

/// 車下的飄移集氣條（V2-4）。條 200×14，只在集氣時出現；三段各代表藍、橘、粉，
/// 段寬正比於各階需要的集氣時間，所以設定檔改了門檻、條會自己重新分段。
inline constexpr float kDriftBarWidthPx  = 200.0f;
inline constexpr float kDriftBarHeightPx = 14.0f;
inline constexpr float kDriftBarGapPx    = 2.0f;    // 段與段之間
inline constexpr float kDriftBarFadeSec  = 0.12f;   // 放開或斷掉之後的淡出

struct DriftBarGeometry {
    float x[3] = {0, 0, 0};   // 各段左緣，相對於條的左緣
    float w[3] = {0, 0, 0};   // 各段寬度
};

/// 三段：藍 = 0 到 t1、橘 = t1 到 t2、粉 = t2 到 t3（t1 < t2 < t3 為三階門檻秒數）。
/// 扣掉兩個段間隙之後，把 kDriftBarWidthPx 依各段所需秒數的比例分配。
inline DriftBarGeometry driftBarGeometry(float t1, float t2, float t3) {
    DriftBarGeometry g;
    const float span[3] = {t1, t2 - t1, t3 - t2};
    const float total   = std::max(1e-4f, span[0] + span[1] + span[2]);
    const float avail   = kDriftBarWidthPx - 2.0f * kDriftBarGapPx;
    float cursor = 0.0f;
    for (int i = 0; i < 3; ++i) {
        g.w[i] = avail * std::max(0.0f, span[i]) / total;
        g.x[i] = cursor;
        cursor += g.w[i] + kDriftBarGapPx;
    }
    return g;
}

/// 第 seg 段（0 藍、1 橘、2 粉）的填滿程度 0 到 1。
inline float driftBarSegmentFill(float t1, float t2, float t3, float timerSec, int seg) {
    const float from[3] = {0.0f, t1, t2};
    const float to[3]   = {t1, t2, t3};
    const float len     = std::max(1e-4f, to[seg] - from[seg]);
    return std::clamp((timerSec - from[seg]) / len, 0.0f, 1.0f);
}

/// 條的顯示狀態。放開、斷掉、車速不足時 driftTimer 會被物理歸零，條改成淡出 kDriftBarFadeSec 秒，
/// 淡出期間畫面維持最後一次集氣的進度與階（不然淡出時會看到條突然變空）。
struct DriftBarAnim {
    float     shownTimer = 0.0f;
    DriftTier shownTier  = DriftTier::None;
    float     alpha      = 0.0f;
};

inline void driftBarReset(DriftBarAnim& a) { a = DriftBarAnim{}; }

/// 每一幀呼叫一次：driftTimer > 0 就是正在集氣（stepCarPhysics 不集氣時會把它歸零）。
inline void driftBarTick(DriftBarAnim& a, float driftTimer, DriftTier tier, float dt) {
    if (driftTimer > 0.0f) {
        a.shownTimer = driftTimer;
        a.shownTier  = tier;
        a.alpha      = 1.0f;
    } else {
        a.alpha = std::max(0.0f, a.alpha - dt / kDriftBarFadeSec);
    }
}

inline std::string driftBarNumberText(float v) {
    char buf[32];
    if (v == static_cast<float>(static_cast<int>(v))) std::snprintf(buf, sizeof(buf), "%.0f", static_cast<double>(v));
    else                                              std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(v));
    return buf;
}

/// 條正下方的效果字。未達藍階：「繼續按住集氣」；達到某階：「放開：+N km/h  校警退 M m」。
/// 數字取自 driftReleaseSpeedBonusKmh / driftReleasePushBackM。沒有校警追捕時不寫「校警退」（放開也退不到誰）。
inline std::string driftBarEffectText(DriftTier tier, bool policeChasing) {
    if (tier == DriftTier::None) return "繼續按住集氣";
    std::string s = "放開：+" + driftBarNumberText(driftReleaseSpeedBonusKmh(tier)) + " km/h";
    if (policeChasing) s += "  校警退 " + driftBarNumberText(driftReleasePushBackM(tier)) + " m";
    return s;
}

/// 條的左緣 x：以車子的畫面 x 為中心，左緣不小於 minX，右緣不超過 maxX（車速表左緣 1084 再留 8 px = 1076）。
inline float driftBarLeftX(float carScreenX, float minX, float maxX) {
    const float left = carScreenX - kDriftBarWidthPx * 0.5f;
    return std::clamp(left, minX, std::max(minX, maxX - kDriftBarWidthPx));
}

} // namespace gta::sim
