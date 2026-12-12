#include <ostream>
#include <stdexcept>
#include <sstream>

#include "BaseCommands.h"
#include "GameCommands.h"
#include "GameFacade.h"
#include "Game.h"
#include "GameMediator.h"
#include "GameSaveFile.h"
#include "Handlers.h"
#include "InputParser.h"
#include "TechnologyInfo.h"
#include "TerrainTypes.h"
#include "UnitCommands.h"


GameFacade::GameFacade(std::ostream& output)
    : GameFacade(output, std::make_shared<LoggingProxy>(output)) {
}

GameFacade::GameFacade(std::ostream& output, std::shared_ptr<LoggingProxy> logger)
    : out_(output), logger_(std::move(logger)), mediator_(GameMediator::create(logger_)), history_(), chain_() {
    buildChain();
}

GameFacade::~GameFacade() {
    if (session_) session_->detach();
}

void GameFacade::buildChain() {
    chain_ = std::make_unique<HelpHandler>(*this);
    chain_->setNext(std::make_unique<SessionHandler>(*this))
        ->setNext(std::make_unique<LoggingHandler>(*this))
        ->setNext(std::make_unique<SaveHandler>(*this))
        ->setNext(std::make_unique<LoadHandler>(*this))
        ->setNext(std::make_unique<EnvironmentHandler>(*this))
        ->setNext(std::make_unique<CreateHandler>(*this))
        ->setNext(std::make_unique<MoveHandler>(*this))
        ->setNext(std::make_unique<AttackHandler>(*this))
        ->setNext(std::make_unique<CollectHandler>(*this))
        ->setNext(std::make_unique<HealHandler>(*this))
        ->setNext(std::make_unique<BuildHandler>(*this))
        ->setNext(std::make_unique<ResearchHandler>(*this))
        ->setNext(std::make_unique<DistributeHandler>(*this))
        ->setNext(std::make_unique<ProduceHandler>(*this))
        ->setNext(std::make_unique<StatsHandler>(*this))
        ->setNext(std::make_unique<TurnHandler>(*this))
        ->setNext(std::make_unique<SpawnHandler>(*this))
        ->setNext(std::make_unique<UndoHandler>(*this))
        ->setNext(std::make_unique<HistoryHandler>(*this));
}

CommandResult GameFacade::executeCommand(std::shared_ptr<Command> cmd) {
    if (!cmd) throw std::invalid_argument("Фасад не может выполнить пустую команду");
    const bool gameAction = cmd->storesInHistory();
    if (session_ && gameAction && !session_->acceptsAction()) {
        const auto result = CommandResult::fail("Игровые действия доступны во время хода");
        printMessage(result.message);
        return result;
    }
    out_ << "[Команда] " << cmd->describe() << "\n";
    cmd->execute();

    CommandResult result;
    try {
        result = cmd->getResult();
        if (!gameAction && result.success) {
            out_ << result.message << "\n";
        }
        else {
            out_ << "[Результат] " << (result.success ? "Успех: " : "Ошибка: ") << result.message << "\n";
        }
        if (result.success && gameAction) history_.push(cmd);
    }
    catch (...) {
        cmd->rollback();
        throw;
    }
    if (result.success && gameAction && session_) session_->finishAction();
    return result;
}

CommandResult GameFacade::createUnit(UnitType type, const Position& position) {
    return executeCommand(std::make_shared<CreateUnitCommand>(mediator_, type, position.x, position.y));
}

CommandResult GameFacade::moveUnit(int unitId, const Position& target) {
    return executeCommand(std::make_shared<MoveUnitCommand>(mediator_, unitId, target.x, target.y));
}

CommandResult GameFacade::attack(int attackerId, int targetId) {
    return executeCommand(std::make_shared<AttackCommand>(mediator_, attackerId, targetId, AttackTarget::Unit));
}

CommandResult GameFacade::attackBuilding(int attackerId, int buildingId) {
    return executeCommand(std::make_shared<AttackCommand>(mediator_, attackerId, buildingId, AttackTarget::Building));
}

CommandResult GameFacade::attackBase(int attackerId) {
    return executeCommand(std::make_shared<AttackCommand>(mediator_, attackerId, 0, AttackTarget::Base));
}

CommandResult GameFacade::collectResource(int unitId, int resourcePointId) {
    return executeCommand(std::make_shared<CollectResourceCommand>(mediator_, unitId, resourcePointId));
}

CommandResult GameFacade::heal(int unitId, int targetId) {
    return executeCommand(std::make_shared<HealCommand>(mediator_, unitId, targetId, HealMode::Medic));
}

CommandResult GameFacade::healAtHospital(int unitId, int hospitalId) {
    return executeCommand(std::make_shared<HealCommand>(mediator_, unitId, hospitalId, HealMode::Hospital));
}

CommandResult GameFacade::buildBuilding(BuildingType type, const Position& position) {
    return executeCommand(std::make_shared<BuildBuildingCommand>(mediator_, type, position.x, position.y));
}

CommandResult GameFacade::research(const std::string& technologyId) {
    return executeCommand(std::make_shared<ResearchCommand>(mediator_, technologyId));
}

CommandResult GameFacade::distributeResources(ResourceType from, const DistributionTarget& to, int amount) {
    return executeCommand(std::make_shared<DistributeResourcesCommand>(mediator_, from, to, amount));
}

CommandResult GameFacade::produceUnit(int buildingId, UnitType type) {
    return executeCommand(std::make_shared<ProduceUnitCommand>(mediator_, buildingId, type));
}

std::string GameFacade::getStats(StatsScope scope, int unitId) {
    const auto command = std::make_shared<StatsCommand>(mediator_, scope, unitId);
    executeCommand(command);
    if (session_ && scope == StatsScope::Map) printMessage(session_->describe());
    return command->getResult().message;
}

CommandResult GameFacade::endTurn(int turns) {
    if (session_) {
        const auto result = turns == 1 ? nextScenarioTurn()
            : CommandResult::fail("В сценарии можно завершить только текущий ход");
        printMessage(result.message);
        return result;
    }
    return executeCommand(std::make_shared<EndTurnCommand>(mediator_, turns));
}

CommandResult GameFacade::spawnEnemyUnit(UnitType type, const Position& position) {
    if (session_) {
        const auto result = CommandResult::fail("В сценарии врагов размещают правила игры");
        printMessage(result.message);
        return result;
    }
    return executeCommand(std::make_shared<SpawnEnemyUnitCommand>(mediator_, type, position.x, position.y));
}

CommandResult GameFacade::spawnEnemyBuilding(BuildingType type, const Position& position) {
    if (session_) {
        const auto result = CommandResult::fail("В сценарии врагов размещают правила игры");
        printMessage(result.message);
        return result;
    }
    return executeCommand(std::make_shared<SpawnEnemyBuildingCommand>(mediator_, type, position.x, position.y));
}

