#pragma once
#include "Command.h"
#include "GameTypes.h"
#include "UnitTypeInfo.h"
#include "BuildingTypeInfo.h"

class GameFacade;

class StatsCommand : public Command {
private:
    StatsScope scope;
    int unitId;
    void apply() override;
public:
    StatsCommand(std::shared_ptr<GameMediator> mediator, StatsScope statsScope, int id = 0);

    bool storesInHistory() const override { return false; }
    std::string getName() const override { return "StatsCommand"; }
    std::string describe() const override;
};

class EndTurnCommand : public Command {
private:
    int turns;
    void apply() override;
public:
    EndTurnCommand(std::shared_ptr<GameMediator> mediator, int count = 1);

    std::string getName() const override { return "EndTurnCommand"; }
    std::string describe() const override;
};

class SpawnEnemyUnitCommand : public Command {
private:
    UnitType type;
    int x;
    int y;
    void apply() override;
public:
    SpawnEnemyUnitCommand(std::shared_ptr<GameMediator> mediator, UnitType unitType, int posX, int posY);

    std::string getName() const override { return "SpawnEnemyUnitCommand"; }
    std::string describe() const override;
};

class SpawnEnemyBuildingCommand : public Command {
private:
    BuildingType type;
    int x;
    int y;
    void apply() override;
public:
    SpawnEnemyBuildingCommand(std::shared_ptr<GameMediator> mediator, BuildingType buildingType, int posX, int posY);

    std::string getName() const override { return "SpawnEnemyBuildingCommand"; }
    std::string describe() const override;
};

class InteractCommand : public Command {
private:
    int unitId;
    void apply() override;
public:
    InteractCommand(std::shared_ptr<GameMediator> mediator, int id)
        : Command(std::move(mediator)), unitId(id) {}
    std::string getName() const override { return "InteractCommand"; }
    std::string describe() const override { return getName() + ": " + "юнит #" + std::to_string(unitId); }
};

class ChangeTerrainCommand : public Command {
private:
    std::string type;
    Position cell;
    void apply() override;
public:
    ChangeTerrainCommand(std::shared_ptr<GameMediator> mediator, const std::string& terrain, const Position& position)
        : Command(std::move(mediator)), type(terrain), cell(position) {}
    std::string getName() const override { return "ChangeTerrainCommand"; }
    std::string describe() const override { return getName() + ": " + type + " в " + toString(cell); }
};

class SaveCommand : public Command {
private:
    const GameFacade& game;
    std::string filename;
    void apply() override;
public:
    SaveCommand(std::shared_ptr<GameMediator> mediator, const GameFacade& facade, std::string path);
    bool storesInHistory() const override { return false; }
    std::string getName() const override { return "save"; }
    std::string describe() const override { return getName() + " " + filename; }
};

class LoadCommand : public Command {
private:
    GameFacade& game;
    std::string filename;
    void apply() override;
public:
    LoadCommand(std::shared_ptr<GameMediator> mediator, GameFacade& facade, std::string path);
    bool storesInHistory() const override { return false; }
    std::string getName() const override { return "load"; }
    std::string describe() const override { return getName() + " " + filename; }
};
