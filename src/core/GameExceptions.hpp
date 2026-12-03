#pragma once
#include <stdexcept>
#include <string>

namespace gta::core {

/// Base exception class for domain-specific runtime errors in Grand Taipei Auto.
class GameException : public std::runtime_error {
public:
    explicit GameException(const std::string& msg) : std::runtime_error(msg) {}
};

/// Thrown when game_config.json cannot be opened or contains invalid JSON structure.
class ConfigLoadException : public GameException {
public:
    explicit ConfigLoadException(const std::string& msg)
        : GameException("ConfigLoadException: " + msg) {}
};

/// Thrown when leaderboard.json cannot be read or written safely.
class SaveDataException : public GameException {
public:
    explicit SaveDataException(const std::string& msg)
        : GameException("SaveDataException: " + msg) {}
};

} // namespace gta::core
