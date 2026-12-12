#include "Tests.h"
#include "GameFacade.h"
#include "GameMediator.h"
#include "GameSaveFile.h"
#include "third_party/json.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <type_traits>

namespace fs = std::filesystem;

static_assert(std::is_copy_constructible_v<GameMemento> && !std::is_copy_assignable_v<GameMemento>);

static void writeSave(const fs::path& path, const std::string& body,
                      const char* signature = "GAME_SAVE_V1", int version = 1, bool badCrc = false) {
    std::ofstream output(path, std::ios::binary);
    if (!output) throw std::runtime_error("Не удалось создать файл для проверки");
    output.exceptions(std::ios::failbit | std::ios::badbit);
    const auto crc = FileValidator::crc32(body);
    output << signature << '\n' << version << '\n' << std::hex << std::setw(8) << std::setfill('0')
        << (badCrc ? crc ^ 1u : crc) << '\n' << body;
    output.close();
}

static void runSaveScenarios(const fs::path& directory) {
    std::ostringstream output;
    GameFacade game(output);
    const auto file = directory / "game1.sav";
    const auto mid = directory / fs::u8path("бой mid.sav");
    const auto corrupt = directory / "corrupt.sav";
    const auto path = [](const fs::path& filePath) { return '"' + filePath.u8string() + '"'; };

    std::cout << "\nЛР5. Сценарий 1. Сохранение после перемещения\n";
    game.processInput("create unit infantry at 5,5");
    game.processInput("move unit 1 to 10,10");
    game.processInput("save " + path(file));
    const auto snapshot = game.createMemento();
    const auto copied = snapshot;
    const auto body = serializeMemento(snapshot);
    check(FileValidator::validate(file.u8string()) && body == serializeMemento(GameLoader::load(file.u8string())),
        "команда save записала читаемый снимок");
    check(snapshot.getUnitsData().size() == 1 && snapshot.getUnitsData().front().position == Position{10, 10},
        "в файле юнит #1 в клетке (10,10)");

    std::cout << "\nЛР5. Сценарий 2. Загрузка и stats units\n";
    game.processInput("next");
    game.processInput("move unit 1 to 9,10");
    const auto oldWorld = game.getMediator();
    game.processInput("load " + path(file));
    game.processInput("stats units");
    const auto world = game.getMediator();
    const auto unit = world->getUnits().getUnitById(1);
    check(world != oldWorld && oldWorld->getUnits().getUnitById(1)->getPosition() == Position{9, 10} &&
        unit && unit->getPosition() == Position{10, 10} &&
        unit->getHealth() == 100 && unit->getDamage() == 12 && unit->getBaseArmor() == 2,
        "load восстановил координаты, HP, атаку и броню");
    check(serializeMemento(copied) == body && game.getHistorySize() == 0,
        "копия снимка независима, успешная загрузка начинает новую историю undo");
    std::cout << "\nЛР5. Сценарий 3. Отклонение повреждённого файла\n";
    fs::copy_file(file, corrupt);
    {
        std::fstream stream(corrupt, std::ios::binary | std::ios::in | std::ios::out);
        stream.exceptions(std::ios::failbit | std::ios::badbit);
        stream.seekp(-1, std::ios::end);
        stream.put(']');
        stream.close();
    }
    game.processInput("next");
    const auto beforeCorrupt = serializeMemento(game.createMemento());
    game.processInput("load " + path(corrupt));
    check(!FileValidator::validate(corrupt.u8string()) && world == game.getMediator() &&
        beforeCorrupt == serializeMemento(game.createMemento()) && game.getHistorySize() == 1 &&
        output.str().find("[ALERT] [LOAD]") != std::string::npos &&
        output.str().find("Контрольная сумма CRC32 не совпадает") != std::string::npos,
        "испорченный байт отклонён, мир и история команд сохранены");
    fs::rename(corrupt, directory / "closed.sav");
    check(fs::exists(directory / "closed.sav"), "файл проверки можно переименовать после исключения");

    std::cout << "\nЛР5. Сценарий 4. Сохранение до боя и загрузка в том же сеансе\n";
    game.processInput("spawn enemy infantry at 10,11");
    game.processInput("save " + path(mid));
    const auto beforeFight = serializeMemento(game.createMemento());
    game.processInput("attack unit 1 target 2");
    check(world->getUnits().getUnitById(2)->getHealth() < 100 && unit->hasActed(),
        "после save игра продолжилась и бой изменил состояние");
    game.processInput("load " + path(mid));
    check(serializeMemento(game.createMemento()) == beforeFight &&
        output.str().find("[INFO] [SAVE]") != std::string::npos && output.str().find("[INFO] [LOAD]") != std::string::npos,
        "load вернул мир до боя, события SAVE и LOAD видны в журнале");
    check(game.attack(1, 2).success && game.undo().success &&
        serializeMemento(game.createMemento()) == beforeFight, "бой и undo работают и после загрузки");

    check(game.saveGame(file.u8string()).success &&
        serializeMemento(GameLoader::load(file.u8string())) == beforeFight, "повторное сохранение заменяет старый файл");
    check(FileValidator::crc32("123456789") == 0xcbf43926u, "CRC32 совпал с контрольным вектором");
}

