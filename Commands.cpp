#include <sstream>
#include <stdexcept>
#include <utility>

#include "BaseCommands.h"
#include "Command.h"
#include "CommandHistory.h"
#include "GameCommands.h"
#include "GameFacade.h"
#include "GameMediator.h"
#include "GameSaveFile.h"
#include "UnitCommands.h"

Command::Command(std::shared_ptr<GameMediator> mediator)
    : mediator_(std::move(mediator)), result_(), executed_(false), undone_(false) {
    if (!mediator_) throw std::invalid_argument("Команде нужен посредник");
}

void Command::execute() {
    if (executed_) throw std::logic_error("Этот объект команды уже выполнен");
    if (storesInHistory()) before_ = std::make_unique<GameSnapshot>(*mediator_);
    executed_ = true;
    try {
        apply();
        if (!result_.success) rollback();
    }
    catch (...) {
        rollback();
        throw;
    }
}

void Command::rollback() noexcept {
    if (before_) {
        before_->restore();
        before_.reset();
    }
}

CommandResult Command::undo() {
    if (!canUndo() || !before_) return CommandResult::fail("Нет выполненного действия для отмены");
    CommandResult result = CommandResult::ok("Отменено: " + describe());
    rollback();
    undone_ = true;
    return result;
}

CommandHistory::CommandHistory(size_t maxSize) : commands(), limit(maxSize) {
    if (maxSize == 0) throw std::invalid_argument("Размер истории должен быть больше нуля");
    commands.reserve(limit);
}

void CommandHistory::push(std::shared_ptr<Command> command) {
    if (!command) throw std::invalid_argument("Нельзя сохранить пустую команду");
    // самая старая команда вытесняется, чтобы история не росла бесконечно
    if (commands.size() >= limit) commands.erase(commands.begin());
    commands.push_back(std::move(command));
}

CommandResult CommandHistory::undo() {
    if (commands.empty()) return CommandResult::fail("История команд пуста, отменять нечего");
    const std::shared_ptr<Command>& last = commands.back();
    if (!last->isUndoable()) {
        return CommandResult::fail("Последнее действие (" + last->describe() + ") необратимо, отмена невозможна");
    }
    CommandResult result = last->undo();
    // если отмена не удалась, команда остаётся в истории
    if (result.success) commands.pop_back();
    return result;
}

std::shared_ptr<Command> CommandHistory::getLastCommand() const {
    if (commands.empty()) return nullptr;
    return commands.back();
}

std::string CommandHistory::describe() const {
    std::ostringstream out;
    out << " История команд (" << commands.size() << ") ";
    if (commands.empty()) out << "\nпусто";
    for (size_t i = 0; i < commands.size(); ++i) {
        out << "\n  " << i + 1 << ". " << commands[i]->describe()
            << (commands[i]->isUndoable() ? "" : " [необратима]");
    }
    return out.str();
}

CreateUnitCommand::CreateUnitCommand(std::shared_ptr<GameMediator> mediator, UnitType unitType, int posX, int posY)
    : Command(std::move(mediator)), type(unitType), x(posX), y(posY) {
}

void CreateUnitCommand::apply() {
    result_ = mediator_->createUnit(type, Position{ x, y });
}

std::string CreateUnitCommand::describe() const {
    return "CreateUnitCommand: " + unitTypeToString(type) + " в (" + std::to_string(x) + "," + std::to_string(y) + ")";
}

MoveUnitCommand::MoveUnitCommand(std::shared_ptr<GameMediator> mediator, int id, int x, int y)
    : Command(std::move(mediator)), unitId(id), targetX(x), targetY(y) {
}

void MoveUnitCommand::apply() {
    result_ = mediator_->moveUnit(unitId, Position{ targetX, targetY });
}

std::string MoveUnitCommand::describe() const {
    return "MoveUnitCommand: юнит #" + std::to_string(unitId) + " -> (" + std::to_string(targetX) + "," +
        std::to_string(targetY) + ")";
}

