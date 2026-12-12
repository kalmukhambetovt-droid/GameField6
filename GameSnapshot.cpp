#include "GameSnapshot.h"
#include "GameMediator.h"

GameSnapshot::GameSnapshot(GameMediator& game) {
    auto& units = game.unitManager;
    auto& buildings = game.buildingManager;
    const auto saveBase = [this](Base& base, ResourceSystem& resources) {
        save(base.health, base.defenseLevel, base.resources, base.units, base.buildings,
            base.lostUnits, base.lostBuildings, base.technologies);
        save(resources.wood, resources.metal, resources.energy, resources.capacity,
            resources.allocations, resources.points);
    };

    save(game.turn, game.map);
    save(units.units, units.nextUnitId, units.attackUpgrade, units.armorUpgrade,
        units.secondAttackUpgrade, units.secondArmorUpgrade);
    save(buildings.buildings, buildings.nextBuildingId);
    saveBase(game.base, game.resourceSystem);
    if (game.secondBase) saveBase(*game.secondBase, *game.secondResources);
    for (const auto& entry : game.neutralObjects)
        save(entry.second->isUsed, entry.second->charges);

    // сохраняем значения в исходных объектах, база и менеджер видят одного и того же юнита
    for (const auto& unit : units.units) {
        save(unit->health, unit->armor, unit->damage, unit->position, unit->currentOrder,
            unit->movePoints, unit->stuckTurns, unit->terrainDefense, unit->actedThisTurn, unit->rangeBonus);
    }
    for (const auto& building : buildings.buildings) {
        save(building->health, building->buildProgress);
        if (auto producer = std::dynamic_pointer_cast<ProductionBuilding>(building))
            save(producer->queue, producer->nextTicket);
        if (auto lab = std::dynamic_pointer_cast<Laboratory>(building)) save(lab->research);
    }
}

void GameSnapshot::restore() noexcept {
    // сначала состояние объектов, затем владеющие ими контейнеры
    for (auto it = restoreSteps.rbegin(); it != restoreSteps.rend(); ++it) (*it)();
    restoreSteps.clear();
}
