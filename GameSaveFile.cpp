#include "GameSaveFile.h"
#include "GameFacade.h"
#include "third_party/json.hpp"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {

int readInt(const Json& value) {
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (number <= std::numeric_limits<int>::max()) return static_cast<int>(number);
    }
    else if (value.is_number_integer()) {
        const auto number = value.get<std::int64_t>();
        if (number >= std::numeric_limits<int>::min() && number <= std::numeric_limits<int>::max())
            return static_cast<int>(number);
    }
    throw std::runtime_error("Ожидалось целое число в диапазоне int");
}

int integer(const Json& value, const char* field) {
    try { return readInt(value.at(field)); }
    catch (const std::runtime_error& error) {
        throw std::runtime_error(std::string(field) + ": " + error.what());
    }
}

template<class Value, class Convert>
Json toList(const std::vector<Value>& values, Convert convert) {
    Json list = Json::array();
    for (const auto& value : values) list.push_back(convert(value));
    return list;
}

template<class Convert>
auto readList(const Json& value, Convert convert) {
    if (!value.is_array()) throw std::runtime_error("Ожидался массив JSON");
    std::vector<decltype(convert(value))> result;
    result.reserve(value.size());
    for (const auto& item : value) result.push_back(convert(item));
    return result;
}

std::string readString(const Json& value) { return value.get<std::string>(); }

Json positionJson(const Position& position) { return { {"x", position.x}, {"y", position.y} }; }
Position readPosition(const Json& value) { return { integer(value, "x"), integer(value, "y") }; }

Json stockJson(const ResourceStock& stock) {
    return { {"wood", stock.wood}, {"metal", stock.metal}, {"energy", stock.energy} };
}
ResourceStock readStock(const Json& value) {
    return { integer(value, "wood"), integer(value, "metal"), integer(value, "energy") };
}

const char* resourceName(ResourceType type) {
    switch (type) {
    case ResourceType::Wood: return "wood";
    case ResourceType::Metal: return "metal";
    case ResourceType::Energy: return "energy";
    }
    throw std::runtime_error("Неизвестный тип ресурса");
}

const char* factionName(Faction faction) {
    switch (faction) {
    case Faction::Player: return "player";
    case Faction::PlayerTwo: return "player2";
    case Faction::Enemy: return "enemy";
    }
    throw std::runtime_error("Неизвестная сторона объекта");
}

Faction readFaction(const Json& value) {
    const auto name = readString(value.at("faction"));
    if (name == "player") return Faction::Player;
    if (name == "player2") return Faction::PlayerTwo;
    if (name == "enemy") return Faction::Enemy;
    throw std::runtime_error("Неизвестная сторона объекта");
}

UnitType readUnitType(const Json& value) {
    const auto type = unitTypeFromString(readString(value.at("type")));
    if (!type) throw std::runtime_error("Неизвестный тип юнита");
    return *type;
}

Json unitJson(const UnitData& unit) {
    return { {"id", unit.id}, {"type", unitTypeToString(unit.type)},
        {"faction", factionName(unit.faction)}, {"position", positionJson(unit.position)},
        {"health", unit.health}, {"attack", unit.attack}, {"armor", unit.armor},
        {"currentOrder", static_cast<int>(unit.currentOrder)}, {"actionPoints", unit.actionPoints},
        {"stuckTurns", unit.stuckTurns}, {"terrainDefense", unit.terrainDefense},
        {"actedThisTurn", unit.actedThisTurn}, {"rangeBonus", unit.rangeBonus} };
}

UnitData readUnit(const Json& value) {
    const int order = integer(value, "currentOrder");
    if (order < 0 || order > static_cast<int>(UnitOrder::Stuck)) throw std::runtime_error("Неизвестный приказ юнита");
    if (!value.at("actedThisTurn").is_boolean()) throw std::runtime_error("actedThisTurn: ожидалось true или false");
    return { integer(value, "id"), readUnitType(value), readFaction(value), readPosition(value.at("position")),
        integer(value, "health"), integer(value, "attack"), integer(value, "armor"), static_cast<UnitOrder>(order),
        integer(value, "actionPoints"), integer(value, "stuckTurns"), integer(value, "terrainDefense"),
        value.at("actedThisTurn").get<bool>(), integer(value, "rangeBonus") };
}

Json buildingJson(const BuildingData& building) {
    return { {"id", building.id}, {"type", buildingTypeToString(building.type)},
        {"faction", factionName(building.faction)}, {"position", positionJson(building.position)},
        {"health", building.health}, {"buildProgress", building.buildProgress} };
}