AttackCommand::AttackCommand(std::shared_ptr<GameMediator> mediator, int attacker, int target, AttackTarget kind)
    : Command(std::move(mediator)), attackerId(attacker), targetId(target), targetKind(kind) {
}

void AttackCommand::apply() {
    if (targetKind == AttackTarget::Base) {
        result_ = mediator_->attackBase(attackerId);
    }
    else if (targetKind == AttackTarget::Building) {
        result_ = mediator_->attackBuilding(attackerId, targetId);
    }
    else {
        result_ = mediator_->resolveCombat(attackerId, targetId);
    }
}

std::string AttackCommand::describe() const {
    if (targetKind == AttackTarget::Base) return "Юнит #" + std::to_string(attackerId) + " атакует базу противника";
    return "AttackCommand: юнит #" + std::to_string(attackerId) + " атакует " +
        (targetKind == AttackTarget::Building ? "здание #" : "юнита #") + std::to_string(targetId);
}

CollectResourceCommand::CollectResourceCommand(std::shared_ptr<GameMediator> mediator, int id, int pointId)
    : Command(std::move(mediator)), unitId(id), resourcePointId(pointId) {
}

void CollectResourceCommand::apply() {
    result_ = mediator_->collectResource(unitId, resourcePointId);
}

std::string CollectResourceCommand::describe() const {
    return "CollectResourceCommand: юнит #" + std::to_string(unitId) + " добывает на точке #" +
        std::to_string(resourcePointId);
}

HealCommand::HealCommand(std::shared_ptr<GameMediator> mediator, int id, int target, HealMode healMode)
    : Command(std::move(mediator)), unitId(id), targetId(target), mode(healMode) {
}

void HealCommand::apply() {
    if (mode == HealMode::Hospital) {
        result_ = mediator_->healAtHospital(unitId, targetId);
    }
    else {
        result_ = mediator_->healUnit(unitId, targetId);
    }
}

std::string HealCommand::describe() const {
    if (mode == HealMode::Hospital) {
        return "HealCommand: юнит #" + std::to_string(unitId) + " идёт в госпиталь #" + std::to_string(targetId);
    }
    return "HealCommand: медик #" + std::to_string(unitId) + " лечит юнита #" + std::to_string(targetId);
}

BuildBuildingCommand::BuildBuildingCommand(std::shared_ptr<GameMediator> mediator, BuildingType type, int posX, int posY)
    : Command(std::move(mediator)), buildingType(type), x(posX), y(posY) {
}

void BuildBuildingCommand::apply() {
    result_ = mediator_->buildBuilding(buildingType, Position{ x, y });
}

std::string BuildBuildingCommand::describe() const {
    return "BuildBuildingCommand: " + buildingTypeToString(buildingType) + " в (" + std::to_string(x) + "," +
        std::to_string(y) + ")";
}

ResearchCommand::ResearchCommand(std::shared_ptr<GameMediator> mediator, std::string technology)
    : Command(std::move(mediator)), technologyId(std::move(technology)) {
}

void ResearchCommand::apply() {
    result_ = mediator_->startResearch(technologyId);
}

std::string ResearchCommand::describe() const {
    return "ResearchCommand: " + technologyId;
}

DistributeResourcesCommand::DistributeResourcesCommand(std::shared_ptr<GameMediator> mediator, ResourceType resource,
                                                       const DistributionTarget& target, int count)
    : Command(std::move(mediator)), from(resource), to(target), amount(count) {
}

void DistributeResourcesCommand::apply() {
    result_ = mediator_->distributeResources(from, to, amount);
}

std::string DistributeResourcesCommand::describe() const {
    return "DistributeResourcesCommand: " + std::to_string(amount) + " (" + resourceTypeToString(from) + ") -> " +
        to.describe();
}

ProduceUnitCommand::ProduceUnitCommand(std::shared_ptr<GameMediator> mediator, int building, UnitType type)
    : Command(std::move(mediator)), buildingId(building), unitType(type) {
}

void ProduceUnitCommand::apply() {
    result_ = mediator_->produceUnit(buildingId, unitType);
}

