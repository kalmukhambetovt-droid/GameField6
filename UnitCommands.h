#pragma once
#include "Command.h"
#include "UnitTypeInfo.h"
#include "GameTypes.h"

class CreateUnitCommand : public Command {
private:
    UnitType type;
    int x;
    int y;
    void apply() override;
public:
    CreateUnitCommand(std::shared_ptr<GameMediator> mediator, UnitType unitType, int posX, int posY);

    std::string getName() const override { return "CreateUnitCommand"; }
    std::string describe() const override;
};

class MoveUnitCommand : public Command {
private:
    int unitId;
    int targetX;
    int targetY;
    void apply() override;
public:
    MoveUnitCommand(std::shared_ptr<GameMediator> mediator, int id, int x, int y);

    std::string getName() const override { return "MoveUnitCommand"; }
    std::string describe() const override;
};

class AttackCommand : public Command {
private:
    int attackerId;
    int targetId;
    AttackTarget targetKind;
    void apply() override;
public:
    AttackCommand(std::shared_ptr<GameMediator> mediator, int attacker, int target,
                  AttackTarget kind = AttackTarget::Unit);

    std::string getName() const override { return "AttackCommand"; }
    std::string describe() const override;
};

class CollectResourceCommand : public Command {
private:
    int unitId;
    int resourcePointId;
    void apply() override;
public:
    CollectResourceCommand(std::shared_ptr<GameMediator> mediator, int id, int pointId);

    std::string getName() const override { return "CollectResourceCommand"; }
    std::string describe() const override;
};

class HealCommand : public Command {
private:
    int unitId;
    int targetId;    // id юнита-пациента для медика или id госпиталя
    HealMode mode;
    void apply() override;
public:
    HealCommand(std::shared_ptr<GameMediator> mediator, int id, int target, HealMode healMode = HealMode::Medic);

    std::string getName() const override { return "HealCommand"; }
    std::string describe() const override;
};
