#pragma once
#include <string>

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

/// 第 1 步要求的車速：玩家起步是 42 km/h，按住 [W] 不到半秒就會超過。
/// 教學模式不開測速照相，所以超過關卡速限也不會被開單。
inline constexpr float kTutorialTargetSpeedKmh = 60.0f;

struct TutorialState {
    bool active          = false;
    TutorialStep step    = TutorialStep::LaneSwitch;
    bool steeredLeft     = false;
    bool steeredRight    = false;
    bool reachedSpeed    = false; // 第 1 步：是否曾加速到 kTutorialTargetSpeedKmh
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
    t.clearedStep    = t.step;
    t.step           = next;
    t.spawnedStepObj = false;
    t.stepTimer      = 0.0f;
    t.clearSec       = kTutorialClearSec;
}

/// 每個固定步長呼叫一次：累計步驟時間，並讓「完成」橫幅倒數到 0（不會變負）。
inline void tickTutorial(TutorialState& t, float dt) {
    t.stepTimer += dt;
    t.clearSec   = (t.clearSec > dt) ? (t.clearSec - dt) : 0.0f;
}

/// 剛完成某一步時的橫幅文字，例如「教學 1/4 完成！」。
inline std::string getTutorialClearedLabel(TutorialStep cleared) {
    switch (cleared) {
        case TutorialStep::LaneSwitch:       return "教學 1/4 完成！";
        case TutorialStep::DriftBoost:       return "教學 2/4 完成！";
        case TutorialStep::MegaphonePursuit: return "教學 3/4 完成！";
        case TutorialStep::RedLightYield:    return "教學 4/4 完成！";
        case TutorialStep::FreePractice:     return "";
    }
    return "";
}

/// 每個固定步長呼叫一次（傳入目前車速）：第 1 步中只要曾達到目標車速就記下來。
inline void notifyTutorialSpeed(TutorialState& t, float speedKmh) {
    if (!t.active || t.step != TutorialStep::LaneSwitch) return;
    if (speedKmh >= kTutorialTargetSpeedKmh) t.reachedSpeed = true;
}

/// 第 1 步「加速與換道」：左右各換道一次，而且車速曾達到目標，三項都滿足才完成。
/// 每次呼叫都會重新判斷，所以最後一項是在換道之後才滿足也會在下一次呼叫時完成。
inline bool notifyTutorialSteer(TutorialState& t, float steerInput) {
    if (!t.active || t.step != TutorialStep::LaneSwitch) return false;
    if (steerInput < -0.5f) t.steeredLeft  = true;
    if (steerInput >  0.5f) t.steeredRight = true;
    if (t.steeredLeft && t.steeredRight && t.reachedSpeed) {
        advanceTutorialStep(t, TutorialStep::DriftBoost);
        return true;
    }
    return false;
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

/// 畫面上五組可被教學隱藏的 HUD 元件（教學橫幅、toast、車輛與道路、[Esc] 暫停提示永遠顯示，不在此列）。
/// 預設全部為 true，也就是正式關卡的樣子。
struct HudVisibility {
    bool statusPanel  = true; // 左上：HP、護盾、大聲公數量、模式與 ID
    bool gps          = true; // 上方：4 線道 GPS 小地圖
    bool pursuitRadar = true; // 追捕雷達與後視鏡（本來就只在校警出現時才畫）
    bool speedometer  = true; // 右下：速度表
    bool scorePanel   = true; // 右上：分數與罰單
};

/// 教學第 step 步「累計」可見的元件。步驟順序即 enum 順序：
/// 1/4 加速與換道 → 速度表、分數；2/4 飄移 → +GPS；3/4 大聲公 → +狀態欄、追捕雷達；之後不再新增。
inline HudVisibility hudVisibilityForStep(TutorialStep step) {
    const int s = static_cast<int>(step);
    HudVisibility v{};
    v.speedometer  = true;
    v.scorePanel   = true;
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
/// 第一步沒有「上一步完成」橫幅，它的元件介紹直接寫在第一步的說明文字裡。
inline std::string getHudUnlockNote(TutorialStep entered) {
    switch (entered) {
        case TutorialStep::DriftBoost:       return "出現：上方 GPS 小地圖";
        case TutorialStep::MegaphonePursuit: return "出現：左上耐久度與護盾、追捕距離條";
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