CommandResult GameFacade::undo() {
    if (session_) {
        const auto result = CommandResult::fail("В сценарии отмена отключена. Вернуться к прежнему ходу можно через load");
        printMessage(result.message);
        return result;
    }
    const std::shared_ptr<Command> last = history_.getLastCommand();
    out_ << "[Отмена] " << (last ? last->describe() : std::string("история пуста")) << "\n";
    const CommandResult result = history_.undo();
    out_ << "[Результат] " << (result.success ? "Успех: " : "Ошибка: ") << result.message << "\n";
    return result;
}

std::string GameFacade::getHistory() const {
    return history_.describe();
}

void GameFacade::printMessage(const std::string& message) {
    out_ << message << "\n";
}

bool GameFacade::processInput(const std::string& input) {
    const std::string line = InputParser::trim(input);
    if (line.empty()) return true;
    const std::string word = InputParser::firstWord(line);
    if (session_ && word != "start_game" && word != "end_game" && word != "next_turn" &&
        word != "next" && word != "end" && word != "save" && word != "load" &&
        word != "stats" && word != "help" && word != "history" && word != "set_logger" && word != "set_format") {
        return session_->handleInput(line);
    }
    return dispatchInput(line);
}

bool GameFacade::dispatchInput(const std::string& line) {
    const std::string word = InputParser::firstWord(line);
    // обе настройки записываются уже через обновлённый прокси
    const bool changesLogging = word == "set_logger" || word == "set_format";
    try {
        if (!changesLogging) logger_->record("INFO", "USER", line);
        if (chain_->handle(line)) {
            if (changesLogging) logger_->record("INFO", "USER", line);
            return true;
        }
    }
    catch (const std::ios_base::failure& error) {
        printMessage(std::string("[Ошибка журнала] ") + error.what());
        return false;
    }
    printMessage("[Ошибка ввода] Неизвестная команда \"" + line + "\". Список команд: help");
    return false;
}


GameMediator::GameMediator(PrivateTag, std::shared_ptr<ILogger> logger)
    : logger_(std::move(logger)), turn(1), base(Position{ 2, 2 }), unitManager(), buildingManager(),
      resourceSystem(ResourceStock{ 300, 250, 150 }, 500), combatSystem(), map(kMapSize, kMapSize) {
}

std::shared_ptr<GameMediator> GameMediator::create(std::ostream& logStream) {
    return create(std::make_shared<LoggingProxy>(logStream));
}

std::shared_ptr<GameMediator> GameMediator::create(std::shared_ptr<ILogger> logger) {
    auto mediator = std::make_shared<GameMediator>(PrivateTag{}, std::move(logger));
    mediator->connect(mediator);
    mediator->setupWorld();
    return mediator;
}

void GameMediator::connect(const std::shared_ptr<GameMediator>& self) {
    const auto& logger = logger_;
    if (!logger) throw std::invalid_argument("Посреднику нужен журнал");
    observer_ = self;
    base.setLogger(logger);
    combatSystem.setLogger(logger);
    // посредник владеет, а они его только знают
    const std::weak_ptr<IMediator> weakMediator = self;
    unitManager.setMediator(weakMediator);
    buildingManager.setMediator(weakMediator);
    combatSystem.setMediator(weakMediator);
}

void GameMediator::setupWorld() {
    // карта 16x16: лес, болота и горы, база в клетке (2,2)
    static const char* const layout[kMapSize] = {
        "................",
        "................",
        "................",
        "................",
        "........fff.....",
        "........fff.....",
        "...~~...fff.....",
        "...~~...........",
        "............^^^.",
        "............^^^.",
        "................",
        "......~~........",
        "......~~........",
        ".ff.............",
        ".ff.............",
        "................"
    };
    for (int y = 0; y < kMapSize; ++y) {
        for (int x = 0; x < kMapSize; ++x) {
            switch (layout[y][x]) {
            case 'f': map.setTerrain(Position{ x, y }, std::make_unique<Forest>()); break;
            case '~': map.setTerrain(Position{ x, y }, std::make_unique<Swamp>()); break;
            case '^': map.setTerrain(Position{ x, y }, std::make_unique<Mountains>()); break;
            default: break;
            }
        }
    }
    neutralObjects[{5, 4}] = std::make_unique<Trap>();
    neutralObjects[{6, 4}] = std::make_unique<TreasureChest>();
    neutralObjects[{4, 7}] = std::make_unique<EnergySource>();
    neutralObjects[{7, 4}] = std::make_unique<Altar>();
    resourceSystem.addResourcePoint(ResourcePoint(1, "Лесопилка", ResourceType::Wood, Position{ 9, 5 }, 300));
    resourceSystem.addResourcePoint(ResourcePoint(2, "Рудник", ResourceType::Metal, Position{ 13, 10 }, 300));
    resourceSystem.addResourcePoint(ResourcePoint(3, "Кристаллы", ResourceType::Energy, Position{ 5, 9 }, 200));
}

bool GameMediator::isCellFree(const Position& position, int ignoreUnitId) const {
    if (!map.inBounds(position) || isBaseCell(position)) return false;
    const std::shared_ptr<Unit> unit = unitManager.getUnitAt(position);
    if (unit && unit->getId() != ignoreUnitId) return false;
    if (buildingManager.getBuildingAt(position)) return false;
    return resourceSystem.findPointAt(position) == nullptr;
}

std::optional<Position> GameMediator::findFreeCellNear(const Position& center, UnitType type, const Position* basePosition) const {
    for (int radius = 1; radius <= 2; ++radius) {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
                const Position cell{ center.x + dx, center.y + dy };
                if (basePosition && distance(cell, *basePosition) > kSpawnRadius) continue;
                if (isCellFree(cell) && map.getTerrain(cell).isPassable(type)) return cell;
            }
        }
    }
    return std::nullopt;
}

std::optional<std::pair<Position, int>> GameMediator::findApproach(const Unit& unit, const Position& target) const {
    if (distance(unit.getPosition(), target) <= 1) return std::make_pair(unit.getPosition(), 0);
    if (unit.isStuck()) return std::nullopt;

    std::optional<std::pair<Position, int>> best;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const Position cell{ target.x + dx, target.y + dy };
            if (!isCellFree(cell, unit.getId())) continue;
            const int cost = map.moveCost(unit.getUnitType(), unit.getPosition(), cell);
            if (cost < 0 || cost > unit.getMovePoints()) continue;
            if (!best || cost < best->second) best = std::make_pair(cell, cost);
        }
    }
    return best;
}

std::shared_ptr<Unit> GameMediator::findPlayerUnit(int unitId, CommandResult& error) const {
    const std::shared_ptr<Unit> unit = unitManager.getUnitById(unitId);
    if (!unit || !unit->isAlive()) {
        error = CommandResult::fail("Юнит #" + std::to_string(unitId) + " не найден");
        return nullptr;
    }
    if (unit->getFaction() != playerFaction) {
        error = CommandResult::fail("Юнит #" + std::to_string(unitId) + " вражеский, им нельзя управлять");
        return nullptr;
    }
    return unit;
}

