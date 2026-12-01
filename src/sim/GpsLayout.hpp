#pragma once
#include <algorithm>

namespace gta::sim {

/// GPS 拆成「中上進度條」與「右欄 4 線道雷達」（V2-5）。這裡只放座標換算，不含任何繪圖，方便測試。
/// 所有座標都是相對於各自面板左上角的像素（raylib 單位）。

/// 前方可見範圍（公尺）。障礙是依時間在前方約 60 m 才生成，所以進度條與雷達都只看得到前方這一段。
inline constexpr float kGpsLookAheadM = 56.0f;

// ---- 進度條（400×44）
inline constexpr float kGpsBarW      = 400.0f;
inline constexpr float kGpsBarH      = 44.0f;
inline constexpr float kGpsTrackX0   = 36.0f;    // 起點
inline constexpr float kGpsTrackX1   = 364.0f;   // 終點
inline constexpr float kGpsTrackY    = 28.0f;    // 軌道中心線
inline constexpr float kGpsTrackLen  = kGpsTrackX1 - kGpsTrackX0;

/// 已跑比例 0 到 1。
inline float gpsProgress(float distanceM, float targetM) {
    return std::clamp(distanceM / std::max(1.0f, targetM), 0.0f, 1.0f);
}

/// 車的位置（藍點）的 x。
inline float gpsTrackCarX(float progress) { return kGpsTrackX0 + progress * kGpsTrackLen; }

/// 前方 56 m 括弧線的長度（像素）：56 / 目標距離 × 軌道長，不超出終點。
inline float gpsLookAheadLenPx(float progress, float targetM) {
    const float xc = gpsTrackCarX(progress);
    return std::min(kGpsLookAheadM / std::max(1.0f, targetM) * kGpsTrackLen, kGpsTrackX1 - xc);
}

/// 前方 zRel 公尺處的障礙在軌道上的 x（zRel 在 0 到 kGpsLookAheadM 之間）。
inline float gpsObstacleTickX(float progress, float zRel, float targetM) {
    return gpsTrackCarX(progress) + zRel / std::max(1.0f, targetM) * kGpsTrackLen;
}

// ---- 4 線道雷達（180×434）
inline constexpr float kGpsRadarW = 180.0f;
inline constexpr float kGpsRadarH = 434.0f;
inline constexpr float kGpsRadarSX = 12.0f,  kGpsRadarSW = 156.0f;   // 繪圖區 x 與寬
inline constexpr float kGpsRadarSY = 34.0f,  kGpsRadarSH = 388.0f;   // 繪圖區 y 與高

/// 車道位置 laneX（-2 到 +2）換成雷達的 x。
inline float gpsRadarX(float laneX) { return kGpsRadarSX + (laneX + 2.0f) / 4.0f * kGpsRadarSW; }

/// 前方 zRel 公尺換成雷達的 y（zRel = 0 在玩家那一列，56 m 在最上方）。
inline float gpsRadarY(float zRel) {
    return kGpsRadarSY + kGpsRadarSH - 12.0f - zRel / kGpsLookAheadM * (kGpsRadarSH - 30.0f);
}

/// 玩家點的 y（= zRel 為 0）。
inline float gpsRadarPlayerY() { return gpsRadarY(0.0f); }

} // namespace gta::sim
