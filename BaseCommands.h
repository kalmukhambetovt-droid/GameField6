#pragma once
#include "Command.h"
#include "BuildingTypeInfo.h"
#include "UnitTypeInfo.h"
#include "ResourceStock.h"
#include <string>

// команды управления базой

class BuildBuildingCommand : public Command {
private:
    BuildingType buildingType;
    int x;
    int y;
    void apply() override;
public:
    BuildBuildingCommand(std::shared_ptr<GameMediator> mediator, BuildingType type, int posX, int posY);

    std::string getName() const override { return "BuildBuildingCommand"; }
    std::string describe() const override;
};

class ResearchCommand : public Command {
private:
    std::string technologyId;
    void apply() override;
public:
    ResearchCommand(std::shared_ptr<GameMediator> mediator, std::string technology);

    std::string getName() const override { return "ResearchCommand"; }
    std::string describe() const override;
};

class DistributeResourcesCommand : public Command {
private:
    ResourceType from;       
    DistributionTarget to;  
    int amount;
    void apply() override;
public:
    DistributeResourcesCommand(std::shared_ptr<GameMediator> mediator, ResourceType resource,
                               const DistributionTarget& target, int count);

    std::string getName() const override { return "DistributeResourcesCommand"; }
    std::string describe() const override;
};

class ProduceUnitCommand : public Command {
private:
    int buildingId;
    UnitType unitType;
    void apply() override;
public:
    ProduceUnitCommand(std::shared_ptr<GameMediator> mediator, int building, UnitType type);

    std::string getName() const override { return "ProduceUnitCommand"; }
    std::string describe() const override;
};