std::shared_ptr<Building> GameMediator::resolveDistributionTarget(const DistributionTarget& target) const {
    if (target.buildingType) return buildingManager.findCompleted(*target.buildingType, playerFaction);
    return buildingManager.getBuildingById(target.buildingId);
}

void GameMediator::walkTo(Unit& unit, const Position& target, int cost) {
    const TerrainProxy& terrain = map.getTerrain(target);
    const UnitType type = unit.getUnitType();
    unitManager.moveUnit(unit.getId(), target, cost, terrain.getDefenseBonus(type), terrain.getStuckTurns(type));
}

static std::string unitName(const Unit& unit) {
    return unit.getTypeName() + " #" + std::to_string(unit.getId());
}

static std::string buildingName(const Building& building) {
    return building.getTypeName() + " #" + std::to_string(building.getId());
}

// операции команд

CommandResult GameMediator::createUnit(UnitType type, const Position& position) {
    const UnitTypeInfo& info = UnitTypeInfo::getInfo(type);
    if (!activeBase().isAlive()) return CommandResult::fail("База уничтожена и не может нанимать юнитов");
    if (!activeBase().hasFreeSlot()) {
        return CommandResult::fail("Достигнут лимит юнитов базы (" + std::to_string(activeBase().getMaxUnits()) + ")");
    }
    const std::string& technology = info.getRequiredTechnology();
    if (!technology.empty() && !activeBase().hasTechnology(technology)) {
        return CommandResult::fail("Для юнита " + info.getName() + " нужно исследование " + technology);
    }
    if (!map.inBounds(position)) {
        return CommandResult::fail("Клетка " + toString(position) + " за пределами карты " +
            std::to_string(map.getWidth()) + "x" + std::to_string(map.getHeight()));
    }
    if (distance(position, activeBase().getPosition()) > kSpawnRadius) {
        return CommandResult::fail("Юнит появляется у базы: клетка должна быть не дальше " +
            std::to_string(kSpawnRadius) + " клеток от базы " + toString(activeBase().getPosition()));
    }
    if (!isCellFree(position)) return CommandResult::fail("Клетка " + toString(position) + " занята");
    const TerrainProxy& terrain = map.getTerrain(position);
    if (!terrain.isPassable(type)) {
        return CommandResult::fail("Клетка " + toString(position) + " (" + terrain.getName() +
            ") непроходима для " + info.getName());
    }
    if (!activeResources().spendResources(info.getCost())) {
        return CommandResult::fail("Недостаточно ресурсов: нужно " + toString(info.getCost()) +
            ", на складе " + toString(activeResources().getStock()));
    }
    const std::shared_ptr<Unit> unit = unitManager.createUnit(type, position, playerFaction,
        terrain.getDefenseBonus(type));
    return CommandResult::ok(unitName(*unit) + " создан в " + toString(position) +
        " (потрачено: " + toString(info.getCost()) + ")", unit->getId());
}

CommandResult GameMediator::spawnEnemyUnit(UnitType type, const Position& position) {
    if (!isCellFree(position)) return CommandResult::fail("Клетка " + toString(position) + " занята или вне карты");
    const TerrainProxy& terrain = map.getTerrain(position);
    if (!terrain.isPassable(type)) {
        return CommandResult::fail("Клетка " + toString(position) + " непроходима для " + unitTypeToString(type));
    }
    const std::shared_ptr<Unit> unit = unitManager.createUnit(type, position, Faction::Enemy,
        terrain.getDefenseBonus(type));
    return CommandResult::ok("Вражеский " + unitName(*unit) + " появился в " + toString(position), unit->getId());
}

CommandResult GameMediator::spawnEnemyBuilding(BuildingType type, const Position& position) {
    if (!isCellFree(position)) return CommandResult::fail("Клетка " + toString(position) + " занята или вне карты");
    if (!map.getTerrain(position).isBuildable()) {
        return CommandResult::fail("На клетке " + toString(position) + " нельзя строить");
    }
    const std::shared_ptr<Building> building = buildingManager.buildBuilding(type, position, Faction::Enemy, true);
    return CommandResult::ok("Вражеское здание " + buildingName(*building) + " появилось в " + toString(position),
        building->getId());
}

CommandResult GameMediator::moveUnit(int unitId, const Position& target) {
    CommandResult error;
    const std::shared_ptr<Unit> unit = findPlayerUnit(unitId, error);
    if (!unit) return error;
    if (!map.inBounds(target)) return CommandResult::fail("Клетка " + toString(target) + " за пределами карты 16x16");
    if (unit->getPosition() == target) {
        return CommandResult::fail(unitName(*unit) + " уже стоит в " + toString(target));
    }
    if (!isCellFree(target, unitId)) return CommandResult::fail("Клетка " + toString(target) + " занята");

    // прокси одной проверкой учитывает и тип юнита, и его состояние
    const TerrainProxy& terrain = map.getTerrain(target);
    if (!terrain.canEnter(*unit)) {
        if (unit->isStuck()) {
            return CommandResult::fail(unitName(*unit) + " застрял в болоте и пропускает ход");
        }
        return CommandResult::fail("Клетка " + toString(target) + " (" + terrain.getName() +
            ") непроходима для " + unit->getTypeName());
    }
    const int cost = map.moveCost(unit->getUnitType(), unit->getPosition(), target);
    if (cost > unit->getMovePoints()) {
        return CommandResult::fail("Не хватает запаса хода: нужно " + std::to_string(cost) +
            ", осталось " + std::to_string(unit->getMovePoints()));
    }

    const Position from = unit->getPosition();
    walkTo(*unit, target, cost);
    std::string message = unitName(*unit) + ": " + toString(from) + " -> " + toString(target) +
        " (" + terrain.getName() + "), потрачено хода " + std::to_string(cost) +
        ", осталось " + std::to_string(unit->getMovePoints());
    if (unit->isStuck()) message += "; юнит увяз в болоте и пропустит следующий ход";
    return CommandResult::ok(message, unitId, cost);
}

