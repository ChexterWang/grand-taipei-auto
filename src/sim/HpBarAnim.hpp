#pragma once
#include <algorithm>
#include <cmath>

#include "sim/ScoringRules.hpp"

namespace gta::sim {

/// 血條動態的秒數（數值照 mock）：被扣的那格閃白、面板左右抖動、全畫面邊緣紅暈、撿到護盾的金色外框。
inline constexpr float kHpFlashSec    = 0.17f;
inline constexpr float kPanelShakeSec = 0.28f;
inline constexpr float kEdgeFlashSec  = 0.26f;
inline constexpr float kShieldGainSec = 1.5f;   // 0.75 秒的擴散外框做兩次
inline constexpr float kShieldGainPulseSec = 0.75f;

/// 格子編號 0 到 5：0 到 2 是護盾（綠），3 到 5 是耐久（紅），由左而右。亮格靠右填：
/// 綠區亮 n 格時亮的是 3 - n 到 2，紅區亮 n 格時亮的是 3 + (3 - n) 到 5。
inline constexpr int kHpBarSlotCount = kShieldSlotCount + kHpSlotCount;

inline bool hpBarSlotLit(const HpSlots& s, int slot) {
    if (slot < kShieldSlotCount) return slot >= kShieldSlotCount - s.greenLit;
    return (slot - kShieldSlotCount) >= kHpSlotCount - s.redLit;
}

struct HpBarAnim {
    bool    primed     = false;   // 第一次觀察只記下起點，不觸發動態（開局、重開不會誤閃）
    HpSlots prev{};
    int     flashSlot  = -1;      // 正在閃白的格（已經熄滅、但還畫成白色）；-1 = 沒有
    float   flashSec   = 0.0f;
    float   shakeSec   = 0.0f;
    float   edgeSec    = 0.0f;
    int     gainSlot   = -1;      // 剛亮起的護盾格，畫金色擴散外框；-1 = 沒有
    float   gainSec    = 0.0f;
};

/// 開局、重開、換場景時呼叫：清掉所有動態，下一次 hpBarObserve 只記起點。
inline void hpBarReset(HpBarAnim& a) { a = HpBarAnim{}; }

/// 每個固定步長（或每一幀）呼叫一次，傳入目前的格數；和上次比較，決定要觸發哪個動態。
/// 不需要各個撞擊、撿拾的呼叫端各自通知：只看 RunStats 的 hp 與 shield 變化。
inline void hpBarObserve(HpBarAnim& a, const HpSlots& now) {
    if (!a.primed) {
        a.prev   = now;
        a.primed = true;
        return;
    }
    if (now.greenLit < a.prev.greenLit || now.redLit < a.prev.redLit) {
        // 被扣的格 = 變化之前最左邊的亮格；綠先於紅（與 resolveHardImpact 的扣法一致）
        a.flashSlot = (now.greenLit < a.prev.greenLit) ? (kShieldSlotCount - a.prev.greenLit)
                                                       : (kShieldSlotCount + (kHpSlotCount - a.prev.redLit));
        a.flashSec  = kHpFlashSec;
        a.shakeSec  = kPanelShakeSec;
        a.edgeSec   = kEdgeFlashSec;
    } else if (now.greenLit > a.prev.greenLit) {
        a.gainSlot = kShieldSlotCount - now.greenLit;   // 新亮起的是綠區最左邊那格
        a.gainSec  = kShieldGainSec;
    }
    a.prev = now;
}

inline void hpBarTick(HpBarAnim& a, float dt) {
    a.flashSec = std::max(0.0f, a.flashSec - dt);
    a.shakeSec = std::max(0.0f, a.shakeSec - dt);
    a.edgeSec  = std::max(0.0f, a.edgeSec - dt);
    a.gainSec  = std::max(0.0f, a.gainSec - dt);
    if (a.flashSec <= 0.0f) a.flashSlot = -1;
    if (a.gainSec  <= 0.0f) a.gainSlot  = -1;
}

/// 面板水平位移（像素）：0.28 秒內依序 0 → -7 → +6 → -4 → +3 → 0（位移都在 ±7 px 內）。
inline float hpPanelShakeOffsetPx(const HpBarAnim& a) {
    if (a.shakeSec <= 0.0f) return 0.0f;
    static constexpr float kKeys[6] = {0.0f, -7.0f, 6.0f, -4.0f, 3.0f, 0.0f};
    const float u   = std::clamp(1.0f - a.shakeSec / kPanelShakeSec, 0.0f, 1.0f) * 5.0f;
    const int   i   = std::min(4, static_cast<int>(u));
    const float f   = u - static_cast<float>(i);
    return kKeys[i] + (kKeys[i + 1] - kKeys[i]) * f;
}

/// 全畫面邊緣紅暈的強度 0 到 1（撞到的那一刻最強，0.26 秒內線性降到 0）。
inline float hpEdgeFlashAlpha(const HpBarAnim& a) {
    return std::clamp(a.edgeSec / kEdgeFlashSec, 0.0f, 1.0f);
}

/// 撿到護盾的金色擴散外框：回傳 0 到 1 的擴散進度（0.75 秒一輪、做兩次）；沒有在做時回傳 -1。
inline float hpGainPulseProgress(const HpBarAnim& a) {
    if (a.gainSlot < 0 || a.gainSec <= 0.0f) return -1.0f;
    const float elapsed = kShieldGainSec - a.gainSec;
    return std::fmod(elapsed, kShieldGainPulseSec) / kShieldGainPulseSec;
}

/// 「可撞 N 次」那一格的文字分級：0 = 一般（N ≥ 2）、1 = 最後一次（N = 1，紅字）、2 = 失敗（N = 0，紅字）。
inline int hpNeedLevel(const HpSlots& s) {
    if (s.remainingHits <= 0) return 2;
    if (s.remainingHits == 1) return 1;
    return 0;
}

} // namespace gta::sim
