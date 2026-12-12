#pragma once
#include "BuildingTypeInfo.h"
#include "GameTypes.h"
#include "GameSessionData.h"
#include "ResourcePoint.h"
#include "UnitTypeInfo.h"
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct UnitData {
    int id;
    UnitType type;
    Faction faction;
    Position position;
    int health;
    int attack;
    int armor;
    UnitOrder currentOrder;
    int actionPoints;
    int stuckTurns;
    int terrainDefense;
    bool actedThisTurn;
    int rangeBonus;
};

struct BuildingData {
    int id;
    BuildingType type;
    Faction faction;
    Position position;
    int health;
    int buildProgress;
};

struct BaseData {
    Position position;
    int health;
    int maxHealth;
    int defenseLevel;
    int maxUnits;
    int currentUnits;
    int delivered;
    ResourceStock stock;
    int capacity;
    std::vector<std::pair<int, ResourceStock>> allocations;
    std::vector<ResourcePoint> resourcePoints;
    std::vector<BuildingData> buildings;
    std::vector<UnitData> lostUnits;
    std::vector<BuildingData> lostBuildings;
    std::vector<std::string> technologies;
};

struct MapData {
    int width;
    int height;
    std::vector<std::string> terrainTypes;  // по строке символов ландшафта на ряд карты
};

struct NeutralObjectData {
    std::string type;
    Position position;
    bool isUsed;
    int charges;
};

struct ProductionOrderData {
    int ticket;
    UnitType type;
    int turnsLeft;
};

struct ProductionQueueData {
    int buildingId;
    int nextTicket;
    std::vector<ProductionOrderData> orders;
};

struct ResearchData {
    int buildingId;
    std::string technologyId;
    int turnsLeft;
};

struct GameProgressData {
    int turnNumber;
    int nextUnitId;
    int nextBuildingId;
    int attackUpgrade;
    int armorUpgrade;
    std::vector<ProductionQueueData> productionQueue;
    std::vector<ResearchData> currentResearch;
    int secondAttackUpgrade = 0;
    int secondArmorUpgrade = 0;
};

// снимок хранит только значения, а создать его могут через посредника фасад и загрузчик
class GameMemento {
    friend class GameMediator;
    friend class GameFacade;
    friend class GameLoader;
private:
    std::vector<UnitData> unitsData;
    BaseData baseData;
    MapData mapData;
    std::vector<NeutralObjectData> neutralObjectsData;
    GameProgressData gameProgressData;
    std::optional<BaseData> secondBaseData;
    std::optional<GameSessionData> sessionData;
    int version;
    std::uint32_t checksum;

    GameMemento(std::vector<UnitData> units, BaseData base, MapData map,
                std::vector<NeutralObjectData> objects, GameProgressData progress,
                int formatVersion, std::uint32_t crc)
        : unitsData(std::move(units)), baseData(std::move(base)), mapData(std::move(map)),
          neutralObjectsData(std::move(objects)), gameProgressData(std::move(progress)),
          version(formatVersion), checksum(crc) {}

public:
    static constexpr int kVersion = 1;
    static constexpr int kScenarioVersion = 2;
    GameMemento(const GameMemento&) = default;
    GameMemento(GameMemento&&) noexcept = default;
    GameMemento& operator=(const GameMemento&) = delete;
    GameMemento& operator=(GameMemento&&) = delete;
    const std::vector<UnitData>& getUnitsData() const { return unitsData; }
    const BaseData& getBaseData() const { return baseData; }
    const MapData& getMapData() const { return mapData; }
    const std::vector<NeutralObjectData>& getNeutralObjectsData() const { return neutralObjectsData; }
    const GameProgressData& getGameProgressData() const { return gameProgressData; }
    const std::optional<BaseData>& getSecondBaseData() const { return secondBaseData; }
    const std::optional<GameSessionData>& getSessionData() const { return sessionData; }
    int getVersion() const { return version; }
    std::uint32_t getChecksum() const { return checksum; }
};