CommandResult GameMediator::resolveCombat(int attackerId, int targetId) {
    CommandResult error;
    const std::shared_ptr<Unit> attacker = findPlayerUnit(attackerId, error);
    if (!attacker) return error;
    const std::shared_ptr<Unit> target = unitManager.getUnitById(targetId);
    if (!target || !target->isAlive()) return CommandResult::fail("Цель #" + std::to_string(targetId) + " не найдена");
    if (targetId == attackerId) return CommandResult::fail("Юнит не может атаковать сам себя");
    if (target->getFaction() == attacker->getFaction()) return CommandResult::fail("Нельзя атаковать союзного юнита");
    if (attacker->hasActed()) {
        return CommandResult::fail(unitName(*attacker) + " уже действовал в этом ходу (next - следующий ход)");
    }
    const int range = distance(attacker->getPosition(), target->getPosition());
    if (range > attacker->getAttackRange()) {
        return CommandResult::fail("Цель вне дальности: расстояние " + std::to_string(range) +
            ", дальность атаки " + std::to_string(attacker->getAttackRange()));
    }

    // погибшего юнита посредник уберёт из реестра во время боя
    const std::string attackerName = unitName(*attacker);
    const std::string targetName = unitName(*target);
    const CombatReport report = combatSystem.resolve(*attacker, *target);

    std::string message = attackerName + " атаковал " + targetName + ": урон " + std::to_string(report.damage);
    if (report.damage == 0) message += " (броня полностью поглотила удар)";
    if (report.targetDestroyed) message += ", цель уничтожена";
    else message += ", у цели осталось " + std::to_string(report.targetHealthLeft) + " HP";

    // выжившая цель отвечает, если атакующий в пределах её дальности
    if (!report.targetDestroyed && distance(attacker->getPosition(), target->getPosition()) <= target->getAttackRange()) {
        const CombatReport counter = combatSystem.counterattack(*target, *attacker);
        message += "; ответный удар: урон " + std::to_string(counter.damage);
        if (counter.targetDestroyed) message += ", " + attackerName + " погиб";
        else message += ", у " + attackerName + " осталось " + std::to_string(counter.targetHealthLeft) + " HP";
    }
    return CommandResult::ok(message, targetId, report.damage);
}

CommandResult GameMediator::attackBuilding(int attackerId, int buildingId) {
    CommandResult error;
    const std::shared_ptr<Unit> attacker = findPlayerUnit(attackerId, error);
    if (!attacker) return error;
    const std::shared_ptr<Building> target = buildingManager.getBuildingById(buildingId);
    if (!target || !target->isAlive()) {
        return CommandResult::fail("Здание #" + std::to_string(buildingId) + " не найдено");
    }
    if (target->getFaction() == attacker->getFaction()) return CommandResult::fail("Нельзя атаковать своё здание");
    if (attacker->hasActed()) {
        return CommandResult::fail(unitName(*attacker) + " уже действовал в этом ходу (next - следующий ход)");
    }
    const int range = distance(attacker->getPosition(), target->getPosition());
    if (range > attacker->getAttackRange()) {
        return CommandResult::fail("Здание вне дальности: расстояние " + std::to_string(range) +
            ", дальность атаки " + std::to_string(attacker->getAttackRange()));
    }

    const std::string attackerName = unitName(*attacker);
    const std::string targetName = buildingName(*target);
    const CombatReport report = combatSystem.resolve(*attacker, *target);

    std::string message = attackerName + " атаковал здание " + targetName + ": урон " + std::to_string(report.damage);
    if (report.targetDestroyed) message += ", здание разрушено";
    else message += ", у здания осталось " + std::to_string(report.targetHealthLeft) + " HP";
    return CommandResult::ok(message, buildingId, report.damage);
}

CommandResult GameMediator::collectResource(int unitId, int resourcePointId) {
    CommandResult error;
    const std::shared_ptr<Unit> unit = findPlayerUnit(unitId, error);
    if (!unit) return error;
    if (unit->getGatherAmount() == 0) {
        return CommandResult::fail(unitName(*unit) + " не умеет добывать ресурсы, нужен рабочий (worker)");
    }
    if (unit->hasActed()) {
        return CommandResult::fail(unitName(*unit) + " уже действовал в этом ходу (next - следующий ход)");
    }
    ResourcePoint* point = resourceSystem.findPoint(resourcePointId);
    if (!point) return CommandResult::fail("Ресурсная точка #" + std::to_string(resourcePointId) + " не найдена");
    if (point->isDepleted()) return CommandResult::fail("Ресурсная точка " + point->getName() + " истощена");

    const auto approach = findApproach(*unit, point->getPosition());
    if (!approach) {
        return CommandResult::fail(unitName(*unit) + " не может дойти до точки " + point->getName() + " " +
            toString(point->getPosition()) + " в этом ходу (запас хода " + std::to_string(unit->getMovePoints()) + ")");
    }
    std::string route;
    if (approach->first != unit->getPosition()) {
        const Position from = unit->getPosition();
        walkTo(*unit, approach->first, approach->second);
        route = "подошёл " + toString(from) + " -> " + toString(approach->first) + " и ";
    }

    const ResourceType type = point->getType();
    const int extracted = point->extract(unit->getGatherAmount());
    const int before = activeResources().getStock().get(type);
    // рабочий докладывает через менеджер юнитов, а склад и база узнают о добыче от посредника
    unitManager.reportCollected(unitId, type, extracted);
    const int stored = activeResources().getStock().get(type) - before;

    std::string message = unitName(*unit) + " " + route + "добыл " + std::to_string(extracted) + " (" +
        resourceTypeToString(type) + ") на точке " + point->getName() +
        ", осталось на точке " + std::to_string(point->getRemaining());
    if (stored < extracted) message += "; на склад поместилось только " + std::to_string(stored);
    return CommandResult::ok(message, resourcePointId, stored);
}

CommandResult GameMediator::healUnit(int healerId, int targetId) {
    CommandResult error;
    const std::shared_ptr<Unit> healer = findPlayerUnit(healerId, error);
    if (!healer) return error;
    if (healer->getHealPower() == 0) {
        return CommandResult::fail(unitName(*healer) + " не медик. Медик лечит так: heal unit <id медика> target <id>, "
            "в госпиталь отправляют так: heal unit <id> at <id госпиталя>");
    }
    if (healer->hasActed()) {
        return CommandResult::fail(unitName(*healer) + " уже действовал в этом ходу (next - следующий ход)");
    }
    const std::shared_ptr<Unit> target = findPlayerUnit(targetId, error);
    if (!target) return error;
    if (targetId == healerId) return CommandResult::fail("Медик не может лечить сам себя");
    if (target->getHealth() == target->getMaxHealth()) {
        return CommandResult::fail(unitName(*target) + " полностью здоров");
    }
    const int range = distance(healer->getPosition(), target->getPosition());
    if (range > healer->getHealRange()) {
        return CommandResult::fail("Цель далеко: расстояние " + std::to_string(range) +
            ", радиус лечения " + std::to_string(healer->getHealRange()));
    }

    const int before = target->getHealth();
    healer->healUnit(*target);
    const int healed = target->getHealth() - before;
    return CommandResult::ok(unitName(*healer) + " вылечил " + unitName(*target) + " на " + std::to_string(healed) +
        " HP (" + std::to_string(target->getHealth()) + "/" + std::to_string(target->getMaxHealth()) + ")",
        targetId, healed);
}

