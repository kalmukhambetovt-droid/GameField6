#include "GameMemento.h"
#include "GameMediator.h"
#include "TerrainTypes.h"
#include <set>

namespace {

void requireState(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(std::string("Некорректное состояние: ") + message);
}

std::unique_ptr<Terrain> makeTerrain(char type) {
    switch (type) {
    case '.': return std::make_unique<Plains>();
    case 'f': return std::make_unique<Forest>();
    case '~': return std::make_unique<Swamp>();
    case '^': return std::make_unique<Mountains>();
    }
    throw std::runtime_error("Неизвестный тип ландшафта в сохранении");
}

std::unique_ptr<NeutralObject> makeNeutralObject(const std::string& type) {
    if (type == "Trap") return std::make_unique<Trap>();
    if (type == "TreasureChest") return std::make_unique<TreasureChest>();
    if (type == "EnergySource") return std::make_unique<EnergySource>();
    if (type == "Altar") return std::make_unique<Altar>();
    throw std::runtime_error("Неизвестный нейтральный объект в сохранении: " + type);
}

}

GameMemento GameMediator::createMemento() const {
    const auto copyUnit = [](const Unit& unit) {
        return UnitData{ unit.getId(), unit.getUnitType(), unit.getFaction(), unit.getPosition(),
            unit.getHealth(), unit.getDamage(), unit.getBaseArmor(), unit.getOrder(), unit.getMovePoints(),
            unit.getStuckTurns(), unit.getTerrainDefense(), unit.hasActed(), unit.rangeBonus };
    };

    const auto copyBase = [&copyUnit](const Base& base, const ResourceSystem& resources) {
        BaseData result{ base.position, base.health, base.maxHealth, base.defenseLevel, base.maxUnits,
            base.getUnitCount(), base.resources, resources.getStock(), resources.capacity,
            {}, resources.points, {}, {}, {}, base.technologies };
        for (const auto& allocation : resources.allocations) result.allocations.push_back(allocation);
        for (const auto& unit : base.lostUnits) result.lostUnits.push_back(copyUnit(*unit));
        return result;
    };
    auto baseData = copyBase(base, resourceSystem);
    std::optional<BaseData> secondBaseData;
    if (secondBase) secondBaseData = copyBase(*secondBase, *secondResources);

    std::vector<UnitData> unitsData;
    for (const auto& unit : unitManager.units) unitsData.push_back(copyUnit(*unit));

    GameProgressData progress{ turn, unitManager.nextUnitId, buildingManager.nextBuildingId,
        unitManager.attackUpgrade, unitManager.armorUpgrade, {}, {},
        unitManager.secondAttackUpgrade, unitManager.secondArmorUpgrade };
    const auto copyBuilding = [&progress](const Building& building) {
        const int id = building.getId();
        if (const auto* producer = dynamic_cast<const ProductionBuilding*>(&building)) {
            ProductionQueueData queue{ id, producer->nextTicket, {} };
            for (const auto& order : producer->queue)
                queue.orders.push_back({ order.ticket, order.type, order.turnsLeft });
            progress.productionQueue.push_back(std::move(queue));
        }
        if (const auto* lab = dynamic_cast<const Laboratory*>(&building); lab && lab->research)
            progress.currentResearch.push_back({ id, lab->research->technologyId, lab->research->turnsLeft });
        return BuildingData{ id, building.getType(), building.getFaction(), building.getPosition(),
            building.getHealth(), building.getBuildProgress() };
    };
    for (const auto& building : buildingManager.buildings) baseData.buildings.push_back(copyBuilding(*building));
    for (const auto& building : base.lostBuildings) baseData.lostBuildings.push_back(copyBuilding(*building));
    if (secondBaseData) {
        for (const auto& building : secondBase->lostBuildings)
            secondBaseData->lostBuildings.push_back(copyBuilding(*building));
    }

    MapData mapData{ map.getWidth(), map.getHeight(), {} };
    for (int y = 0; y < mapData.height; ++y) {
        std::string row;
        for (int x = 0; x < mapData.width; ++x) row += map.getTerrain({ x, y }).getSymbol();
        mapData.terrainTypes.push_back(std::move(row));
    }

    std::vector<NeutralObjectData> objects;
    for (const auto& entry : neutralObjects) {
        const auto& object = *entry.second;
        objects.push_back({ object.getName(), { entry.first.first, entry.first.second }, object.isUsed, object.charges });
    }
    // CRC вычисляется по байтам JSON при записи, а загруженный снимок хранит CRC файла
    GameMemento memento(std::move(unitsData), std::move(baseData), std::move(mapData),
        std::move(objects), std::move(progress), GameMemento::kVersion, 0);
    memento.secondBaseData = std::move(secondBaseData);
    return memento;
}

