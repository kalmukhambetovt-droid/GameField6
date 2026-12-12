#include "Tests.h"
#include "GameFacade.h"
#include "GameMediator.h"
#include "TerrainTypes.h"
#include "third_party/json.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <type_traits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;

static_assert(!std::is_copy_constructible_v<FileLogger> && !std::is_copy_assignable_v<FileLogger>);

// база уже учла юнита и ресурсы списаны
class FailingBaseFormatter : public TextFormatter {
public:
    std::string format(const LogEvent& event) const override {
        if (event.source == "BASE") throw std::ios_base::failure("проверка отката");
        return TextFormatter::format(event);
    }
};

static void testRollback() {
    std::ostringstream output;
    auto logger = std::make_shared<LoggingProxy>(output);
    GameFacade game(output, logger);
    const auto world = game.getMediator();
    const auto stock = world->getResources().getStock();
    logger->setFormatter(std::make_shared<FailingBaseFormatter>());
    check(!game.processInput("create unit infantry at 5,5") && game.getHistorySize() == 0 &&
        world->getUnits().getUnits().empty() && world->getBase().getUnitCount() == 0 &&
        toString(world->getResources().getStock()) == toString(stock),
        "исключение после списания ресурсов вернуло склад, базу, реестр и историю");
    game.setLogger("null", "");
    check(game.createUnit(UnitType::Infantry, {5, 5}).objectId == 1, "повтор после сбоя получил исходный id");

    game.spawnEnemyUnit(UnitType::Tank, {5, 6});
    const auto unit = world->getUnits().getUnitById(1);
    bool deathSeen = false;
    for (int turn = 0; turn < 12; ++turn) {
        const int hp = unit->getHealth();
        const int enemyHp = world->getUnits().getUnitById(2)->getHealth();
        game.attack(1, 2);
        if (!unit->isAlive()) {
            deathSeen = true;
            check(world->getBase().getLostUnitCount() == 1 && !world->getUnits().getUnitById(1),
                "Observer снял погибшего с учёта");
            check(game.undo().success && world->getUnits().getUnitById(1) == unit &&
                world->getBase().getUnits().front() == unit && unit->getHealth() == hp &&
                !unit->hasActed() && world->getBase().getLostUnitCount() == 0 &&
                world->getUnits().getUnitById(2)->getHealth() == enemyHp,
                "undo смертельного боя вернул исходные объекты, HP, действие и список потерь");
            break;
        }
        game.endTurn(1);
    }
    check(deathSeen, "бой доведён до гибели юнита");
}

static void testCombatEvents() {
    std::ostringstream journal;
    GameFacade game(journal);
    game.changeTerrain("mountains", {5, 4});
    game.createUnit(UnitType::Scout, {5, 4});
    game.spawnEnemyUnit(UnitType::Infantry, {5, 5});
    const auto scout = game.getMediator()->getUnits().getUnitById(1);
    const auto target = game.getMediator()->getUnits().getUnitById(2);
    const int expected = 2 * scout->getDamage() - target->getArmorValue();
    game.attack(1, 2);
    check(target->getMaxHealth() - target->getHealth() == expected &&
        journal.str().find("критический удар") != std::string::npos, "критический удар разведчика изменил HP и записан в COMBAT");

    Base base({2, 2});
    base.setLogger(std::make_shared<LoggingProxy>(journal));
    base.takeDamage(1000);
    base.takeDamage(1000);
    const auto loss = journal.str().find("[ALERT] [BASE]");
    check(!base.isAlive() && loss != std::string::npos && journal.str().find("[ALERT] [BASE]", loss + 1) == std::string::npos,
        "уничтожение базы журналируется один раз при переходе через ноль HP");

    game.spawnEnemyBuilding(BuildingType::PowerPlant, {5, 6});
    for (int turn = 0; turn < 20 && game.getMediator()->getBuildings().getBuildingById(1); ++turn) {
        game.endTurn(1);
        game.attackBuilding(1, 1);
    }
    const auto buildingLog = journal.str();
    const auto alert = buildingLog.find("[ALERT] [COMBAT]");
    check(!game.getMediator()->getBuildings().getBuildingById(1) && alert != std::string::npos &&
        buildingLog.find("здание #1", alert) != std::string::npos &&
        buildingLog.find("[ALERT] [COMBAT]", alert + 1) == std::string::npos,
        "разрушение здания отмечено одним ALERT COMBAT и убирает его с карты");
}