std::string ProduceUnitCommand::describe() const {
    return "ProduceUnitCommand: " + unitTypeToString(unitType) + " в здании #" + std::to_string(buildingId);
}

StatsCommand::StatsCommand(std::shared_ptr<GameMediator> mediator, StatsScope statsScope, int id)
    : Command(std::move(mediator)), scope(statsScope), unitId(id) {
}

void StatsCommand::apply() {
    result_ = mediator_->getStats(scope, unitId);
}

std::string StatsCommand::describe() const {
    switch (scope) {
    case StatsScope::Summary:   return "StatsCommand: общая статистика";
    case StatsScope::Units:     return "StatsCommand: юниты";
    case StatsScope::Buildings: return "StatsCommand: здания";
    case StatsScope::Resources: return "StatsCommand: ресурсы";
    case StatsScope::Research:  return "StatsCommand: исследования";
    case StatsScope::Map:       return "StatsCommand: карта";
    case StatsScope::Unit:      return "StatsCommand: юнит #" + std::to_string(unitId);
    }
    throw std::invalid_argument("Неизвестный раздел статистики");
}

EndTurnCommand::EndTurnCommand(std::shared_ptr<GameMediator> mediator, int count)
    : Command(std::move(mediator)), turns(count) {
}

void EndTurnCommand::apply() {
    result_ = mediator_->advanceTurn(turns);
}

std::string EndTurnCommand::describe() const {
    return "EndTurnCommand: ходов " + std::to_string(turns);
}

SpawnEnemyUnitCommand::SpawnEnemyUnitCommand(std::shared_ptr<GameMediator> mediator, UnitType unitType, int posX, int posY)
    : Command(std::move(mediator)), type(unitType), x(posX), y(posY) {
}

void SpawnEnemyUnitCommand::apply() {
    result_ = mediator_->spawnEnemyUnit(type, Position{ x, y });
}

std::string SpawnEnemyUnitCommand::describe() const {
    return "SpawnEnemyUnitCommand: враг " + unitTypeToString(type) + " в (" + std::to_string(x) + "," +
        std::to_string(y) + ")";
}

SpawnEnemyBuildingCommand::SpawnEnemyBuildingCommand(std::shared_ptr<GameMediator> mediator, BuildingType buildingType,
                                                     int posX, int posY)
    : Command(std::move(mediator)), type(buildingType), x(posX), y(posY) {
}

void SpawnEnemyBuildingCommand::apply() {
    result_ = mediator_->spawnEnemyBuilding(type, Position{ x, y });
}

std::string SpawnEnemyBuildingCommand::describe() const {
    return "SpawnEnemyBuildingCommand: вражеское здание " + buildingTypeToString(type) + " в (" +
        std::to_string(x) + "," + std::to_string(y) + ")";
}

void InteractCommand::apply() {
    result_ = mediator_->interact(unitId);
}

void ChangeTerrainCommand::apply() {
    result_ = mediator_->changeTerrain(type, cell);
}

SaveCommand::SaveCommand(std::shared_ptr<GameMediator> mediator, const GameFacade& facade, std::string path)
    : Command(std::move(mediator)), game(facade), filename(std::move(path)) {
}

void SaveCommand::apply() {
    try {
        result_ = CommandResult::ok("Игра сохранена: " + filename);
        GameSaver::save(game, filename);
    }
    catch (const std::runtime_error& error) {
        result_ = CommandResult::fail("Сохранение " + filename + ": " + error.what());
    }
}

LoadCommand::LoadCommand(std::shared_ptr<GameMediator> mediator, GameFacade& facade, std::string path)
    : Command(std::move(mediator)), game(facade), filename(std::move(path)) {
}

void LoadCommand::apply() {
    try {
        result_ = CommandResult::ok("Игра загружена: " + filename);
        game.restore(GameLoader::load(filename));
    }
    catch (const std::runtime_error& error) {
        result_ = CommandResult::fail("Загрузка " + filename + ": " + error.what());
    }
}
