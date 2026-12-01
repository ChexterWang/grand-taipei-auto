#pragma once
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace gta::sim {

/// 事件 log 的分類（決定該行左側色條的顏色）：得分、扣分、護盾、資訊，另有飄移三階（藍、橘、粉）各自的色條。
enum class LogKind { Gain, Loss, Shield, Info, DriftBlue, DriftOrange, DriftPink };

/// 小標的顏色類別：得分金、扣分紅、金額橘、護盾綠、資訊灰。
enum class LogTagTone { Gold, Red, Orange, Green, Grey };

struct LogTag {
    std::string text;
    LogTagTone tone = LogTagTone::Grey;
};

struct LogEntry {
    LogKind kind = LogKind::Info;
    std::string text;           // 主文字，例如「撞上公車」
    std::vector<LogTag> tags;   // 0 到 kLogMaxTags 個小標，例如「耐久 -1」
    float ageSec = 0.0f;        // 已存活秒數
};

/// 最多同時顯示的行數；第 6 筆進來時擠掉最舊的。
inline constexpr std::size_t kLogMaxRows = 5;
/// 每一筆的存活秒數，最後 kLogFadeSec 秒淡出。
inline constexpr float kLogLifeSec = 4.5f;
inline constexpr float kLogFadeSec = 0.6f;
inline constexpr std::size_t kLogMaxTags = 3;

struct EventLog {
    std::vector<LogEntry> rows; // 由舊到新；畫的時候最新的在最下面
};

inline void logPush(EventLog& log, LogKind kind, std::string text, std::vector<LogTag> tags = {}) {
    if (tags.size() > kLogMaxTags) tags.resize(kLogMaxTags);
    LogEntry e;
    e.kind = kind;
    e.text = std::move(text);
    e.tags = std::move(tags);
    log.rows.push_back(std::move(e));
    while (log.rows.size() > kLogMaxRows) log.rows.erase(log.rows.begin());
}

/// 每個固定步長呼叫一次：所有行的存活時間加 dt，並移除已達 kLogLifeSec 的行。
inline void logTick(EventLog& log, float dt) {
    for (auto& r : log.rows) r.ageSec += dt;
    log.rows.erase(std::remove_if(log.rows.begin(), log.rows.end(),
                                  [](const LogEntry& e) { return e.ageSec >= kLogLifeSec; }),
                   log.rows.end());
}

/// 這一行目前的不透明度：前段維持 1，最後 kLogFadeSec 秒線性降到 0。
inline float logRowAlpha(const LogEntry& e) {
    const float fadeStart = kLogLifeSec - kLogFadeSec;
    if (e.ageSec <= fadeStart) return 1.0f;
    return std::clamp(1.0f - (e.ageSec - fadeStart) / kLogFadeSec, 0.0f, 1.0f);
}

inline void logClear(EventLog& log) { log.rows.clear(); }

} // namespace gta::sim