static void testInvalidSaves(const fs::path& directory) {
    std::ostringstream output;
    GameFacade game(output);
    const auto world = game.getMediator();
    game.endTurn(1);
    const auto original = serializeMemento(game.createMemento());
    const auto invalid = directory / "invalid.sav";
    const auto verify = [&](const char* reason, const char* label) {
        const auto result = game.loadGame(invalid.u8string());
        check(!result.success && result.message.find(reason) != std::string::npos &&
            game.getMediator() == world && game.getHistorySize() == 1 &&
            serializeMemento(game.createMemento()) == original, label);
    };
    writeSave(invalid, original, "NOT_A_SAVE");
    verify("сигнатура", "неверная сигнатура отклонена");
    writeSave(invalid, original, "GAME_SAVE_V1", 2);
    verify("Версия", "неверная версия отклонена");
    writeSave(invalid, original, "GAME_SAVE_V1", 1, true);
    verify("CRC32", "неверная контрольная сумма отклонена");
    writeSave(invalid, "{");
    verify("Некорректный JSON", "обрезанный JSON с верной CRC32 отклонён");

    auto json = nlohmann::json::parse(original);
    json["mapData"]["width"] = 16.5;
    writeSave(invalid, json.dump());
    verify("Ожидалось целое", "дробное значение вместо целого отклонено");

    json = nlohmann::json::parse(original);
    json.erase("neutralObjectsData");
    writeSave(invalid, json.dump());
    verify("Некорректный JSON", "обязательное отсутствующее поле обнаружено");

    json = nlohmann::json::parse(original);
    json["gameProgressData"]["productionQueue"].push_back({
        {"buildingId", 99}, {"nextTicket", 1}, {"orders", nlohmann::json::array()} });
    writeSave(invalid, json.dump());
    verify("очередь производства", "ссылка на отсутствующее здание отклонена после проверки CRC32");

    const auto missing = directory / "missing" / "game.sav";
    check(!game.loadGame(missing.u8string()).success && !game.saveGame(missing.u8string()).success,
        "ошибки чтения и записи возвращены пользователю");
    const auto blocked = directory / "occupied";
    fs::create_directory(blocked);
    check(!game.saveGame(blocked.u8string()).success && fs::is_directory(blocked) &&
        !fs::exists(directory / "occupied.tmp"), "при ошибке замены временный файл и каталог закрыты и удалены");
    fs::remove(blocked);
}

