#pragma once
#include "GameMemento.h"
#include <iosfwd>
#include <string_view>

class GameFacade;

struct ValidatedSave {
    int version;
    std::uint32_t checksum;
    std::string body;
};

class FileValidator {
public:
    static constexpr const char* kSignature = "GAME_SAVE_V1";
    static constexpr const char* kScenarioSignature = "GAME_SAVE_V2";
    static constexpr std::size_t kMaxBodySize = 16 * 1024 * 1024;
    static std::uint32_t crc32(std::string_view bytes);
    static int validateSignature(std::istream& input);
    static void validateVersion(std::istream& input, int version);
    static std::pair<std::uint32_t, std::string> validateChecksum(std::istream& input);
    static ValidatedSave validate(std::istream& input);
    static bool validate(const std::string& filename);
};

class GameSaver {
public:
    static void save(const GameFacade& game, const std::string& filename);
};

class GameLoader {
public:
    static GameMemento load(const std::string& filename);
};

std::string serializeMemento(const GameMemento& memento);
