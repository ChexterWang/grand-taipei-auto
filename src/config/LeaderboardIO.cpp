#include "config/LeaderboardIO.hpp"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace gta::config {

using json = nlohmann::json;

LeaderboardIO::LeaderboardIO(std::filesystem::path savePath)
    : path_(std::move(savePath)) {}

void LeaderboardIO::loadOrSeedDefaults(SaveProfile& outProfile) {
    outProfile = SaveProfile{};
    outProfile.boards["stage_1"] = {
        {"完全法克", "NORMAL", 10086, "臺大交通安全大使"},
        {"椰林拓海", "VILLAIN", 8850, "椰林大道藤原拓海"},
        {"早八必勝", "NORMAL", 7420, "準時進教室駕駛"}
    };
    outProfile.boards["stage_2"] = {
        {"公館車神", "NORMAL", 14200, "臺大交通安全大使"},
        {"三寶剋星", "VILLAIN", 11900, "人間兇器 / 移動式神主牌"}
    };
    outProfile.boards["stage_3"] = {
        {"水溝蓋跑法", "NORMAL", 18600, "北宜飄移大師"}
    };
    outProfile.boards["stage_4"] = {
        {"沙塵暴車手", "VILLAIN", 25400, "末日狂飆傳說"}
    };

    try {
        std::ifstream ifs(path_);
        if (!ifs.is_open()) return;
        json root;
        ifs >> root;
        outProfile.unlockedMaxStageIdx = root.value("unlocked_max_stage_idx", 0);
        outProfile.lastPlayerId        = root.value("last_player_id", std::string("完全法克"));
        if (root.contains("boards") && root["boards"].is_object()) {
            for (auto it = root["boards"].begin(); it != root["boards"].end(); ++it) {
                std::vector<LeaderboardEntry> list;
                if (it.value().is_array()) {
                    for (const auto& row : it.value()) {
                        list.push_back(LeaderboardEntry{
                            row.value("player_id", "無名車神"),
                            row.value("mode", "NORMAL"),
                            row.value("score", 0),
                            row.value("title", "駕駛員")
                        });
                    }
                }
                outProfile.boards[it.key()] = std::move(list);
            }
        }
    } catch (...) {
        // Keep seeded defaults if save file is malformed
    }
}

bool LeaderboardIO::save(const SaveProfile& profile, std::string& outError) {
    try {
        json root;
        root["unlocked_max_stage_idx"] = profile.unlockedMaxStageIdx;
        root["last_player_id"]         = profile.lastPlayerId;
        json boardsObj = json::object();
        for (const auto& [stageId, entries] : profile.boards) {
            json arr = json::array();
            for (const auto& e : entries) {
                arr.push_back({
                    {"player_id", e.playerId},
                    {"mode", e.mode},
                    {"score", e.score},
                    {"title", e.title}
                });
            }
            boardsObj[stageId] = arr;
        }
        root["boards"] = boardsObj;

        std::error_code ec;
        std::filesystem::create_directories(path_.parent_path(), ec);
        std::ofstream ofs(path_);
        if (!ofs.is_open()) {
            outError = "Cannot open leaderboard save file: " + path_.string();
            return false;
        }
        ofs << root.dump(2) << "\n";
        outError.clear();
        return true;
    } catch (const std::exception& e) {
        outError = e.what();
        return false;
    }
}

void LeaderboardIO::recordScore(SaveProfile& profile, const std::string& stageId, const LeaderboardEntry& entry) {
    auto& list = profile.boards[stageId];
    list.push_back(entry);
    std::sort(list.begin(), list.end(), [](const LeaderboardEntry& a, const LeaderboardEntry& b) {
        return a.score > b.score;
    });
    if (list.size() > 10) {
        list.resize(10);
    }
}

} // namespace gta::config
