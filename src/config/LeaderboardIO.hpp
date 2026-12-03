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

    /// Operator overloading for descending rank ordering with std::sort(..., std::greater<>{}).
    bool operator>(const LeaderboardEntry& rhs) const noexcept {
        if (score != rhs.score) return score > rhs.score;
        return playerId < rhs.playerId;
    }

    bool operator<(const LeaderboardEntry& rhs) const noexcept {
        return rhs > *this;
    }
};

struct SaveProfile {
    int unlockedMaxStageIdx  = 0;
    std::string lastPlayerId = "完全法克";
    std::unordered_map<std::string, std::vector<LeaderboardEntry>> boards;
};

class LeaderboardIO {
public:
    explicit LeaderboardIO(std::filesystem::path savePath);

    /// Loads leaderboard.json; throws core::SaveDataException if file exists but is corrupted.
    void loadOrSeedDefaults(SaveProfile& outProfile);

    /// Saves leaderboard.json; throws core::SaveDataException on I/O failure.
    void saveOrThrow(const SaveProfile& profile);

    /// Non-throwing convenience wrapper.
    bool save(const SaveProfile& profile, std::string& outError);

    static void recordScore(SaveProfile& profile, const std::string& stageId, const LeaderboardEntry& entry);

private:
    std::filesystem::path path_;
};

} // namespace gta::config