BuildingData readBuilding(const Json& value) {
    const auto type = buildingTypeFromString(readString(value.at("type")));
    if (!type) throw std::runtime_error("Неизвестный тип здания");
    return { integer(value, "id"), *type, readFaction(value), readPosition(value.at("position")),
        integer(value, "health"), integer(value, "buildProgress") };
}

Json baseJson(const BaseData& base) {
    const auto allocations = toList(base.allocations, [](const auto& entry) {
        return Json{ {"buildingId", entry.first}, {"stock", stockJson(entry.second)} };
    });
    const auto points = toList(base.resourcePoints, [](const ResourcePoint& point) {
        return Json{ {"id", point.getId()}, {"name", point.getName()}, {"type", resourceName(point.getType())},
            {"position", positionJson(point.getPosition())}, {"remaining", point.getRemaining()} };
    });
    return { {"position", positionJson(base.position)}, {"health", base.health}, {"maxHealth", base.maxHealth},
        {"defenseLevel", base.defenseLevel}, {"maxUnits", base.maxUnits}, {"currentUnits", base.currentUnits},
        {"delivered", base.delivered}, {"stock", stockJson(base.stock)}, {"capacity", base.capacity},
        {"allocations", allocations}, {"resourcePoints", points}, {"buildings", toList(base.buildings, buildingJson)},
        {"lostUnits", toList(base.lostUnits, unitJson)}, {"lostBuildings", toList(base.lostBuildings, buildingJson)},
        {"technologies", base.technologies} };
}

BaseData readBase(const Json& value) {
    auto allocations = readList(value.at("allocations"), [](const Json& entry) {
        return std::make_pair(integer(entry, "buildingId"), readStock(entry.at("stock")));
    });
    auto points = readList(value.at("resourcePoints"), [](const Json& point) {
        const auto type = resourceTypeFromString(readString(point.at("type")));
        if (!type) throw std::runtime_error("Неизвестный ресурс в точке добычи");
        const int id = integer(point, "id"), remaining = integer(point, "remaining");
        if (id <= 0 || remaining < 0) throw std::runtime_error("ID или остаток ресурсной точки");
        return ResourcePoint(id, readString(point.at("name")), *type, readPosition(point.at("position")), remaining);
    });
    return { readPosition(value.at("position")), integer(value, "health"), integer(value, "maxHealth"),
        integer(value, "defenseLevel"), integer(value, "maxUnits"), integer(value, "currentUnits"),
        integer(value, "delivered"), readStock(value.at("stock")), integer(value, "capacity"),
        std::move(allocations), std::move(points), readList(value.at("buildings"), readBuilding),
        readList(value.at("lostUnits"), readUnit), readList(value.at("lostBuildings"), readBuilding),
        readList(value.at("technologies"), readString) };
}

Json mapJson(const MapData& map) {
    return { {"width", map.width}, {"height", map.height}, {"terrainTypes", map.terrainTypes} };
}

MapData readMap(const Json& value) {
    return { integer(value, "width"), integer(value, "height"), readList(value.at("terrainTypes"), readString) };
}

Json neutralJson(const NeutralObjectData& object) {
    return { {"type", object.type}, {"position", positionJson(object.position)},
        {"isUsed", object.isUsed}, {"charges", object.charges} };
}

NeutralObjectData readNeutral(const Json& value) {
    if (!value.at("isUsed").is_boolean()) throw std::runtime_error("isUsed: ожидалось true или false");
    return { readString(value.at("type")), readPosition(value.at("position")), value.at("isUsed").get<bool>(),
        integer(value, "charges") };
}

Json progressJson(const GameProgressData& progress) {
    const auto queues = toList(progress.productionQueue, [](const ProductionQueueData& queue) {
        const auto orders = toList(queue.orders, [](const ProductionOrderData& order) {
            return Json{ {"ticket", order.ticket}, {"type", unitTypeToString(order.type)}, {"turnsLeft", order.turnsLeft} };
        });
        return Json{ {"buildingId", queue.buildingId}, {"nextTicket", queue.nextTicket}, {"orders", orders} };
    });
    const auto research = toList(progress.currentResearch, [](const ResearchData& item) {
        return Json{ {"buildingId", item.buildingId}, {"technologyId", item.technologyId}, {"turnsLeft", item.turnsLeft} };
    });
    return { {"turnNumber", progress.turnNumber}, {"nextUnitId", progress.nextUnitId},
        {"nextBuildingId", progress.nextBuildingId}, {"attackUpgrade", progress.attackUpgrade},
        {"armorUpgrade", progress.armorUpgrade}, {"productionQueue", queues}, {"currentResearch", research} };
}

