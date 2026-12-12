#include "GameMediator.h"

Base& GameMediator::baseFor(Faction faction) {
    return faction == Faction::PlayerTwo ? *secondBase : base;
}

const Base& GameMediator::baseFor(Faction faction) const {
    return faction == Faction::PlayerTwo ? *secondBase : base;
}

ResourceSystem& GameMediator::resourcesFor(Faction faction) {
    return faction == Faction::PlayerTwo ? *secondResources : resourceSystem;
}

const ResourceSystem& GameMediator::resourcesFor(Faction faction) const {
    return faction == Faction::PlayerTwo ? *secondResources : resourceSystem;
}

bool GameMediator::isBaseCell(const Position& position) const {
    return position == base.getPosition() || (secondBase && position == secondBase->getPosition());
}

void GameMediator::configureScenario(int players, int health, int maxUnits, const ResourceStock& stock,
                                       int buildingLimit, bool nearBase) {
    base.health = health;
    base.maxHealth = health;
    base.maxUnits = maxUnits;
    resourceSystem.wood = stock.wood;
    resourceSystem.metal = stock.metal;
    resourceSystem.energy = stock.energy;
    if (players == 2) {
        secondBase = std::make_unique<Base>(Position{ 13, 13 }, health, maxUnits);
        secondBase->setLogger(logger_);
        secondResources = std::make_unique<ResourceSystem>(stock, resourceSystem.getCapacity());
    }
    maxBuildings = buildingLimit;
    produceNearBase = nearBase;
}

void GameMediator::setScenarioTurn(int player, bool advance) {
    playerFaction = player == 0 ? Faction::Player : Faction::PlayerTwo;
    if (advance) ++turn;
}

void GameMediator::prepareScenarioTurn() {
    unitManager.startTurn(playerFaction);
    if (turn > 1) buildingManager.update(playerFaction);
}

int GameMediator::placeScenarioUnit(UnitType type, Faction faction, const Position& position) {
    if (!isCellFree(position) || !map.getTerrain(position).isPassable(type)) {
        throw std::logic_error("Клетка стартового юнита недоступна: " + toString(position));
    }
    return unitManager.createUnit(type, position, faction, map.getTerrain(position).getDefenseBonus(type))->getId();
}

int GameMediator::placeWaveUnit(UnitType type, int attack, int health) {
    const Position gate{ 6, 2 };
    const auto cell = isCellFree(gate) && map.getTerrain(gate).isPassable(type)
        ? std::optional<Position>{ gate } : findFreeCellNear(gate, type);
    if (!cell) throw std::logic_error("Нет свободной клетки для волны");
    const auto unit = unitManager.getUnitById(placeScenarioUnit(type, Faction::Enemy, *cell));
    unit->upgradeAttack(attack - unit->getDamage());
    unit->health = Health(health, unit->getMaxHealth());
    return unit->getId();
}

int GameMediator::resolveWave(int unitId) {
    const auto unit = unitManager.removeUnit(unitId);
    if (!unit) return 0;
    const int before = base.getHealth();
    base.takeDamage(unit->getDamage());
    return before - base.getHealth();
}

void GameMediator::attackWithGuards() {
    const auto units = unitManager.getUnits();
    for (const auto& guard : units) {
        if (guard->getFaction() != Faction::Enemy || !guard->isAlive()) continue;
        for (const auto& target : units) {
            if (target->getFaction() == playerFaction && target->isAlive() &&
                distance(guard->getPosition(), target->getPosition()) <= guard->getAttackRange()) {
                combatSystem.counterattack(*guard, *target);
                break;
            }
        }
    }
}

CommandResult GameMediator::attackBase(int attackerId) {
    CommandResult error;
    const auto attacker = findPlayerUnit(attackerId, error);
    if (!attacker) return error;
    if (!secondBase) return CommandResult::fail("На карте нет базы другого игрока");
    auto& target = baseFor(playerFaction == Faction::Player ? Faction::PlayerTwo : Faction::Player);
    if (!target.isAlive()) return CommandResult::fail("База уже уничтожена");
    if (attacker->hasActed()) return CommandResult::fail("Юнит уже действовал в этом ходу");
    if (distance(attacker->getPosition(), target.getPosition()) > attacker->getAttackRange()) {
        return CommandResult::fail("База вне дальности атаки");
    }

    attacker->actedThisTurn = true;
    attacker->currentOrder = UnitOrder::Attack;
    const int before = target.getHealth();
    target.takeDamage(attacker->getDamage() * (attacker->canCriticalHit() ? 2 : 1));
    const int damage = before - target.getHealth();
    logger_->record("INFO", "COMBAT", "Юнит #", attackerId, " атаковал базу ", toString(target.getPosition()),
        ": урон ", damage, ", осталось ", target.getHealth(), " HP");
    return CommandResult::ok("Атака базы: урон " + std::to_string(damage) +
        ", осталось " + std::to_string(target.getHealth()) + " HP", attackerId, damage);
}