std::shared_ptr<GameMediator> GameMediator::fromMemento(const GameMemento& memento, std::shared_ptr<ILogger> logger) {
    auto mediator = std::make_shared<GameMediator>(PrivateTag{}, std::move(logger));
    mediator->connect(mediator);
    mediator->restoreNewWorld(memento);
    return mediator;
}

void GameMediator::restoreNewWorld(const GameMemento& memento) {
    const auto& mapData = memento.getMapData();
    const auto& baseData = memento.getBaseData();
    const auto& otherData = memento.getSecondBaseData();
    const auto& progress = memento.getGameProgressData();

    requireState(mapData.width > 0 && mapData.width <= 256 && mapData.height > 0 && mapData.height <= 256 &&
        mapData.terrainTypes.size() == static_cast<size_t>(mapData.height), "размеры карты");
    map = GameMap(mapData.width, mapData.height);
    for (int y = 0; y < mapData.height; ++y) {
        const auto& row = mapData.terrainTypes[y];
        requireState(row.size() == static_cast<size_t>(mapData.width), "длина ряда карты");
        for (int x = 0; x < mapData.width; ++x) map.setTerrain({ x, y }, makeTerrain(row[x]));
    }

    const auto restoreBase = [&](const BaseData& baseData, Base& base, ResourceSystem& resourceSystem) {
        requireState(map.inBounds(baseData.position) && baseData.maxHealth > 0 && baseData.health >= 0 &&
            baseData.health <= baseData.maxHealth && baseData.defenseLevel >= 0 && baseData.maxUnits > 0 &&
            baseData.currentUnits >= 0 && baseData.currentUnits <= baseData.maxUnits && baseData.delivered >= 0,
            "параметры базы");
        base.position = baseData.position;
        base.health = baseData.health;
        base.maxHealth = baseData.maxHealth;
        base.defenseLevel = baseData.defenseLevel;
        base.maxUnits = baseData.maxUnits;
        base.resources = baseData.delivered;
        for (const auto& id : baseData.technologies) {
            requireState(TechnologyInfo::find(id) && !base.hasTechnology(id), "список изученных технологий");
            base.technologies.push_back(id);
        }
        const auto& stock = baseData.stock;
        requireState(baseData.capacity > 0 && stock.wood >= 0 && stock.wood <= baseData.capacity &&
            stock.metal >= 0 && stock.metal <= baseData.capacity && stock.energy >= 0 && stock.energy <= baseData.capacity,
            "запасы склада и его вместимость");
        resourceSystem = ResourceSystem(stock, baseData.capacity);
        for (const auto& point : baseData.resourcePoints) {
            requireState(map.inBounds(point.getPosition()) && !resourceSystem.findPointAt(point.getPosition()) &&
                !resourceSystem.findPoint(point.getId()), "клетка или ID ресурсной точки");
            resourceSystem.addResourcePoint(point);
        }
    };
    restoreBase(baseData, base, resourceSystem);
    if (otherData) {
        requireState(otherData->position != baseData.position && otherData->resourcePoints.empty() &&
            otherData->buildings.empty(), "данные второй базы");
        secondBase = std::make_unique<Base>(otherData->position);
        secondBase->setLogger(logger_);
        secondResources = std::make_unique<ResourceSystem>(ResourceStock{}, 1);
        restoreBase(*otherData, *secondBase, *secondResources);
    }
    requireState(progress.turnNumber > 0 && progress.nextUnitId > 0 && progress.nextBuildingId > 0 &&
        progress.attackUpgrade >= 0 && progress.attackUpgrade <= 3 &&
        progress.armorUpgrade >= 0 && progress.armorUpgrade <= 1 &&
        progress.secondAttackUpgrade >= 0 && progress.secondAttackUpgrade <= 3 &&
        progress.secondArmorUpgrade >= 0 && progress.secondArmorUpgrade <= 1 &&
        (otherData || (progress.secondAttackUpgrade == 0 && progress.secondArmorUpgrade == 0)),
        "номер хода, счётчики ID и улучшения");
    turn = progress.turnNumber;
    unitManager.nextUnitId = progress.nextUnitId;
    unitManager.attackUpgrade = progress.attackUpgrade;
    unitManager.armorUpgrade = progress.armorUpgrade;
    unitManager.secondAttackUpgrade = progress.secondAttackUpgrade;
    unitManager.secondArmorUpgrade = progress.secondArmorUpgrade;
    buildingManager.nextBuildingId = progress.nextBuildingId;

    std::set<std::pair<int, int>> occupied{ { base.position.x, base.position.y } };
    if (otherData) occupied.emplace(otherData->position.x, otherData->position.y);
    for (const auto& point : baseData.resourcePoints) {
        const auto& pos = point.getPosition();
        requireState(occupied.emplace(pos.x, pos.y).second, "ресурсная точка на клетке базы");
    }
    const auto checkFaction = [&](Faction faction) {
        requireState(faction != Faction::PlayerTwo || otherData.has_value(), "отсутствует база второго игрока");
    };
    const auto place = [&](const Position& position, bool alive) {
        requireState(map.inBounds(position), "координаты объекта за картой");
        requireState(!alive || occupied.emplace(position.x, position.y).second, "два объекта на одной клетке");
    };
    std::set<int> unitIds;
    const auto restoreUnit = [&](const UnitData& data, bool alive, Faction owner = Faction::Player) {
        checkFaction(data.faction);
        requireState(data.id > 0 && data.id < progress.nextUnitId && unitIds.insert(data.id).second,
            "ID юнита");
        place(data.position, alive);
        const auto& info = UnitTypeInfo::getInfo(data.type);
        const auto& terrain = map.getTerrain(data.position);
        const int armorUpgrade = data.faction == Faction::PlayerTwo ? progress.secondArmorUpgrade : progress.armorUpgrade;
        requireState((alive ? data.health > 0 : data.health == 0 && data.faction == owner) &&
            data.health <= info.getMaxHealth() && data.attack >= info.getDamage() && data.attack <= 1000000 &&
            data.armor >= info.getArmor() && data.armor <= info.getArmor() + armorUpgrade &&
            data.actionPoints >= 0 && data.actionPoints <= info.getMoveRange() &&
            data.stuckTurns >= 0 && data.stuckTurns <= 1 && data.terrainDefense >= 0 && data.terrainDefense <= 3 &&
            data.rangeBonus >= 0 && data.rangeBonus <= 1000000 &&
            (!alive || (terrain.isPassable(data.type) && data.terrainDefense == terrain.getDefenseBonus(data.type))),
            "характеристики юнита");
        std::shared_ptr<Unit> unit(unitManager.factories.createUnit(data.type, data.id, data.faction, data.position));
        unit->health = Health(data.health, info.getMaxHealth());
        unit->damage.upgrade(data.attack - info.getDamage());
        unit->armor = Armor(data.armor);
        unit->currentOrder = data.currentOrder;
        unit->movePoints = data.actionPoints;
        unit->stuckTurns = data.stuckTurns;
        unit->terrainDefense = data.terrainDefense;
        unit->actedThisTurn = data.actedThisTurn;
        unit->rangeBonus = data.rangeBonus;
        unit->setLogger(logger_);
        if (alive) unit->subscribe(observer_.lock());
        return unit;
    };
    for (const auto& data : memento.getUnitsData()) {
        const auto unit = restoreUnit(data, true);
        unitManager.units.push_back(unit);
        if (data.faction != Faction::Enemy) baseFor(data.faction).units.push_back(unit);
    }
    for (const auto& data : baseData.lostUnits) base.lostUnits.push_back(restoreUnit(data, false));
    requireState(base.getUnitCount() == baseData.currentUnits, "число бойцов базы");
    if (otherData) {
        for (const auto& data : otherData->lostUnits) secondBase->lostUnits.push_back(restoreUnit(data, false, Faction::PlayerTwo));
        requireState(secondBase->getUnitCount() == otherData->currentUnits, "число бойцов второй базы");
    }

    std::map<int, std::shared_ptr<Building>> buildings;
    const auto restoreBuilding = [&](const BuildingData& data, bool alive, Faction owner = Faction::Player) {
        checkFaction(data.faction);
        requireState(data.id > 0 && data.id < progress.nextBuildingId && buildings.count(data.id) == 0, "ID здания");
        place(data.position, alive);
        const auto& info = BuildingTypeInfo::getInfo(data.type);
        requireState((alive ? data.health > 0 : data.health == 0 && data.faction == owner) &&
            data.health <= info.getMaxHealth() && data.buildProgress >= 0 && data.buildProgress <= info.getBuildTurns() &&
            (!alive || map.getTerrain(data.position).isBuildable()), "характеристики здания");
        auto building = BuildingManager::makeBuilding(data.type, data.id, data.faction, data.position, false);
        building->health = Health(data.health, info.getMaxHealth());
        building->buildProgress = data.buildProgress;
        buildings.emplace(data.id, building);
        return building;
    };
    for (const auto& data : baseData.buildings) {
        const auto building = restoreBuilding(data, true);
        buildingManager.buildings.push_back(building);
        if (data.faction != Faction::Enemy) baseFor(data.faction).buildings.push_back(building);
    }
    for (const auto& data : baseData.lostBuildings) base.lostBuildings.push_back(restoreBuilding(data, false));

    if (otherData) {
        for (const auto& data : otherData->lostBuildings)
            secondBase->lostBuildings.push_back(restoreBuilding(data, false, Faction::PlayerTwo));
    }

    const auto restoreAllocations = [&](const BaseData& owner, Faction faction) {
        for (const auto& [id, allocation] : owner.allocations) {
            const auto building = buildingManager.getBuildingById(id);
            requireState(building && building->getFaction() == faction &&
                allocation.wood >= 0 && allocation.metal >= 0 && allocation.energy >= 0 &&
                resourcesFor(faction).allocations.emplace(id, allocation).second, "ресурсы здания");
        }
    };
    restoreAllocations(baseData, Faction::Player);
    if (otherData) restoreAllocations(*otherData, Faction::PlayerTwo);

    std::set<int> queueIds;
    for (const auto& data : progress.productionQueue) {
        const auto entry = buildings.find(data.buildingId);
        const auto producer = entry == buildings.end() ? nullptr
            : std::dynamic_pointer_cast<ProductionBuilding>(entry->second);
        requireState(producer && queueIds.insert(data.buildingId).second && data.nextTicket > 0 &&
            data.orders.size() <= ProductionBuilding::kMaxQueue &&
            (data.orders.empty() || (producer->isCompleted() && producer->getFaction() != Faction::Enemy)),
            "очередь производства и её здание");
        producer->nextTicket = data.nextTicket;
        std::set<int> tickets;
        for (const auto& order : data.orders) {
            requireState(order.ticket > 0 && order.ticket < data.nextTicket && tickets.insert(order.ticket).second &&
                producer->canProduce(order.type) && order.turnsLeft > 0 &&
                order.turnsLeft <= UnitTypeInfo::getInfo(order.type).getProductionTurns(), "заказ производства");
            producer->queue.push_back({ order.ticket, order.type, order.turnsLeft });
        }
    }
    for (const auto& [id, building] : buildings) {
        requireState(!dynamic_cast<const ProductionBuilding*>(building.get()) || queueIds.count(id) == 1,
            "отсутствует очередь производственного здания");
    }

    std::set<std::pair<Faction, std::string>> activeTechnologies;
    for (const auto& data : progress.currentResearch) {
        const auto entry = buildings.find(data.buildingId);
        const auto lab = entry == buildings.end() ? nullptr : std::dynamic_pointer_cast<Laboratory>(entry->second);
        const auto* technology = TechnologyInfo::find(data.technologyId);
        requireState(lab && lab->getFaction() != Faction::Enemy && lab->isCompleted() && !lab->research &&
            technology && data.turnsLeft > 0 && data.turnsLeft <= technology->getResearchTurns() &&
            (!lab->isAlive() || (!baseFor(lab->getFaction()).hasTechnology(data.technologyId) &&
                activeTechnologies.emplace(lab->getFaction(), data.technologyId).second)), "исследование и его лаборатория");
        lab->research = ActiveResearch{ data.technologyId, technology->getName(), data.turnsLeft };
    }

    for (const auto& data : memento.getNeutralObjectsData()) {
        auto object = makeNeutralObject(data.type);
        requireState(map.inBounds(data.position) && data.charges >= 0 && data.charges <= object->charges &&
            data.isUsed == (data.charges < object->charges), "нейтральный объект или его заряды");
        object->isUsed = data.isUsed;
        object->charges = data.charges;
        requireState(neutralObjects.emplace(std::make_pair(data.position.x, data.position.y), std::move(object)).second,
            "повтор координат нейтрального объекта");
    }
}
