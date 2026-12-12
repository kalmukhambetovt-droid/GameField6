#pragma once
#include "IMediator.h"
#include "NeutralObject.h"
#include <map>
#include "CommandTypes.h"
#include "Base.h"
#include "UnitManager.h"
#include "BuildingManager.h"
#include "ResourceSystem.h"
#include "CombatSystem.h"
#include "GameMap.h"
#include "GameMemento.h"
#include "GameSessionData.h"
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <utility>


class GameMediator : public IMediator, public IObserver {
    friend class GameSnapshot;
    friend class GameSession;
private:

    struct PrivateTag {
        explicit PrivateTag() = default;
    };

    std::shared_ptr<ILogger> logger_;
    std::weak_ptr<IObserver> observer_;
    std::map<std::pair<int, int>, std::unique_ptr<NeutralObject>> neutralObjects;
    void onUnitEvent(const UnitEvent& event) override;
    int turn;
    Base base;
    UnitManager unitManager;
    BuildingManager buildingManager;
    ResourceSystem resourceSystem;
    CombatSystem combatSystem;
    GameMap map;
    std::unique_ptr<Base> secondBase;
    std::unique_ptr<ResourceSystem> secondResources;
    Faction playerFaction = Faction::Player;
    int maxBuildings = 0;
    bool produceNearBase = false;

    Base& baseFor(Faction faction);
    const Base& baseFor(Faction faction) const;
    ResourceSystem& resourcesFor(Faction faction);
    const ResourceSystem& resourcesFor(Faction faction) const;
    Base& activeBase() { return baseFor(playerFaction); }
    const Base& activeBase() const { return baseFor(playerFaction); }
    ResourceSystem& activeResources() { return resourcesFor(playerFaction); }
    const ResourceSystem& activeResources() const { return resourcesFor(playerFaction); }
    bool isBaseCell(const Position& position) const;
    void setScenarioTurn(int player, bool advance);
    void prepareScenarioTurn();

    static constexpr int kMapSize = 16;
    static constexpr int kSpawnRadius = 5;   // юнит появляется у базы
    static constexpr int kBuildRadius = 8;   // строить можно недалеко от базы
    static constexpr int kMaxTurnsAtOnce = 20;

    void setupWorld();
    void connect(const std::shared_ptr<GameMediator>& self);
    // Заполняет только новый посредник, пока fromMemento ещё не вернул его фасаду.
    void restoreNewWorld(const GameMemento& memento);
    bool isCellFree(const Position& position, int ignoreUnitId = 0) const;
    std::optional<Position> findFreeCellNear(const Position& center, UnitType type,
        const Position* basePosition = nullptr) const;
    // клетка рядом с целью, до которой юнит дойдёт в этом ходу, и цена пути
    std::optional<std::pair<Position, int>> findApproach(const Unit& unit, const Position& target) const;
    std::shared_ptr<Unit> findPlayerUnit(int unitId, CommandResult& error) const;
    std::shared_ptr<Building> resolveDistributionTarget(const DistributionTarget& target) const;
    void walkTo(Unit& unit, const Position& target, int cost);

    void notifyUnitCreated(const std::shared_ptr<Unit>& unit) override;
    void notifyResourceCollected(int unitId, ResourceType type, int amount) override;
    void notifyCombatResolved(const CombatReport& report) override;
    void notifyBuildingCompleted(const std::shared_ptr<Building>& building) override;
    void notifyResearchCompleted(int laboratoryId, const std::string& technologyId) override;
    bool notifyProductionFinished(int buildingId, UnitType type) override;
    void notifyResourcesProduced(int buildingId, const ResourceStock& amount) override;

    // части статистики
    std::string summaryStats() const;
    std::string unitStats() const;
    std::string unitStatus(int unitId) const;
    std::string buildingStats() const;
    std::string resourceStats() const;
    std::string researchStats() const;
    std::string mapView() const;

public:
    GameMediator(PrivateTag, std::shared_ptr<ILogger> logger);
    static std::shared_ptr<GameMediator> create(std::shared_ptr<ILogger> logger);
    static std::shared_ptr<GameMediator> create(std::ostream& logStream);
    static std::shared_ptr<GameMediator> fromMemento(const GameMemento& memento, std::shared_ptr<ILogger> logger);
    GameMemento createMemento() const;

    GameMediator(const GameMediator&) = delete;
    GameMediator& operator=(const GameMediator&) = delete;
    GameMediator(GameMediator&&) = delete;
    GameMediator& operator=(GameMediator&&) = delete;

    CommandResult createUnit(UnitType type, const Position& position);
    CommandResult spawnEnemyUnit(UnitType type, const Position& position);
    CommandResult spawnEnemyBuilding(BuildingType type, const Position& position);
    CommandResult interact(int unitId);
    CommandResult changeTerrain(const std::string& type, const Position& cell);
    CommandResult moveUnit(int unitId, const Position& target);
    CommandResult resolveCombat(int attackerId, int targetId);
    CommandResult attackBuilding(int attackerId, int buildingId);
    CommandResult attackBase(int attackerId);
    CommandResult collectResource(int unitId, int resourcePointId);
    CommandResult healUnit(int healerId, int targetId);
    CommandResult healAtHospital(int unitId, int hospitalId);
    CommandResult buildBuilding(BuildingType type, const Position& position);
    CommandResult startResearch(const std::string& technologyId);
    CommandResult distributeResources(ResourceType type, const DistributionTarget& target, int amount);
    CommandResult produceUnit(int buildingId, UnitType type);
    CommandResult advanceTurn(int turns);
    CommandResult getStats(StatsScope scope, int unitId = 0) const;

    int getTurn() const { return turn; }
    const Base& getBase() const { return activeBase(); }
    const Base& getBase(int player) const { return baseFor(player == 0 ? Faction::Player : Faction::PlayerTwo); }
    const ResourceSystem& getResources(int player) const {
        return resourcesFor(player == 0 ? Faction::Player : Faction::PlayerTwo);
    }
    void configureScenario(int players, int health, int maxUnits, const ResourceStock& stock,
        int buildingLimit, bool nearBase);
    int placeScenarioUnit(UnitType type, Faction faction, const Position& position);
    int placeWaveUnit(UnitType type, int attack, int health);
    int resolveWave(int unitId);
    void attackWithGuards();
    const UnitManager& getUnits() const { return unitManager; }
    const BuildingManager& getBuildings() const { return buildingManager; }
    const ResourceSystem& getResources() const { return activeResources(); }
    const GameMap& getMap() const { return map; }
};
