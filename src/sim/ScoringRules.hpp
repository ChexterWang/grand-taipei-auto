#pragma once
#include <algorithm>
#include <string>

namespace gta::sim {

enum class GameMode { Normal, Villain };

/// Clear, unambiguous end-of-run outcomes displayed to the player.
enum class RunOutcome {
    None,
    Completed, // Reached target distance / stage goal
    Caught,    // Overtaken and blocked in front by pursuing Campus Police
    Crashed,   // Hit hard obstacles too many times (HP reached 0)
    Stalled    // Speed remained 0 km/h past the 2.5s stall warning
};

struct RunStats {
    GameMode mode         = GameMode::Normal;
    RunOutcome outcome    = RunOutcome::None;
    float elapsedSec      = 0.0f;
    float distanceM       = 0.0f;
    int score             = 1000;
    int tickets           = 0;
    int finesNtd          = 0;
    int grazeCount        = 0;
    int combo             = 0;
    int softCasualties    = 0;
    int animalCasualties  = 0;
    int hp                = 3;
    int maxHp             = 3;
    int shield            = 1;
    int megaphoneCount    = 1;
    float invincibleTimer = 0.0f;
};

/// 狀態面板的血條：紅色 3 格（耐久度）固定，綠色 0 到 3 格（護盾）。撞擊時綠格先消失。
inline constexpr int kHpSlotCount     = 3;
inline constexpr int kShieldSlotCount = 3;

struct HpSlots {
    int redLit        = 0; // 亮的紅格數（耐久度）
    int greenLit      = 0; // 亮的綠格數（護盾）
    int remainingHits = 0; // 還能撞幾次 = 綠格 + 紅格
};

inline HpSlots hpSlots(const RunStats& stats) {
    HpSlots h{};
    h.redLit        = std::clamp(stats.hp, 0, kHpSlotCount);
    h.greenLit      = std::clamp(stats.shield, 0, kShieldSlotCount);
    h.remainingHits = h.redLit + h.greenLit;
    return h;
}

struct ImpactResolution {
    bool shieldAbsorbed = false;
    bool gameOver       = false;
    int scoreDelta      = 0;
    int fineDelta       = 0;
    float wantedHeat    = 0.0f;
};

inline ImpactResolution resolveSoftImpact(RunStats& stats, bool isProtectedAnimal, int bountyBase) {
    ImpactResolution res{};
    if (isProtectedAnimal) stats.animalCasualties++;
    else stats.softCasualties++;

    if (stats.mode == GameMode::Villain) {
        stats.combo++;
        res.scoreDelta = bountyBase * std::min(4, stats.combo);
        stats.score += res.scoreDelta;
        res.wantedHeat = isProtectedAnimal ? 28.0f : 18.0f;
    } else {
        stats.combo = 0;
        res.scoreDelta = -500;
        res.fineDelta  = isProtectedAnimal ? 2400 : 1200;
        stats.score    = std::max(0, stats.score + res.scoreDelta);
        stats.finesNtd += res.fineDelta;
        res.wantedHeat = 12.0f;
    }
    return res;
}

inline ImpactResolution resolveHardImpact(RunStats& stats) {
    ImpactResolution res{};
    stats.combo = 0;
    if (stats.shield > 0) {
        stats.shield--;
        res.shieldAbsorbed = true;
    } else {
        stats.hp = std::max(0, stats.hp - 1);
        res.gameOver = (stats.hp <= 0);
    }
    return res;
}

inline std::string outcomeHeadline(RunOutcome outcome) {
    switch (outcome) {
        case RunOutcome::Completed: return "STAGE CLEAR！成功抵達終點！";
        case RunOutcome::Caught:    return "CAUGHT！遭追捕校警超車攔停！";
        case RunOutcome::Crashed:   return "CRASHED！車體撞擊損毀報銷！";
        case RunOutcome::Stalled:   return "STALLED！車速歸零熄火拋錨！";
        case RunOutcome::None:      return "";
    }
    return "";
}

inline std::string outcomeDetail(RunOutcome outcome) {
    switch (outcome) {
        case RunOutcome::Completed: return "恭喜完成本關距離目標，已解鎖下一階段關卡！";
        case RunOutcome::Caught:    return "後方校警切到前方將你攔停！下次記得用 [Space] 大聲公或 [Shift] 飄移加速甩開！";
        case RunOutcome::Crashed:   return "連續撞擊公車／違停貨車導致耐久度歸零，記得撿取綠色乖乖補充護盾！";
        case RunOutcome::Stalled:   return "在非紅燈狀態下停止過久導致熄火，按住 [W] 保持前進！";
        case RunOutcome::None:      return "";
    }
    return "";
}

inline std::string computeDrivingTitle(const RunStats& stats, bool isWin) {
    if (isWin && stats.softCasualties == 0 && stats.animalCasualties == 0 && stats.tickets == 0) {
        return "臺大交通安全大使";
    }
    if (stats.outcome == RunOutcome::Caught) {
        return "水源阿伯頭號通緝犯";
    }
    if (stats.tickets >= 4) {
        return "椰林大道藤原拓海";
    }
    if (stats.softCasualties + stats.animalCasualties >= 4) {
        return "人間兇器 / 移動式神主牌";
    }
    if (!isWin && stats.elapsedSec < 20.0f) {
        return "駕照雞腿換的";
    }
    return (stats.mode == GameMode::Villain) ? "公館通緝犯" : "準時進教室駕駛";
}

} // namespace gta::sim