GameProgressData readProgress(const Json& value) {
    auto queues = readList(value.at("productionQueue"), [](const Json& queue) {
        auto orders = readList(queue.at("orders"), [](const Json& order) {
            return ProductionOrderData{ integer(order, "ticket"), readUnitType(order), integer(order, "turnsLeft") };
        });
        return ProductionQueueData{ integer(queue, "buildingId"), integer(queue, "nextTicket"), std::move(orders) };
    });
    auto research = readList(value.at("currentResearch"), [](const Json& item) {
        return ResearchData{ integer(item, "buildingId"), readString(item.at("technologyId")), integer(item, "turnsLeft") };
    });
    return { integer(value, "turnNumber"), integer(value, "nextUnitId"), integer(value, "nextBuildingId"),
        integer(value, "attackUpgrade"), integer(value, "armorUpgrade"), std::move(queues), std::move(research) };
}

Json sessionJson(const GameSessionData& session) {
    const auto points = toList(session.points, [](const ControlPoint& point) {
        return Json{ {"position", positionJson(point.position)}, {"owner", point.owner} };
    });
    return { {"mode", session.mode == GameMode::Capture ? "capture" : "survival"},
        {"playerCount", session.playerCount}, {"currentPlayer", session.currentPlayer},
        {"actionsLeft", session.actionsLeft}, {"scores", session.scores}, {"points", points},
        {"wave", session.wave}, {"waveUnitId", session.waveUnitId}, {"winner", session.winner},
        {"result", static_cast<int>(session.result)} };
}

GameSessionData readSession(const Json& value) {
    const auto mode = readString(value.at("mode"));
    if (mode != "capture" && mode != "survival") throw std::runtime_error("Неизвестный сценарий в сохранении");
    const int count = integer(value, "playerCount");
    const int player = integer(value, "currentPlayer");
    const int result = integer(value, "result");
    const auto scores = readList(value.at("scores"), readInt);
    if ((count != 1 && count != 2) || player < 0 || player >= count || scores.size() != 2 ||
        result < 0 || result > static_cast<int>(GameResult::Abandoned)) {
        throw std::runtime_error("Некорректное состояние сценария: состав игроков или результат");
    }
    auto points = readList(value.at("points"), [](const Json& point) {
        return ControlPoint{ readPosition(point.at("position")), integer(point, "owner") };
    });
    return { mode == "capture" ? GameMode::Capture : GameMode::Survival, count, player, integer(value, "actionsLeft"),
        { scores[0], scores[1] }, std::move(points), integer(value, "wave"), integer(value, "waveUnitId"),
        integer(value, "winner"), static_cast<GameResult>(result) };
}

// промежуточный файл находится рядом с целевым, чтобы переименование не меняло том
class SaveDirectory {
private:
    fs::path path;
    fs::path temporaryFile;
public:
    explicit SaveDirectory(fs::path target) : path(target += ".tmp"), temporaryFile(path / "save") {
        if (!fs::create_directory(path)) throw std::runtime_error("Имя временного каталога уже занято");
    }
    SaveDirectory(const SaveDirectory&) = delete;
    SaveDirectory& operator=(const SaveDirectory&) = delete;
    const fs::path& file() const { return temporaryFile; }
    ~SaveDirectory() noexcept {
        std::error_code error;
        fs::remove(temporaryFile, error);
        fs::remove(path, error);
    }
};

}

std::string serializeMemento(const GameMemento& memento) {
    const auto& progress = memento.getGameProgressData();
    Json root{ {"unitsData", toList(memento.getUnitsData(), unitJson)}, {"baseData", baseJson(memento.getBaseData())},
        {"mapData", mapJson(memento.getMapData())},
        {"neutralObjectsData", toList(memento.getNeutralObjectsData(), neutralJson)},
        {"gameProgressData", progressJson(progress)} };
    if (const auto& session = memento.getSessionData()) root["sessionData"] = sessionJson(*session);
    if (const auto& secondBase = memento.getSecondBaseData()) {
        root["secondBaseData"] = baseJson(*secondBase);
        root["gameProgressData"]["secondAttackUpgrade"] = progress.secondAttackUpgrade;
        root["gameProgressData"]["secondArmorUpgrade"] = progress.secondArmorUpgrade;
    }
    return root.dump();
}

