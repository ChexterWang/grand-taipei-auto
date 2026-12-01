#pragma once
#include <algorithm>
#include <string>

#include "sim/CarPhysics.hpp"

namespace gta::sim {

enum class TutorialStep {
    LaneSwitch,       // Step 1: Press A & D to switch lanes smoothly
    DriftBoost,       // Step 2: Hold Shift + A/D until spark charge, release for Mini-Turbo
    MegaphonePursuit, // Step 3: Pick up Megaphone & press Space to blast overtaking police car!
    RedLightYield,    // Step 4: Brake below 12 km/h at red-light zebra crosswalk
    FreePractice      // Completed! Stay and practice freely or start real stages
};

/// 完成一步之後，「完成」橫幅停留的秒數；這段時間內不顯示下一步說明，也不生成下一步的場景物件。
inline constexpr float kTutorialClearSec = 1.2f;

/// 第 1 步要求的車速 = 起步車速 + 12：按住 [W] 約 0.27 秒就會達到。
/// 教學模式不開測速照相，所以超過關卡速限也不會被開單。
inline constexpr float kTutorialTargetSpeedKmh = kPlayerStartSpeedKmh + 12.0f;

/// 第 1 步的中央橫條：1.1「按 W 加速」與 1.2「按 A / D 換車道」各跑一輪
///   In（淡入）→ Wait（等玩家做到）→ Ok（轉綠停留）→ Out（淡出）→ Gap（空檔），
/// 1.2 的 Gap 結束才算第 1 步完成。這是第 1 步唯一的狀態機：玩家判定與畫面演出都看它目前的階段。
/// 秒數是使用者在 mock 裡調出來的值。
inline constexpr float kBandFadeInSec  = 0.7f;
inline constexpr float kBandHoldSec    = 0.85f;
inline constexpr float kBandFadeOutSec = 0.4f;
inline constexpr float kBandGapSec     = 0.4f;

enum class BandLine  { Speed, Steer };           // 1.1 加速、1.2 換道
enum class BandPhase { In, Wait, Ok, Out, Gap };

struct TutorialBand {
    BandLine  line  = BandLine::Speed;
    BandPhase phase = BandPhase::In;
    float     t     = 0.0f;   // 目前階段已經過的秒數
};

/// 橫條的不透明度（0 到 1）：In 由 0 升到 1、Wait 與 Ok 維持 1、Out 由 1 降到 0、Gap 為 0。
inline float tutorialBandAlpha(const TutorialBand& b) {
    switch (b.phase) {
        case BandPhase::In:   return std::clamp(b.t / kBandFadeInSec, 0.0f, 1.0f);
        case BandPhase::Wait:
        case BandPhase::Ok:   return 1.0f;
        case BandPhase::Out:  return 1.0f - std::clamp(b.t / kBandFadeOutSec, 0.0f, 1.0f);
        case BandPhase::Gap:  return 0.0f;
    }
    return 0.0f;
}

struct TutorialState {
    bool active          = false;
    TutorialStep step    = TutorialStep::LaneSwitch;
    bool steeredLeft     = false; // 第 1 步：1.2 開始之後是否向左換過道
    bool steeredRight    = false; // 同上，向右
    TutorialBand band{};          // 第 1 步的橫條階段（只在 step == LaneSwitch 時有意義）
    bool spawnedStepObj  = false;
    float stepTimer      = 0.0f;
    float clearSec       = 0.0f;                       // 剩餘的「完成」橫幅秒數（0 = 顯示當前步驟說明）
    TutorialStep clearedStep = TutorialStep::LaneSwitch; // 剛被完成的那一步
};

struct TutorialPrompt {
    std::string stepBadge;
    std::string title;
    std::string instruction;
};

inline void resetTutorial(TutorialState& t) {
    t = TutorialState{};
    t.active = true;
    t.step   = TutorialStep::LaneSwitch;
}

inline void advanceTutorialStep(TutorialState& t, TutorialStep next) {
    // 第 1 步的完成演出由橫條的轉綠與淡出負責，不再顯示「完成」橫幅；第 2 到 4 步照舊
    const bool showClearBanner = (t.step != TutorialStep::LaneSwitch);
    t.clearedStep    = t.step;
    t.step           = next;
    t.spawnedStepObj = false;
    t.stepTimer      = 0.0f;
    t.clearSec       = showClearBanner ? kTutorialClearSec : 0.0f;
}

inline void setTutorialBandPhase(TutorialBand& b, BandPhase phase) {
    b.phase = phase;
    b.t     = 0.0f;
}

/// 每個固定步長呼叫一次：累計步驟時間、讓「完成」橫幅倒數到 0（不會變負），第 1 步期間推進橫條。
/// 1.2 的 Gap 結束時在這裡呼叫 advanceTutorialStep 進第 2 步並回傳 true（呼叫端用它播音效）；其餘情況回傳 false。
/// 呼叫順序（main.cpp）：先 tickTutorial，再 notifyTutorialSpeed、notifyTutorialSteer。
inline bool tickTutorial(TutorialState& t, float dt) {
    t.stepTimer += dt;
    t.clearSec   = (t.clearSec > dt) ? (t.clearSec - dt) : 0.0f;
    if (!t.active || t.step != TutorialStep::LaneSwitch) return false;

    TutorialBand& b = t.band;
    b.t += dt;
    switch (b.phase) {
        case BandPhase::In:
            if (b.t >= kBandFadeInSec) setTutorialBandPhase(b, BandPhase::Wait);
            break;
        case BandPhase::Wait:   // 由 notifyTutorialSpeed / notifyTutorialSteer 轉到 Ok
            break;
        case BandPhase::Ok:
            if (b.t >= kBandHoldSec) setTutorialBandPhase(b, BandPhase::Out);
            break;
        case BandPhase::Out:
            if (b.t >= kBandFadeOutSec) setTutorialBandPhase(b, BandPhase::Gap);
            break;
        case BandPhase::Gap:
            if (b.t < kBandGapSec) break;
            if (b.line == BandLine::Speed) {
                // 進 1.2：旗標在這一刻清零，1.1 期間按的 A / D 不算
                b.line = BandLine::Steer;
                t.steeredLeft  = false;
                t.steeredRight = false;
                setTutorialBandPhase(b, BandPhase::In);
            } else {
                advanceTutorialStep(t, TutorialStep::DriftBoost);
                return true;
            }
            break;
    }
    return false;
}

/// 剛完成某一步時的橫幅文字，例如「教學 1/4 完成！」。
inline std::string getTutorialClearedLabel(TutorialStep cleared) {
    switch (cleared) {
        case TutorialStep::LaneSwitch:       return "";   // 第 1 步由橫條的淡出取代完成橫幅
        case TutorialStep::DriftBoost:       return "教學 2/4 完成！";
        case TutorialStep::MegaphonePursuit: return "教學 3/4 完成！";
        case TutorialStep::RedLightYield:    return "教學 4/4 完成！";
        case TutorialStep::FreePractice:     return "";
    }
    return "";
}

/// 每個固定步長呼叫一次（傳入目前車速）：只在 1.1 的 Wait 階段判定，當下車速達到目標就轉 Ok。
/// 淡入期間車速已經夠高沒關係，進入 Wait 的第一次呼叫就會轉 Ok；其他階段、其他步驟都不判定。
inline void notifyTutorialSpeed(TutorialState& t, float speedKmh) {
    if (!t.active || t.step != TutorialStep::LaneSwitch) return;
    TutorialBand& b = t.band;
    if (b.line != BandLine::Speed || b.phase != BandPhase::Wait) return;
    if (speedKmh >= kTutorialTargetSpeedKmh) setTutorialBandPhase(b, BandPhase::Ok);
}

/// 每個固定步長呼叫一次（傳入左右轉向輸入 -1..+1）：1.2 開始之後（In 起）才記錄向左、向右各一次，
/// 兩個都記到而且橫條在 Wait 階段就轉 Ok。1.1 期間按的 A / D 一律不算。
/// 不在這裡進第 2 步：進第 2 步由 tickTutorial 在 1.2 的 Gap 結束時做。
inline void notifyTutorialSteer(TutorialState& t, float steerInput) {
    if (!t.active || t.step != TutorialStep::LaneSwitch) return;
    TutorialBand& b = t.band;
    if (b.line != BandLine::Steer) return;
    if (steerInput < -0.5f) t.steeredLeft  = true;
    if (steerInput >  0.5f) t.steeredRight = true;
    if (b.phase == BandPhase::Wait && t.steeredLeft && t.steeredRight) {
        setTutorialBandPhase(b, BandPhase::Ok);
    }
}

inline bool notifyTutorialDriftBoost(TutorialState& t) {
    if (!t.active || t.step != TutorialStep::DriftBoost) return false;
    advanceTutorialStep(t, TutorialStep::MegaphonePursuit);
    return true;
}

inline bool notifyTutorialMegaphoneHitPolice(TutorialState& t) {
    if (!t.active || t.step != TutorialStep::MegaphonePursuit) return false;
    advanceTutorialStep(t, TutorialStep::RedLightYield);
    return true;
}

inline bool notifyTutorialRedLightYield(TutorialState& t) {
    if (!t.active || t.step != TutorialStep::RedLightYield) return false;
    advanceTutorialStep(t, TutorialStep::FreePractice);
    return true;
}

/// 畫面上五組可被教學隱藏的 HUD 元件（教學橫幅、事件 log、車輛與道路、[Esc] 暫停提示永遠顯示，不在此列）。
/// 預設全部為 true，也就是正式關卡的樣子。
struct HudVisibility {
    bool statusPanel  = true; // 左上：HP、護盾、大聲公數量、模式與 ID
    bool gps          = true; // 上方：4 線道 GPS 小地圖
    bool pursuitRadar = true; // 追捕雷達與後視鏡（本來就只在校警出現時才畫）
    bool speedometer  = true; // 右下：速度表
    bool scorePanel   = true; // 右上：分數與罰單
};

/// 教學第 step 步「累計」可見的元件。步驟順序即 enum 順序：
/// 1/4 加速與換道 → 全部隱藏（畫面上只有中央橫條與左下 [Esc] 標籤）；
/// 2/4 飄移 → 速度表、分數、GPS；3/4 大聲公 → +狀態欄、追捕圓圈與後視鏡；之後不再新增。
inline HudVisibility hudVisibilityForStep(TutorialStep step) {
    const int s = static_cast<int>(step);
    HudVisibility v{};
    v.speedometer  = (s >= static_cast<int>(TutorialStep::DriftBoost));
    v.scorePanel   = (s >= static_cast<int>(TutorialStep::DriftBoost));
    v.gps          = (s >= static_cast<int>(TutorialStep::DriftBoost));
    v.statusPanel  = (s >= static_cast<int>(TutorialStep::MegaphonePursuit));
    v.pursuitRadar = (s >= static_cast<int>(TutorialStep::MegaphonePursuit));
    return v;
}

/// 教學未啟用（正式關卡）時五項全部可見。
inline HudVisibility hudVisibilityFor(const TutorialState& t) {
    if (!t.active) return HudVisibility{};
    return hudVisibilityForStep(t.step);
}

/// 「本步驟剛出現、上一步還看不到」的元件，用來畫提示外框。第一步開場時，第一步的元件都算新出現。
inline HudVisibility hudNewlyUnlocked(const TutorialState& t) {
    const HudVisibility none{false, false, false, false, false};
    if (!t.active) return none;
    const HudVisibility now = hudVisibilityForStep(t.step);
    if (t.step == TutorialStep::LaneSwitch) return now;
    const HudVisibility prev = hudVisibilityForStep(
        static_cast<TutorialStep>(static_cast<int>(t.step) - 1));
    return HudVisibility{
        now.statusPanel  && !prev.statusPanel,
        now.gps          && !prev.gps,
        now.pursuitRadar && !prev.pursuitRadar,
        now.speedometer  && !prev.speedometer,
        now.scorePanel   && !prev.scorePanel,
    };
}

/// 進入某一步時，有新元件出現就回傳一句短說明（顯示在「完成」橫幅的第二行）；沒有就回傳空字串。
/// 這句話掛在「上一步完成」橫幅上。第 1 步的完成演出改由中央橫條負責、沒有完成橫幅，所以進第 2 步時沒有地方顯示，回傳空字串；
/// 第 2 步出現的車速表、分數與 GPS 靠各自的金色提示外框讓玩家注意到。
inline std::string getHudUnlockNote(TutorialStep entered) {
    switch (entered) {
        case TutorialStep::MegaphonePursuit: return "出現：左上耐久度與護盾、畫面中央的追捕圓圈";
        default:                             return "";
    }
}

inline TutorialPrompt getTutorialPrompt(const TutorialState& t) {
    switch (t.step) {
        case TutorialStep::LaneSwitch:
            return {"教學 1/4", "加速與換道",
                    "按住 [W] 加速到 " + std::to_string(static_cast<int>(kTutorialTargetSpeedKmh)) +
                    " km/h（右下是車速）\n再用 [A] [D] 左右換道（右上是分數）"};
        case TutorialStep::DriftBoost:
            return {"教學 2/4", "三段火花飄移加速", "按住 [Shift] + [A/D] 集出藍／橘／粉紅火花後放開，觸發渦輪加速！"};
        case TutorialStep::MegaphonePursuit:
            return {"教學 3/4", "大聲公擊退逼近校警", "校警已從後方超車並排！請直接按下 [Space 空白鍵] 發射大聲公震飛他！"};
        case TutorialStep::RedLightYield:
            return {"教學 4/4", "紅燈斑馬線停讓", "前方出現紅燈斑馬線！請按住 [S] 煞車減速至 12 km/h 以下禮讓行人！"};
        case TutorialStep::FreePractice:
            return {"教學完成！", "自由練習模式（無傷無限跑）", "你已掌握全部技巧！可繼續自由練習，或按 [Esc] 開啟暫停選單離開"};
    }
    return {};
}

} // namespace gta::sim