CommandResult GameMediator::healAtHospital(int unitId, int hospitalId) {
    CommandResult error;
    const std::shared_ptr<Unit> unit = findPlayerUnit(unitId, error);
    if (!unit) return error;
    const auto hospital = std::dynamic_pointer_cast<Hospital>(buildingManager.getBuildingById(hospitalId));
    if (!hospital || hospital->getFaction() != playerFaction || !hospital->isAlive()) {
        return CommandResult::fail("Здание #" + std::to_string(hospitalId) + " не является вашим госпиталем");
    }
    if (!hospital->isCompleted()) return CommandResult::fail("Госпиталь ещё строится");
    if (unit->getHealth() == unit->getMaxHealth()) return CommandResult::fail(unitName(*unit) + " полностью здоров");
    if (unit->hasActed()) {
        return CommandResult::fail(unitName(*unit) + " уже действовал в этом ходу (next - следующий ход)");
    }
    const ResourceStock treatmentCost = makeStock(ResourceType::Energy, Hospital::kTreatmentEnergyCost);
    if (!activeResources().canAfford(treatmentCost, hospitalId)) {
        return CommandResult::fail("Для лечения нужно " + std::to_string(Hospital::kTreatmentEnergyCost) + " энергии");
    }
    const auto approach = findApproach(*unit, hospital->getPosition());
    if (!approach) {
        return CommandResult::fail(unitName(*unit) + " не может дойти до госпиталя в этом ходу");
    }

    std::string route;
    if (approach->first != unit->getPosition()) {
        walkTo(*unit, approach->first, approach->second);
        route = " (подошёл к госпиталю в " + toString(approach->first) + ")";
    }
    activeResources().spendResources(treatmentCost, hospitalId);
    unit->receiveTreatment();
    return CommandResult::ok(unitName(*unit) + " вылечен в госпитале #" + std::to_string(hospitalId) + route +
        ": HP " + std::to_string(unit->getHealth()) + "/" + std::to_string(unit->getMaxHealth()), unitId);
}

CommandResult GameMediator::buildBuilding(BuildingType type, const Position& position) {
    if (maxBuildings > 0) {
        if (!activeBase().isAlive()) return CommandResult::fail("База уничтожена");
        if (activeBase().getBuildingCount() >= maxBuildings) return CommandResult::fail("Достигнут лимит зданий");
    }
    const BuildingTypeInfo& info = BuildingTypeInfo::getInfo(type);
    if (!map.inBounds(position)) {
        return CommandResult::fail("Клетка " + toString(position) + " за пределами карты 16x16");
    }
    const int radius = produceNearBase && (type == BuildingType::Barracks || type == BuildingType::Factory)
        ? kSpawnRadius : kBuildRadius;
    if (distance(position, activeBase().getPosition()) > radius) {
        return CommandResult::fail("Строить можно не дальше " + std::to_string(radius) +
            " клеток от базы " + toString(activeBase().getPosition()));
    }
    if (!isCellFree(position)) return CommandResult::fail("Клетка " + toString(position) + " занята");
    const TerrainProxy& terrain = map.getTerrain(position);
    if (!terrain.isBuildable()) {
        return CommandResult::fail("На клетке " + toString(position) + " (" + terrain.getName() +
            ") строить нельзя, нужна равнина");
    }
    if (!activeResources().spendResources(info.getCost())) {
        return CommandResult::fail("Недостаточно ресурсов: нужно " + toString(info.getCost()) +
            ", на складе " + toString(activeResources().getStock()));
    }
    const std::shared_ptr<Building> building = buildingManager.buildBuilding(type, position, playerFaction);
    activeBase().registerBuilding(building);
    return CommandResult::ok(buildingName(*building) + " заложено в " + toString(position) +
        ", стройка займёт ходов: " + std::to_string(info.getBuildTurns()) +
        " (потрачено: " + toString(info.getCost()) + ")", building->getId());
}

CommandResult GameMediator::startResearch(const std::string& technologyId) {
    const TechnologyInfo* technology = TechnologyInfo::find(technologyId);
    if (!technology) {
        return CommandResult::fail("Неизвестная технология \"" + technologyId + "\". Доступны: " + technologyList());
    }
    if (activeBase().hasTechnology(technologyId)) return CommandResult::fail("Технология " + technologyId + " уже изучена");
    if (buildingManager.findResearching(technologyId, playerFaction)) {
        return CommandResult::fail("Технология " + technologyId + " уже исследуется");
    }

    const std::shared_ptr<Laboratory> laboratory = buildingManager.findFreeLaboratory(playerFaction);
    if (!laboratory) {
        // почему нет свободной лаборатории
        bool hasLaboratory = false;
        bool underConstruction = false;
        for (const auto& building : buildingManager.getBuildings()) {
            if (building->getType() == BuildingType::Laboratory && building->getFaction() == playerFaction) {
                hasLaboratory = true;
                if (!building->isCompleted()) underConstruction = true;
            }
        }
        if (!hasLaboratory) {
            return CommandResult::fail("Для исследования нужна лаборатория: build laboratory at <x>,<y>");
        }
        if (underConstruction) {
            return CommandResult::fail("Лаборатория ещё строится, исследование можно начать после постройки (next)");
        }
        return CommandResult::fail("Все лаборатории заняты исследованиями");
    }

    if (!activeResources().spendResources(technology->getCost(), laboratory->getId())) {
        return CommandResult::fail("Недостаточно ресурсов: нужно " + toString(technology->getCost()) +
            ", на складе " + toString(activeResources().getStock()));
    }
    buildingManager.startResearch(laboratory->getId(), *technology);
    logger_->record("INFO", "BASE", base, " начала исследование ", technologyId);
    return CommandResult::ok("Лаборатория #" + std::to_string(laboratory->getId()) + " начала исследование " +
        technologyId + " (" + technology->getName() + "), осталось ходов: " +
        std::to_string(technology->getResearchTurns()), laboratory->getId());
}

CommandResult GameMediator::distributeResources(ResourceType type, const DistributionTarget& target, int amount) {
    if (amount <= 0) return CommandResult::fail("Количество ресурсов должно быть больше нуля");
    const std::shared_ptr<Building> building = resolveDistributionTarget(target);
    if (!building || building->getFaction() != playerFaction || !building->isAlive()) {
        return CommandResult::fail("Не найдено готовое здание: " + target.describe());
    }
    if (!building->isCompleted()) return CommandResult::fail(buildingName(*building) + " ещё строится");
    if (!activeResources().distribute(type, building->getId(), amount)) {
        return CommandResult::fail(std::string("На складе только ") +
            std::to_string(activeResources().getStock().get(type)) + " (" + resourceTypeToString(type) +
            "), нужно " + std::to_string(amount));
    }
    return CommandResult::ok("Зданию " + buildingName(*building) + " выделено " + std::to_string(amount) + " (" +
        resourceTypeToString(type) + "); у здания теперь: " + toString(activeResources().getAllocation(building->getId())) +
        "; на складе: " + toString(activeResources().getStock()), building->getId(), amount);
}