static void testFullState(const fs::path& directory) {
    std::ostringstream output;
    GameFacade game(output);
    const auto file = directory / "full.sav";
    const auto world = game.getMediator();
    const bool prepared = game.buildBuilding(BuildingType::Barracks, {3, 3}).success &&
        game.buildBuilding(BuildingType::Laboratory, {3, 4}).success &&
        game.buildBuilding(BuildingType::Warehouse, {8, 2}).success && game.endTurn(3).success &&
        game.research("attack_upgrade").success && game.endTurn(2).success &&
        game.createUnit(UnitType::Scout, {7, 4}).success && game.interact(1).success &&
        game.createUnit(UnitType::Worker, {7, 5}).success && game.collectResource(2, 1).success &&
        game.spawnEnemyUnit(UnitType::Scout, {12, 9}).success && game.research("armor_upgrade").success &&
        game.produceUnit(1, UnitType::Scout).success && game.produceUnit(1, UnitType::Medic).success &&
        game.distributeResources(ResourceType::Wood, {1, std::nullopt}, 10).success &&
        game.buildBuilding(BuildingType::Hospital, {4, 3}).success && game.changeTerrain("forest", {15, 15}).success;
    if (!prepared) throw std::runtime_error("Не удалось подготовить полный мир для проверки:\n" + output.str());
    world->getUnits().getUnitById(2)->takeDamage(1000);
    check(game.interact(1).success && game.undo().success, "undo вернул заряд алтаря и бонус юнита");

    const auto snapshot = game.createMemento();
    const auto& base = snapshot.getBaseData();
    const auto& progress = snapshot.getGameProgressData();
    check(base.currentUnits == 1 && base.lostUnits.size() == 1 && base.capacity == 750 &&
        base.allocations.size() == 1 && base.resourcePoints.front().getRemaining() == 275 &&
        base.buildings.back().buildProgress == 0 && snapshot.getMapData().terrainTypes[15][15] == 'f' &&
        snapshot.getNeutralObjectsData().back().isUsed && snapshot.getNeutralObjectsData().back().charges == 2 &&
        snapshot.getUnitsData().front().rangeBonus == 1 && progress.currentResearch.size() == 1 &&
        progress.productionQueue.front().orders.size() == 2 && progress.attackUpgrade == 3,
        "снимок содержит изменённые данные всех пяти категорий");
    const auto savedBody = serializeMemento(snapshot);
    const bool saved = game.saveGame(file.u8string()).success;
    game.endTurn(2);
    const bool loaded = game.loadGame(file.u8string()).success;
    check(saved && loaded && game.getMediator() != world && serializeMemento(game.createMemento()) == savedBody,
        "полный снимок совпал после JSON и полной замены мира");

    const auto restored = game.getMediator();
    const auto unit = restored->getUnits().getUnitById(1);
    check(unit && restored->getBase().getUnits().front() == unit &&
        restored->getBase().getBuildings().front() == restored->getBuildings().getBuildingById(1),
        "база и менеджеры используют одни восстановленные объекты");
    unit->takeDamage(1000);
    check(!restored->getUnits().getUnitById(1) && restored->getBase().getLostUnitCount() == 2,
        "подписка Observer после загрузки передаёт потерю ровно один раз");
    game.endTurn(2);
    check(restored->getBase().hasTechnology("armor_upgrade") && restored->getUnits().getUnitById(4) &&
        restored->getUnits().getUnitById(4)->getUnitType() == UnitType::Scout &&
        restored->getUnits().getUnitById(5) && restored->getUnits().getUnitById(5)->getUnitType() == UnitType::Medic,
        "после загрузки Mediator завершает исследование и заказы по порядку с прежними ID");
}