std::uint32_t FileValidator::crc32(std::string_view bytes) {
    std::uint32_t crc = 0xffffffffu;
    for (unsigned char byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

int FileValidator::validateSignature(std::istream& input) {
    char signature[16]{};
    if (input.getline(signature, sizeof signature)) {
        const std::string_view name(signature, static_cast<size_t>(input.gcount() - 1));
        if (name == kSignature) return GameMemento::kVersion;
        if (name == kScenarioSignature) return GameMemento::kScenarioVersion;
    }
    throw std::runtime_error("Неверная сигнатура файла (ожидалась GAME_SAVE_V1 или GAME_SAVE_V2)");
}

void FileValidator::validateVersion(std::istream& input, int version) {
    char field[12]{};
    if (!input.getline(field, sizeof field) ||
        std::string_view(field, static_cast<size_t>(input.gcount() - 1)) != std::to_string(version))
        throw std::runtime_error("Версия сохранения не поддерживается");
}

std::pair<std::uint32_t, std::string> FileValidator::validateChecksum(std::istream& input) {
    char field[10]{};
    if (!input.getline(field, sizeof field) || input.gcount() != 9)
        throw std::runtime_error("Неверный формат CRC32");
    std::uint32_t expected = 0;
    const auto end = field + 8;
    const auto parsed = std::from_chars(field, end, expected, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != end) throw std::runtime_error("Неверный формат CRC32");
    std::string body;
    char buffer[8192];
    do {
        input.read(buffer, sizeof buffer);
        body.append(buffer, static_cast<size_t>(input.gcount()));
        if (body.size() > kMaxBodySize) throw std::runtime_error("Тело сохранения больше 16 МиБ");
    } while (input);
    if (input.bad() || !input.eof()) throw std::ios_base::failure("Ошибка чтения файла сохранения");
    if (crc32(body) != expected) throw std::runtime_error("Контрольная сумма CRC32 не совпадает");
    return { expected, std::move(body) };
}

ValidatedSave FileValidator::validate(std::istream& input) {
    const int version = validateSignature(input);
    validateVersion(input, version);
    auto [crc, body] = validateChecksum(input);
    return { version, crc, std::move(body) };
}

bool FileValidator::validate(const std::string& filename) {
    try {
        std::ifstream input(fs::u8path(filename), std::ios::binary);
        if (!input) return false;
        validate(input);
        return true;
    }
    catch (const std::runtime_error&) { return false; }
}

void GameSaver::save(const GameFacade& game, const std::string& filename) {
    const GameMemento memento = game.createMemento();
    const std::string body = serializeMemento(memento);
    if (body.size() > FileValidator::kMaxBodySize) throw std::runtime_error("Тело сохранения больше 16 МиБ");
    const auto target = fs::u8path(filename);
    const SaveDirectory temporary(target);
    {
        std::ofstream output(temporary.file(), std::ios::binary);
        if (!output) throw std::ios_base::failure("Не удалось открыть файл на запись: " + filename);
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.imbue(std::locale::classic());
        const char* signature = memento.getVersion() == GameMemento::kScenarioVersion
            ? FileValidator::kScenarioSignature : FileValidator::kSignature;
        output << signature << '\n' << memento.getVersion() << '\n'
            << std::hex << std::setw(8) << std::setfill('0') << FileValidator::crc32(body) << '\n';
        output.write(body.data(), static_cast<std::streamsize>(body.size()));
        output.close();   // ошибка записи буфера обнаруживается до замены сохранения
    }
    fs::rename(temporary.file(), target);
}

GameMemento GameLoader::load(const std::string& filename) {
    std::ifstream input(fs::u8path(filename), std::ios::binary);
    if (!input) throw std::ios_base::failure("Не удалось открыть файл сохранения: " + filename);
    const auto [version, crc, body] = FileValidator::validate(input);
    try {
        const auto root = Json::parse(body, [](int depth, Json::parse_event_t, Json&) {
            if (depth > 16) throw std::runtime_error("Слишком глубокая вложенность JSON");
            return true;
        });
        GameMemento memento(readList(root.at("unitsData"), readUnit), readBase(root.at("baseData")),
            readMap(root.at("mapData")), readList(root.at("neutralObjectsData"), readNeutral),
            readProgress(root.at("gameProgressData")), version, crc);
        if (version == GameMemento::kScenarioVersion) {
            memento.sessionData = readSession(root.at("sessionData"));
            if (memento.sessionData->playerCount == 2) {
                memento.secondBaseData = readBase(root.at("secondBaseData"));
                memento.gameProgressData.secondAttackUpgrade = integer(root.at("gameProgressData"), "secondAttackUpgrade");
                memento.gameProgressData.secondArmorUpgrade = integer(root.at("gameProgressData"), "secondArmorUpgrade");
            }
        }
        if ((!memento.secondBaseData && root.contains("secondBaseData")) ||
            (!memento.sessionData && root.contains("sessionData"))) {
            throw std::runtime_error("Раздел сценария не соответствует версии или числу игроков");
        }
        return memento;
    }
    catch (const Json::exception& error) {
        throw std::runtime_error(std::string("Некорректный JSON сохранения: ") + error.what());
    }
}
