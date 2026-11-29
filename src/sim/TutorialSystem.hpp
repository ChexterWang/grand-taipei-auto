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

struct TutorialState {
    bool active          = false;
    TutorialStep step    = TutorialStep::LaneSwitch;
    bool steeredLeft     = false;
    bool steeredRight    = false;
    bool spawnedStepObj  = false;
    float stepTimer      = 0.0f;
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
    t.step           = next;
    t.spawnedStepObj = false;
    t.stepTimer      = 0.0f;
}

inline bool notifyTutorialSteer(TutorialState& t, float steerInput) {
    if (!t.active || t.step != TutorialStep::LaneSwitch) return false;
    if (steerInput < -0.5f) t.steeredLeft  = true;
    if (steerInput >  0.5f) t.steeredRight = true;
    if (t.steeredLeft && t.steeredRight) {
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

inline TutorialPrompt getTutorialPrompt(const TutorialState& t) {
    switch (t.step) {
        case TutorialStep::LaneSwitch:
            return {"教學 1/4", "平滑 4 線道換道", "請分別按 [A] 向左與 [D] 向右切換車道（可按住 [W] 加速）"};
        case TutorialStep::DriftBoost:
            return {"教學 2/4", "三段火花飄移加速", "按住 [Shift] + [A/D] 集出藍／橘／粉紅火花後放開，觸發渦輪加速！"};
        case TutorialStep::MegaphonePursuit:
            return {"教學 3/4", "大聲公擊退逼近校警", "校警已從後方超車並排！請直接按下 [Space 空白鍵] 發射大聲公震飛他！"};
        case TutorialStep::RedLightYield:
            return {"教學 4/4", "紅燈斑馬線停讓", "前方出現紅燈斑馬線！請按住 [S] 煞車減速至 12 km/h 以下禮讓行人！"};
        case TutorialStep::FreePractice:
            return {"教學完成！", "自由練習模式（無傷無限跑）", "你已掌握全部技巧！可繼續自由練習，或按 [Esc] 返回主選單挑戰正式關卡！"};
    }
    return {};
}

} // namespace gta::sim