static void testScenarioSave(const fs::path& directory) {
    std::ostringstream output;
    GameFacade game(output);
    const auto file = directory / "scenario.sav";
    const auto invalid = directory / "invalid-scenario.sav";
    const auto old = directory / "old-world.sav";

    check(game.saveGame(old.u8string()).success, "обычная игра по-прежнему сохраняется как V1");
    game.processInput("start_game capture 2");
    game.processInput("move unit 2 to 6,2");
    game.processInput("next_turn");
    game.processInput("move unit 4 to 11,11");
    game.processInput("build laboratory at 14,13");
    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("research armor_upgrade");
    const auto snapshot = game.createMemento();
    const auto& data = snapshot.getSessionData().value();
    const auto before = serializeMemento(snapshot);
    check(data.currentPlayer == 1 && data.actionsLeft == 2 && data.scores == std::array<int, 2>{1, 1} &&
        snapshot.getGameProgressData().currentResearch.size() == 1 &&
        snapshot.getSecondBaseData()->stock.wood < snapshot.getBaseData().stock.wood,
        "снимок V2 содержит отдельный склад, счёт, активного игрока, действия и исследование второго игрока");

    const bool saved = game.saveGame(file.u8string()).success;
    game.processInput("next_turn");
    const auto changed = game.getMediator();
    const bool loaded = game.loadGame(file.u8string()).success;
    check(saved && loaded && GameLoader::load(file.u8string()).getVersion() == GameMemento::kScenarioVersion &&
        game.getMediator() != changed && serializeMemento(game.createMemento()) == before,
        "V2 восстанавливает мир и сессию с середины хода без обновления действий");
    game.processInput("create unit infantry at 14,12");
    const auto world = game.getMediator();
    const auto historySize = game.getHistorySize();
    const auto beforeInvalid = serializeMemento(game.createMemento());
    auto invalidBody = nlohmann::json::parse(beforeInvalid);
    invalidBody["sessionData"]["scores"][1] = 3;
    writeSave(invalid, invalidBody.dump(), FileValidator::kScenarioSignature, GameMemento::kScenarioVersion);
    check(!game.loadGame(invalid.u8string()).success && game.getMediator() == world &&
        historySize == 1 && game.getHistorySize() == historySize &&
        serializeMemento(game.createMemento()) == beforeInvalid,
        "V2 с верной CRC32 и неверным счётом сохраняет активную сессию и историю");

    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("next_turn");
    game.processInput("next_turn");
    const auto resumed = game.getMediator();
    check(resumed->getBase(1).hasTechnology("armor_upgrade") && !resumed->getBase(0).hasTechnology("armor_upgrade"),
        "после загрузки исследование завершается только у владельца лаборатории");

    check(game.loadGame(old.u8string()).success && !game.createMemento().getSessionData() && game.getMediator()->getTurn() == 1,
        "загрузка V1 из сценария возвращает прежний режим без сценария");
    game.processInput("start_game survival 1");
    game.processInput("next_turn");
    game.processInput("attack unit 1 target 5");
    const auto waveSave = serializeMemento(game.createMemento());
    const bool waveSaved = game.saveGame(file.u8string()).success;
    game.processInput("next_turn");
    check(waveSaved && game.loadGame(file.u8string()).success &&
        serializeMemento(game.createMemento()) == waveSave, "V2 сохраняет номер волны, бойца и урон в середине хода");

    game.processInput("end_game");
    const bool finishedSaved = game.saveGame(file.u8string()).success;
    game.processInput("start_game capture 1");
    check(finishedSaved && game.loadGame(file.u8string()).success &&
        game.createMemento().getSessionData()->result == GameResult::Abandoned,
        "V2 загружает завершённую сессию с её результатом");
}

void runSaveTests() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = fs::temp_directory_path() / ("Lab5-" + std::to_string(stamp));
    if (!fs::create_directory(directory)) throw std::runtime_error("Не создан каталог проверки сохранений");
    runSaveScenarios(directory);
    testInvalidSaves(directory);
    testFullState(directory);
    testScenarioSave(directory);
    for (const auto& entry : fs::directory_iterator(directory)) fs::remove(entry.path());
    fs::remove(directory);
}