CommandResult GameMediator::produceUnit(int buildingId, UnitType type) {
    const std::shared_ptr<Building> building = buildingManager.getBuildingById(buildingId);
    if (!building || building->getFaction() != playerFaction || !building->isAlive()) {
        return CommandResult::fail("Здание #" + std::to_string(buildingId) + " не найдено");
    }
    const auto producer = std::dynamic_pointer_cast<ProductionBuilding>(building);
    if (!producer) {
        return CommandResult::fail(buildingName(*building) + " не производит юнитов (юнитов выпускают barracks и factory)");
    }
    if (!producer->isCompleted()) return CommandResult::fail(buildingName(*building) + " ещё строится");
    const UnitTypeInfo& info = UnitTypeInfo::getInfo(type);
    if (!producer->canProduce(type)) {
        return CommandResult::fail(buildingName(*building) + " производит только: " + producer->producibleList());
    }
    const std::string& technology = info.getRequiredTechnology();
    if (!technology.empty() && !activeBase().hasTechnology(technology)) {
        return CommandResult::fail("Для юнита " + info.getName() + " нужно исследование " + technology);
    }
    if (producer->getQueue().size() >= ProductionBuilding::kMaxQueue) {
        return CommandResult::fail("Очередь производства " + buildingName(*building) + " заполнена");
    }
    if (!activeBase().hasFreeSlot()) {
        return CommandResult::fail("Достигнут лимит юнитов базы (" + std::to_string(activeBase().getMaxUnits()) + ")");
    }
    if (!activeResources().spendResources(info.getCost(), buildingId)) {
        return CommandResult::fail("Недостаточно ресурсов: нужно " + toString(info.getCost()) +
            ", у здания и на складе вместе " + toString(activeResources().getStock() + activeResources().getAllocation(buildingId)));
    }
    const int ticket = buildingManager.produceUnit(buildingId, type);
    return CommandResult::ok(buildingName(*building) + ": заказ #" + std::to_string(ticket) + " на " + info.getName() +
        ", будет готов через ходов: " + std::to_string(info.getProductionTurns()), buildingId, ticket);
}

CommandResult GameMediator::advanceTurn(int turns) {
    if (turns <= 0 || turns > kMaxTurnsAtOnce) {
        return CommandResult::fail("Число ходов должно быть от 1 до " + std::to_string(kMaxTurnsAtOnce));
    }
    for (int i = 0; i < turns; ++i) {
        ++turn;
        logger_->record("INFO", "GAME", " Ход ", turn, " ");
        unitManager.startTurn();
        buildingManager.update();
    }
    return CommandResult::ok("Наступил ход " + std::to_string(turn), turn);
}

CommandResult GameMediator::getStats(StatsScope scope, int unitId) const {
    switch (scope) {
    case StatsScope::Summary:   return CommandResult::ok(summaryStats());
    case StatsScope::Units:     return CommandResult::ok(unitStats());
    case StatsScope::Buildings: return CommandResult::ok(buildingStats());
    case StatsScope::Resources: return CommandResult::ok(resourceStats());
    case StatsScope::Research:  return CommandResult::ok(researchStats());
    case StatsScope::Map:       return CommandResult::ok(mapView());
    case StatsScope::Unit:
        if (!unitManager.getUnitById(unitId)) {
            return CommandResult::fail("Юнит #" + std::to_string(unitId) + " не найден");
        }
        return CommandResult::ok(unitStatus(unitId), unitId);
    }
    throw std::invalid_argument("Неизвестный раздел статистики");
}

// реакция на события компонентов
void GameMediator::notifyUnitCreated(const std::shared_ptr<Unit>& unit) {
    unit->setLogger(logger_);
    unit->subscribe(observer_.lock());
    if (unit->getFaction() != Faction::Enemy) {
        baseFor(unit->getFaction()).registerUnit(unit);
    }
    else {
        logger_->record("INFO", "UNIT:" + unit->getTypeName(), "на карте появился вражеский ", *unit);
    }
}

void GameMediator::notifyResourceCollected(int unitId, ResourceType type, int amount) {
    const int stored = activeResources().addResources(type, amount);
    activeBase().registerDelivery(stored);
    logger_->record("INFO", "UNIT", "юнит #", unitId, " доложил о добыче ", amount, " (", resourceTypeToString(type), "); на склад принято ", stored, ", всего доставлено на базу ", activeBase().getResources());
}

void GameMediator::notifyCombatResolved(const CombatReport& report) {
    if (!report.targetDestroyed) return;

    if (report.targetIsBuilding) {
        const std::shared_ptr<Building> removed = buildingManager.removeBuilding(report.targetId);
        if (removed && removed->getFaction() != Faction::Enemy) {
            baseFor(removed->getFaction()).registerBuildingLost(report.targetId);
            resourcesFor(removed->getFaction()).releaseAllocation(report.targetId);
        }
    }

}

void GameMediator::notifyBuildingCompleted(const std::shared_ptr<Building>& building) {
    logger_->record("INFO", "BASE", "строительство завершено: ", buildingName(*building));
    if (building->getType() == BuildingType::Warehouse) {
        auto& resources = resourcesFor(building->getFaction());
        resources.increaseCapacity(Warehouse::kCapacityBonus);
        logger_->record("INFO", "BASE", "вместимость склада выросла до ", resources.getCapacity());
    }
}

void GameMediator::notifyResearchCompleted(int laboratoryId, const std::string& technologyId) {
    const TechnologyInfo* technology = TechnologyInfo::find(technologyId);
    if (!technology) throw std::logic_error("Лаборатория завершила неизвестную технологию");
    const Faction faction = buildingManager.getBuildingById(laboratoryId)->getFaction();
    auto& ownerBase = baseFor(faction);
    ownerBase.registerTechnology(technologyId);
    logger_->record("INFO", "BASE", "лаборатория #", laboratoryId, " завершила исследование ", technologyId);

    switch (technology->getEffect()) {
    case TechnologyEffect::AttackBonus:
        unitManager.applyAttackUpgrade(technology->getValue(), faction);
        logger_->record("INFO", "BASE", "атака всех юнитов игрока +", technology->getValue());
        break;
    case TechnologyEffect::ArmorBonus:
        unitManager.applyArmorUpgrade(technology->getValue(), faction);
        ownerBase.increaseDefense(technology->getValue());
        logger_->record("INFO", "BASE", "броня юнитов и защита базы +", technology->getValue());
        break;
    case TechnologyEffect::UnlockUnit:
        logger_->record("INFO", "BASE", "открыт новый юнит: ", unitTypeToString(technology->getUnlockedUnit()));
        break;
    }
}

