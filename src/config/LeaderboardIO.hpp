#pragma once
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace gta::config {

struct LeaderboardEntry {
    std::string playerId;
    std::string mode;  // "NORMAL" or "VILLAIN"
    int score = 0;
    std::string title;
};

struct SaveProfile {
    int unlockedMaxStageIdx = 0;
    std::string lastPlayerId = "完全法克";
    std::unordered_map<std::string, std::vector<LeaderboardEntry>> boards;
};

class LeaderboardIO {
public:
    explicit LeaderboardIO(std::filesystem::path savePath);

    void loadOrSeedDefaults(SaveProfile& outProfile);
    bool save(const SaveProfile& profile, std::string& outError);
    static void recordScore(SaveProfile& profile, const std::string& stageId, const LeaderboardEntry& entry);

private:
    std::filesystem::path path_;
};

} // namespace gta::config
