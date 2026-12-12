#include "GameRules.h"
#include "GameMediator.h"
#include <iterator>

namespace {

constexpr Position controlCells[] = { {6, 2}, {8, 7}, {11, 11} };

bool playerDefeated(const GameState& state, int player) {
    const auto& base = state.getBase(player);
    return !base.isAlive() || base.getUnitCount() == 0;
}

void checkScenario(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(std::string("Некорректное состояние сценария: ") + message);
}

int waveAttack(int wave) {
    return wave == SurvivalRules::kWaves ? 54 : 8 + 2 * (wave - 1);
}

int waveHealth(int wave) {
    return wave == SurvivalRules::kWaves ? 200 : 20 + 2 * wave;
}

}

const Base& GameState::getBase(int player) const { return world_.getBase(player); }
const UnitManager& GameState::getUnits() const { return world_.getUnits(); }
const GameMap& GameState::getTerrainMap() const { return world_.getMap(); }
const ResourceSystem& GameState::getResources(int player) const { return world_.getResources(player); }
int GameState::getTurnNumber() const { return world_.getTurn(); }

void CaptureTerritoryRules::setup(GameState& state) const {
    auto& world = state.getWorld();
    world.configureScenario(state.data.playerCount, kBaseHealth, kMaxUnits, {160, 140, 80}, getMaxBuildings(), producesNearBase());
    world.placeScenarioUnit(UnitType::Infantry, Faction::Player, {3, 2});
    world.placeScenarioUnit(UnitType::Scout, Faction::Player, {3, 3});
    if (state.data.playerCount == 2) {
        world.placeScenarioUnit(UnitType::Infantry, Faction::PlayerTwo, {12, 12});
        world.placeScenarioUnit(UnitType::Scout, Faction::PlayerTwo, {13, 12});
    }
    for (const auto& cell : controlCells) state.data.points.push_back({ cell });
    world.placeScenarioUnit(UnitType::Scout, Faction::Enemy, {7, 3});
    world.placeScenarioUnit(UnitType::Scout, Faction::Enemy, {10, 7});
    world.placeScenarioUnit(UnitType::Infantry, Faction::Enemy, {12, 11});
}

bool CaptureTerritoryRules::isVictory(const GameState& state) const {
    const int player = state.data.currentPlayer;
    return state.data.scores[player] == static_cast<int>(state.data.points.size()) ||
        (state.data.playerCount == 2 && playerDefeated(state, 1 - player));
}

bool CaptureTerritoryRules::isDefeat(const GameState& state) const {
    return playerDefeated(state, state.data.currentPlayer);
}

bool CaptureTerritoryRules::isTurnLimitReached(const GameState& state) const {
    return state.getTurnNumber() >= kTurnLimit;
}

void CaptureTerritoryRules::afterAction(GameState& state) const {
    const int player = state.data.currentPlayer;
    const Faction faction = player == 0 ? Faction::Player : Faction::PlayerTwo;
    for (auto& point : state.data.points) {
        const auto unit = state.getUnits().getUnitAt(point.position);
        if (!unit || unit->getFaction() != faction || point.owner == player) continue;
        if (point.owner >= 0) --state.data.scores[point.owner];
        point.owner = player;
        ++state.data.scores[player];
    }
}

void CaptureTerritoryRules::endTurn(GameState& state) const {
    state.getWorld().attackWithGuards();
}

void CaptureTerritoryRules::validate(const GameState& state) const {
    const auto& data = state.data;
    checkScenario(data.points.size() == std::size(controlCells) && data.wave == 0 && data.waveUnitId == 0 &&
        state.getTurnNumber() <= kTurnLimit, "точки или ход захвата");
    std::array<int, 2> scores{};
    for (size_t i = 0; i < data.points.size(); ++i) {
        const auto& point = data.points[i];
        checkScenario(point.position == controlCells[i] && point.owner >= -1 && point.owner < data.playerCount,
            "клетка или владелец контрольной точки");
        if (point.owner >= 0) ++scores[point.owner];
    }
    checkScenario(data.scores == scores, "очки контрольных точек");
    for (int player = 0; player < data.playerCount; ++player) {
        const auto& base = state.getBase(player);
        const Position baseCell = player == 0 ? Position{2, 2} : Position{13, 13};
        checkScenario(base.getPosition() == baseCell && base.getMaxHealth() == kBaseHealth &&
            base.getMaxUnits() == kMaxUnits && base.getBuildingCount() <= getMaxBuildings(),
            "ограничения базы сценария захвата");
    }
}

void SurvivalRules::setup(GameState& state) const {
    state.getWorld().configureScenario(1, kBaseHealth, kMaxUnits, {90, 90, 45}, getMaxBuildings(), producesNearBase());
    state.getWorld().changeTerrain("forest", {4, 1});
    state.getWorld().changeTerrain("forest", {4, 3});
    for (int y = 1; y <= 3; ++y) {
        state.getWorld().placeScenarioUnit(UnitType::Infantry, Faction::Player, {5, y});
    }
    spawnWave(state);
}

void SurvivalRules::spawnWave(GameState& state) const {
    const int wave = state.data.wave + 1;
    const auto type = wave == kWaves ? UnitType::Tank : UnitType::Scout;
    state.data.waveUnitId = state.getWorld().placeWaveUnit(type, waveAttack(wave), waveHealth(wave));
    state.data.wave = wave;
}

bool SurvivalRules::isVictory(const GameState& state) const {
    return state.data.wave == kWaves && state.data.waveUnitId == 0 && state.getBase(0).isAlive();
}

bool SurvivalRules::isDefeat(const GameState& state) const {
    return !state.getBase(0).isAlive();
}

void SurvivalRules::endTurn(GameState& state) const {
    state.getWorld().resolveWave(state.data.waveUnitId);
    state.data.waveUnitId = 0;
}

void SurvivalRules::beginNextTurn(GameState& state) const {
    spawnWave(state);
}

void SurvivalRules::validate(const GameState& state) const {
    const auto& data = state.data;
    const auto& base = state.getBase(0);
    checkScenario(data.playerCount == 1 && data.points.empty() && data.scores == std::array<int, 2>{} &&
        data.wave > 0 && data.wave <= kWaves && data.wave == state.getTurnNumber() && data.waveUnitId >= 0,
        "номер волны");
    checkScenario(base.getPosition() == Position{2, 2} && base.getMaxHealth() == kBaseHealth &&
        base.getMaxUnits() == kMaxUnits && base.getBuildingCount() <= getMaxBuildings(),
        "ограничения базы выживания");

    const auto waveUnit = state.getUnits().getUnitById(data.waveUnitId);
    const bool resolved = data.result == GameResult::Victory || data.result == GameResult::Defeat;
    checkScenario(resolved == (data.waveUnitId == 0), "состояние волны");
    const auto type = data.wave == kWaves ? UnitType::Tank : UnitType::Scout;
    checkScenario(!waveUnit || (waveUnit->getFaction() == Faction::Enemy && waveUnit->getUnitType() == type &&
        waveUnit->getDamage() == waveAttack(data.wave) && waveUnit->getHealth() <= waveHealth(data.wave)),
        "боец волны");
    checkScenario(state.getUnits().count(Faction::Enemy) == (waveUnit ? 1 : 0), "отряд текущей волны");
}