bool GameMediator::notifyProductionFinished(int buildingId, UnitType type) {
    const std::shared_ptr<Building> building = buildingManager.getBuildingById(buildingId);
    if (!building) return false;
    const Faction faction = building->getFaction();
    const auto& ownerBase = baseFor(faction);
    if (!ownerBase.hasFreeSlot()) {
        logger_->record("INFO", "BASE", buildingName(*building), ": лимит юнитов, выпуск отложен");
        return false;
    }
    const Position* basePosition = produceNearBase ? &ownerBase.getPosition() : nullptr;
    const std::optional<Position> cell = findFreeCellNear(building->getPosition(), type, basePosition);
    if (!cell) {
        logger_->record("INFO", "BASE", buildingName(*building), ": вокруг нет свободной клетки, выпуск отложен");
        return false;
    }
    const std::shared_ptr<Unit> unit = unitManager.createUnit(type, *cell, faction,
        map.getTerrain(*cell).getDefenseBonus(type));
    logger_->record("INFO", "BASE", buildingName(*building), " выпустил ", unitName(*unit), " в клетку ", toString(*cell));
    return true;
}

void GameMediator::notifyResourcesProduced(int buildingId, const ResourceStock& amount) {
    const Faction faction = buildingManager.getBuildingById(buildingId)->getFaction();
    const ResourceStock stored = resourcesFor(faction).addResources(amount);
    logger_->record("INFO", "BASE", "здание #", buildingId, " произвело ресурсы, на склад принято: ", toString(stored));
}

std::string GameMediator::summaryStats() const {
    std::ostringstream out;
    out << " Статистика базы (ход " << turn << ") \n"
        << "База " << toString(activeBase().getPosition()) << ": HP " << activeBase().getHealth() << "/" << activeBase().getMaxHealth()
        << ", защита " << activeBase().getDefenseLevel()
        << ", юнитов " << activeBase().getUnitCount() << "/" << activeBase().getMaxUnits()
        << ", потеряно юнитов " << activeBase().getLostUnitCount()
        << ", зданий " << activeBase().getBuildingCount()
        << ", потеряно зданий " << activeBase().getLostBuildingCount() << "\n"
        << "Ресурсы: " << toString(activeResources().getStock())
        << " (вместимость " << activeResources().getCapacity() << ")\n"
        << "Доставлено рабочими за игру: " << activeBase().getResources() << "\n"
        << "Активные исследования: ";
    bool anyResearch = false;
    for (const auto& building : buildingManager.getBuildings()) {
        const auto laboratory = std::dynamic_pointer_cast<Laboratory>(building);
        if (laboratory && laboratory->getFaction() == playerFaction && laboratory->getResearch()) {
            out << (anyResearch ? ", " : "") << laboratory->getResearch()->technologyId
                << " (лаборатория #" << laboratory->getId() << ", осталось ходов "
                << laboratory->getResearch()->turnsLeft << ")";
            anyResearch = true;
        }
    }
    if (!anyResearch) out << "нет";
    out << "\nИзученные технологии: ";
    if (activeBase().getTechnologies().empty()) out << "нет";
    for (size_t i = 0; i < activeBase().getTechnologies().size(); ++i) {
        out << (i > 0 ? ", " : "") << activeBase().getTechnologies()[i];
    }
    out << "\nПротивник: юнитов " << unitManager.count(Faction::Enemy)
        << ", зданий " << buildingManager.count(Faction::Enemy);
    return out.str();
}

std::string GameMediator::unitStats() const {
    std::ostringstream out;
    out << " Юниты (" << unitManager.getUnits().size() << ") ";
    if (unitManager.getUnits().empty()) out << "\nюнитов нет";
    for (const Unit* unit : unitManager) {
        out << "\n  " << *unit;
    }
    return out.str();
}

std::string GameMediator::unitStatus(int unitId) const {
    const std::shared_ptr<Unit> unit = unitManager.getUnitById(unitId);
    std::ostringstream out;
    out << " Состояние юнита #" << unitId << " \n"
        << unit->describe() << "\n"
        << "Способность: " << unit->describeAbility() << "\n"
        << "Дальность атаки: " << unit->getAttackRange()
        << ", действие в этом ходу: " << (unit->hasActed() ? "использовано" : "доступно") << "\n"
        << "Местность: " << map.getTerrain(unit->getPosition()).getName();
    return out.str();
}

std::string GameMediator::buildingStats() const {
    std::ostringstream out;
    out << " Здания (" << buildingManager.getBuildings().size() << ") ";
    if (buildingManager.getBuildings().empty()) out << "\nзданий нет";
    for (const auto& building : buildingManager.getBuildings()) {
        out << "\n  " << building->describe();
    }
    return out.str();
}

std::string GameMediator::resourceStats() const {
    std::ostringstream out;
    out << " Ресурсы \n"
        << "Склад: " << toString(activeResources().getStock()) << " (вместимость " << activeResources().getCapacity() << ")\n"
        << "Выделено зданиям:";
    if (activeResources().getAllocations().empty()) out << " нет";
    for (const auto& allocation : activeResources().getAllocations()) {
        const std::shared_ptr<Building> building = buildingManager.getBuildingById(allocation.first);
        if (!building) throw std::logic_error("Ресурсы выделены несуществующему зданию");
        out << "\n  " << building->getTypeName() << " #" << allocation.first
            << ": " << toString(allocation.second);
    }
    out << "\nРесурсные точки:";
    for (const ResourcePoint& point : resourceSystem.getPoints()) {
        out << "\n  #" << point.getId() << " " << point.getName() << " " << toString(point.getPosition())
            << ": " << resourceTypeToString(point.getType()) << ", осталось " << point.getRemaining();
    }
    return out.str();
}

std::string GameMediator::researchStats() const {
    std::ostringstream out;
    out << " Исследования ";
    for (const TechnologyInfo& technology : TechnologyInfo::all()) {
        out << "\n  " << technology.getId() << " (" << technology.getName() << "): цена "
            << toString(technology.getCost()) << ", ходов " << technology.getResearchTurns() << " - ";
        const std::shared_ptr<Laboratory> laboratory = buildingManager.findResearching(technology.getId(), playerFaction);
        if (activeBase().hasTechnology(technology.getId())) {
            out << "изучено";
        }
        else if (laboratory) {
            out << "исследуется в лаборатории #" << laboratory->getId() << ", осталось ходов "
                << laboratory->getResearch()->turnsLeft;
        }
        else {
            out << "доступно";
        }
    }
    return out.str();
}

