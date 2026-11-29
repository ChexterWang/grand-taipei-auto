#pragma once
#include <filesystem>
#include <string>
#include "config/GameConfig.hpp"

namespace gta::config {

class ConfigLoader {
public:
    explicit ConfigLoader(std::filesystem::path configPath);

    /// Load or reload game_config.json into outConfig. Returns false on parse/IO error.
    bool load(GameConfig& outConfig, std::string& outError);

    /// Poll file modification timestamp; reloads automatically if file changed on disk.
    bool pollHotReload(GameConfig& outConfig, std::string& outError);

    /// Save updated physics parameters back into game_config.json (used by ImGui tuning panel).
    bool savePhysicsToDisk(const PhysicsConfig& physics, std::string& outError);

    /// Read raw UTF-8 text of the config file (for CJK glyph codepoint extraction).
    std::string readRawText() const;

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::filesystem::file_time_type lastWriteTime_{};
    bool hasWriteTime_ = false;
};

} // namespace gta::config