static void testFormats() {
    LogEvent event("INFO", "UNIT:\"Медик\"", "а;б\r\n\"в\"\\\t");
    const auto json = nlohmann::json::parse(JsonFormatter().format(event));
    check(json.at("source") == event.source && json.at("message") == event.message,
        "JSON восстанавливает кавычки, обратный слеш, табуляцию, CR/LF и кириллицу");
    check(CsvFormatter().format(event) == event.timestamp + ";INFO;\"UNIT:\"\"Медик\"\"\";\"а б  \"\"в\"\"\\\t\"",
        "CSV нормализует разделитель и переводы строк, удваивает кавычки");
}

static void testFileErrors(const fs::path& path) {
    std::ostringstream output;
    LoggingProxy proxy(output);
    bool refused = false;
    try { proxy.setLoggerFromString("file", (path / "missing" / "test.log").u8string()); }
    catch (const std::ios_base::failure&) { refused = true; }
    proxy.record("INFO", "USER", "прежний получатель");
    check(refused && output.str().find("прежний получатель") != std::string::npos,
        "ошибка открытия оставила прежний логгер активным");

    const auto locked = path / "locked.log";
#ifdef _WIN32
    bool failed = false;
    {
        const auto handle = CreateFileW(locked.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Не удалось открыть файл для блокировки");
        const std::unique_ptr<void, decltype(&CloseHandle)> owner(handle, &CloseHandle);
        if (!owner || !LockFile(owner.get(), 0, 0, 4096, 0)) throw std::runtime_error("Ошибка подготовки блокировки");
        FileLogger logger(locked.u8string());
        try { logger.record("INFO", "USER", "проверка записи"); }
        catch (const std::ios_base::failure&) { failed = true; }
    }
    check(failed && fs::file_size(locked) == 0, "проверена ошибка записи в открытый файл");
#endif
    const auto moved = path / "renamed.log";
    try {
        FileLogger logger(locked.u8string());
        logger.record("INFO", "USER", "перед исключением");
        throw std::logic_error("проверка RAII");
    }
    catch (const std::logic_error&) {}
    fs::rename(locked, moved);
    check(fs::file_size(moved) > 0, "файл закрыт при раскрутке стека и доступен для переименования");
    fs::remove(moved);
}

void runLoggingTests() {
    std::cout << "\nСценарий 1. Текстовый журнал, движение, бой и окружение\n";
    std::ostringstream journal;
    GameFacade game(journal);
    game.processInput("set_logger console");
    game.processInput("set_format text");
    game.processInput("create unit infantry at 4,4");
    game.processInput("move unit 1 to 5,4");
    game.processInput("interact unit 1");
    game.processInput("spawn enemy infantry at 5,5");
    game.processInput("attack unit 1 target 2");
    game.processInput("terrain forest at 10,10");
    const std::string text = journal.str();
    for (const auto& category : {"[USER]", "[UNIT:Infantry]", "[BASE]", "[COMBAT]", "[ENV]"})
        check(text.find(category) != std::string::npos, category);
    const auto trap = text.find("активировал Trap (!)");
    check(trap != std::string::npos && text.find("активировал Trap (!)", trap + 1) == std::string::npos &&
        text.find("Смена ландшафта (10,10)") != std::string::npos, "нейтральный объект дал одну запись, смена ландшафта видна");
    std::cout << text;
    journal.str("");

    std::cout << "\nСценарий 2. Строительство с журналом JSON в файле\n";
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = fs::temp_directory_path() / ("Lab4-" + std::to_string(stamp));
    if (!fs::create_directory(directory)) throw std::runtime_error("Не создан каталог проверки");
    const auto file = directory / fs::u8path("Журнал Game.jsonl");
    game.processInput("set_format json");
    game.processInput("set_logger file " + file.u8string());
    game.processInput("build barracks at 3,3");
    game.processInput("set_logger console");
    const auto renamed = directory / "closed.jsonl";
    fs::rename(file, renamed);
    std::ifstream input(renamed, std::ios::binary);
    if (!input) throw std::runtime_error("Не удалось прочитать журнал");
    std::string line;
    int builds = 0, userBuilds = 0;
    while (std::getline(input, line)) {
        std::cout << line << '\n';
        const auto event = nlohmann::json::parse(line);
        const auto& source = event.at("source");
        if (source == "BASE") ++builds;
        if (source == "USER" && event.at("message") == "build barracks at 3,3") ++userBuilds;
    }
    if (input.bad() || !input.eof()) throw std::runtime_error("Ошибка чтения журнала");
    input.close();
    check(builds == 1 && userBuilds == 1, "JSON прочитан построчно, по одному событию USER и BASE");
    fs::remove(renamed);

    std::cout << "\nСценарий 3. Отключение и повторное включение\n";
    game.processInput("set_logger null");
    journal.str("");
    game.processInput("create unit worker at 6,4");
    check(game.getMediator()->getUnits().getUnitById(3) && journal.str().find("\"timestamp\"") == std::string::npos,
        "рабочий создан при отключённом журнале");
    game.processInput("set_logger console");
    game.processInput("stats");
    check(journal.str().find("\"timestamp\"") != std::string::npos, "после включения формат JSON сохранён");

    std::cout << "\nСценарий 4. Добыча с переключением CSV и текста\n";
    journal.str("");
    game.processInput("set_format csv");
    game.processInput("collect unit 3 from 1");
    game.processInput("next");
    game.processInput("set_format text");
    game.processInput("collect unit 3 from 1");
    check(journal.str().find(";INFO;UNIT;") != std::string::npos && journal.str().find("[INFO] [UNIT]") != std::string::npos &&
        game.getMediator()->getResources().findPoint(1)->getRemaining() == 250,
        "два сбора по 25 записаны в разных форматах в одном сеансе");
    std::cout << journal.str();
    check(game.undo().success && game.getMediator()->getResources().findPoint(1)->getRemaining() == 275 &&
        game.getMediator()->getBase().getResources() == 25, "undo добычи вернул точку и счётчик базы");
    const auto& map = game.getMediator()->getMap();
    game.processInput("terrain swamp at 10,10");
    check(map.getTerrain({10, 10}).getSymbol() == '~' && game.undo().success &&
        map.getTerrain({10, 10}).getSymbol() == 'f', "undo смены ландшафта восстановил клетку");
    game.processInput("create unit scout at 7,4");
    const auto scout = game.getMediator()->getUnits().getUnitAt({7, 4});
    const int range = scout->getAttackRange();
    game.interact(scout->getId());
    check(scout->getAttackRange() == range + 1 && game.undo().success && scout->getAttackRange() == range,
        "алтарь выбрал стратегию разведчика, отмена вернула дальность");
    game.processInput("create unit worker at 6,4");
    const auto worker = game.getMediator()->getUnits().getUnitAt({6, 4});
    const int wood = game.getMediator()->getResources().getWood();
    game.interact(worker->getId());
    check(game.getMediator()->getResources().getWood() == wood + 25, "сундук через Observer пополнил склад");
    const auto infantry = game.getMediator()->getUnits().getUnitById(1);
    game.moveUnit(1, {5, 6});
    game.endTurn(1);
    const bool entered = game.moveUnit(1, {4, 7}).success;
    check(entered && game.interact(1).success && infantry->getHealth() == infantry->getMaxHealth(), "источник энергии полностью вылечил юнита");
    testCombatEvents();
    testFormats();
    testFileErrors(directory);
    fs::remove(directory);
    testRollback();
}
