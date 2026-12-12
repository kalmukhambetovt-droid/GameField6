#pragma once
#include "GameSessionData.h"
#include <utility>

class Base;
class GameMap;
class GameMediator;
class UnitManager;
class ResourceSystem;

class GameState {
private:
    GameMediator& world_;

public:
    GameSessionData data;

    GameState(GameSessionData settings, GameMediator& world)
        : world_(world), data(std::move(settings)) {}

    GameMediator& getWorld() { return world_; }
    const Base& getBase(int player) const;
    const UnitManager& getUnits() const;
    const GameMap& getTerrainMap() const;
    const ResourceSystem& getResources(int player) const;
    int getTurnNumber() const;
};

class IGameRules {
public:
    virtual ~IGameRules() = default;
    virtual GameMode getMode() const = 0;
    virtual void setup(GameState& state) const = 0;
    virtual bool isVictory(const GameState& state) const = 0;
    virtual bool isDefeat(const GameState& state) const = 0;
    virtual int getMaxActionsPerTurn() const = 0;
    virtual int getStartingPlayer() const = 0;
    virtual int getMaxBuildings() const = 0;
    virtual bool producesNearBase() const { return false; }
    virtual bool isTurnLimitReached(const GameState&) const { return false; }
    virtual void afterAction(GameState& state) const = 0;
    virtual void endTurn(GameState& state) const = 0;
    virtual void beginNextTurn(GameState& state) const = 0;
    virtual void validate(const GameState& state) const = 0;
};

class CaptureTerritoryRules : public IGameRules {
public:
    static constexpr int kTurnLimit = 60;
    static constexpr int kBaseHealth = 500;
    static constexpr int kMaxUnits = 10;
    GameMode getMode() const override { return GameMode::Capture; }
    void setup(GameState& state) const override;
    bool isVictory(const GameState& state) const override;
    bool isDefeat(const GameState& state) const override;
    int getMaxActionsPerTurn() const override { return 3; }
    int getStartingPlayer() const override { return 0; }
    int getMaxBuildings() const override { return 8; }
    bool producesNearBase() const override { return true; }
    bool isTurnLimitReached(const GameState& state) const override;
    void afterAction(GameState& state) const override;
    void endTurn(GameState& state) const override;
    void beginNextTurn(GameState&) const override {}
    void validate(const GameState& state) const override;
};

class SurvivalRules : public IGameRules {
private:
    void spawnWave(GameState& state) const;

public:
    static constexpr int kWaves = 15;
    static constexpr int kBaseHealth = 300;
    static constexpr int kMaxUnits = 8;

    GameMode getMode() const override { return GameMode::Survival; }
    void setup(GameState& state) const override;
    bool isVictory(const GameState& state) const override;
    bool isDefeat(const GameState& state) const override;
    int getMaxActionsPerTurn() const override { return 4; }
    int getStartingPlayer() const override { return 0; }
    int getMaxBuildings() const override { return 5; }
    void afterAction(GameState&) const override {}
    void endTurn(GameState& state) const override;
    void beginNextTurn(GameState& state) const override;
    void validate(const GameState& state) const override;
};