std::string GameMediator::mapView() const {
    std::ostringstream out;
    out << " Карта (ход " << turn << ") \n   ";
    for (int x = 0; x < map.getWidth(); ++x) out << x % 10 << " ";
    for (int y = 0; y < map.getHeight(); ++y) {
        out << "\n" << (y < 10 ? " " : "") << y << " ";
        for (int x = 0; x < map.getWidth(); ++x) {
            const Position cell{ x, y };
            char symbol = map.getTerrain(cell).getSymbol();
            const auto neutral = neutralObjects.find({x, y});
            if (neutral != neutralObjects.end()) symbol = neutral->second->getSymbol();
            if (resourceSystem.findPointAt(cell)) symbol = '*';
            if (const auto building = buildingManager.getBuildingAt(cell)) symbol = building->getSymbol();
            if (const auto unit = unitManager.getUnitAt(cell)) symbol = unit->getSymbol();
            if (cell == base.getPosition()) symbol = 'B';
            if (secondBase && cell == secondBase->getPosition()) symbol = 'C';
            out << symbol << " ";
        }
    }
    out << "\nЛегенда: . равнина, f лес, ~ болото, ^ горы, * ресурсная точка, B база, ! ловушка, $ сундук, A алтарь, E источник\n"
        << "         здания игрока K казарма, Z завод, P электростанция, L лаборатория, D склад, H госпиталь"
        << " (вражеские строчными)\n"
        << "         юниты игрока i пехота, s разведчик, t танк, w рабочий, m медик (вражеские заглавными)";
    if (secondBase) out << "\n         игрок 2: C база, 2 юнит, b здание";
    return out.str();
}

void GameMediator::onUnitEvent(const UnitEvent& event) {
    if (event.type == EventType::Destroyed) {
        const auto unit = unitManager.removeUnit(event.unitId);
        if (unit && unit->getFaction() != Faction::Enemy) baseFor(unit->getFaction()).registerUnitLost(event.unitId);
    }
    if (event.type == EventType::ResourceCollected)
        notifyResourceCollected(event.unitId, ResourceType::Wood, event.resourceAmount);
}

CommandResult GameMediator::interact(int unitId) {
    CommandResult error;
    const auto unit = findPlayerUnit(unitId, error);
    if (!unit) return error;
    const Position cell = unit->getPosition();
    const auto object = neutralObjects.find({cell.x, cell.y});
    if (object == neutralObjects.end()) return CommandResult::fail("В клетке нет нейтрального объекта");
    if (object->second->getCharges() == 0) return CommandResult::fail("У нейтрального объекта нет зарядов");
    object->second->applyOperator(*unit);
    return CommandResult::ok(unitName(*unit) + " активировал " + object->second->getName());
}

CommandResult GameMediator::changeTerrain(const std::string& type, const Position& cell) {
    if (!isCellFree(cell)) return CommandResult::fail("Для смены ландшафта нужна свободная клетка карты");
    std::unique_ptr<Terrain> terrain;
    if (type == "forest") terrain = std::make_unique<Forest>();
    else if (type == "plains") terrain = std::make_unique<Plains>();
    else if (type == "swamp") terrain = std::make_unique<Swamp>();
    else if (type == "mountains") terrain = std::make_unique<Mountains>();
    else return CommandResult::fail("Неизвестный тип ландшафта");
    if (map.getTerrain(cell).getSymbol() == terrain->getSymbol()) return CommandResult::fail("Ландшафт уже установлен");
    map.setTerrain(cell, std::move(terrain));
    const std::string message = toString(cell) + " — " + map.getTerrain(cell).getName();
    logger_->record("INFO", "ENV", "Смена ландшафта ", message);
    return CommandResult::ok(message);
}

void GameFacade::setLogger(const std::string& type, const std::string& path) {
    logger_->setLoggerFromString(type, path);
    printMessage("Получатель журнала: " + type);
}

void GameFacade::setFormat(const std::string& type) {
    logger_->setFormatterFromString(type);
    printMessage("Формат журнала: " + type);
}

CommandResult GameFacade::interact(int unitId) {
    return executeCommand(std::make_shared<InteractCommand>(mediator_, unitId));
}

CommandResult GameFacade::changeTerrain(const std::string& type, const Position& cell) {
    if (session_) {
        const auto result = CommandResult::fail("Ландшафт сценария задаётся правилами");
        printMessage(result.message);
        return result;
    }
    return executeCommand(std::make_shared<ChangeTerrainCommand>(mediator_, type, cell));
}

namespace {

GameSession& findSession(GameMode mode, int players) {
    if (mode == GameMode::Capture && players == 1) return Game<CaptureTerritoryRules, 1>::getInstance();
    if (mode == GameMode::Capture && players == 2) return Game<CaptureTerritoryRules, 2>::getInstance();
    if (mode == GameMode::Survival && players == 1) return Game<SurvivalRules, 1>::getInstance();
    throw std::invalid_argument("Допустимые сценарии: capture 1, capture 2, survival 1");
}

}

CommandResult GameFacade::startGame(const std::string& mode, int players) {
    if (mode != "capture" && mode != "survival") return CommandResult::fail("Неизвестный режим: " + mode);
    try {
        return findSession(mode == "capture" ? GameMode::Capture : GameMode::Survival, players).start(*this);
    }
    catch (const std::exception& error) {
        return CommandResult::fail(error.what());
    }
}

CommandResult GameFacade::nextScenarioTurn() {
    if (!session_ || !session_->isRunning()) return CommandResult::fail("Активной игровой сессии нет");
    session_->finishTurn();
    return CommandResult::ok("Ход завершён");
}

CommandResult GameFacade::endGame() {
    if (!session_) return CommandResult::fail("Активной игровой сессии нет");
    return session_->endGame();
}

std::string GameFacade::getGameStats() const {
    return session_ ? session_->describe() : "Сценарий не запущен. Для запуска используйте start_game";
}

void GameFacade::logGameState(const char* from, const char* to) {
    try {
        logger_->record("INFO", "STATE", from, " -> ", to);
    }
    catch (const std::ios_base::failure& error) {
        printMessage(std::string("[Ошибка журнала] ") + error.what());
    }
}

GameMemento GameFacade::createMemento() const {
    auto memento = mediator_->createMemento();
    if (session_) {
        memento.sessionData = session_->getState().data;
        memento.version = GameMemento::kScenarioVersion;
    }
    return memento;
}

void GameFacade::restore(const GameMemento& memento) {
    auto restored = GameMediator::fromMemento(memento, logger_);
    if (const auto& data = memento.getSessionData()) {
        auto& session = findSession(data->mode, data->playerCount);
        session.restore(*this, std::move(restored), *data);
        return;
    }
    if (memento.getSecondBaseData()) throw std::runtime_error("Две базы допустимы только в сценарии");
    if (session_) session_->detach();
    mediator_.swap(restored);
    history_.clear();
}

void GameFacade::logFileResult(const char* source, const CommandResult& result) {
    try { logger_->record(result.success ? "INFO" : "ALERT", source, result.message); }
    catch (const std::ios_base::failure& error) {
        printMessage(std::string("[Ошибка журнала] ") + error.what());
    }
}

CommandResult GameFacade::saveGame(const std::string& filename) {
    const auto result = executeCommand(std::make_shared<SaveCommand>(mediator_, *this, filename));
    logFileResult("SAVE", result);
    return result;
}

CommandResult GameFacade::loadGame(const std::string& filename) {
    const auto result = executeCommand(std::make_shared<LoadCommand>(mediator_, *this, filename));
    logFileResult("LOAD", result);
    return result;
}
