#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "Tests.h"
#include "GameFacade.h"
#include "GameMediator.h"
#include "InputParser.h"
#include "TerrainTypes.h"

static int failedChecks = 0;

void check(bool condition, const char* name) {
    if (condition) std::cout << "[OK]   " << name << "\n";
    else {
        std::cout << "[FAIL] " << name << "\n";
        ++failedChecks;
    }
}

static void runMapChecks() {
    std::ostringstream output;
    GameFacade game(output);
    const auto first = game.getMediator();
    const auto second = first;
    check(first.get() == second.get(), "копирование shared_ptr даёт ссылку на того же посредника");

    const Position cell{ 1, 1 };
    GameMap original(4, 4);
    original.setTerrain(cell, std::make_unique<Forest>());

    GameMap copy = original;
    copy.setTerrain(cell, std::make_unique<Mountains>());
    check(original.getTerrain(cell).getSymbol() == 'f' && copy.getTerrain(cell).getSymbol() == '^',
        "копия карты независима от оригинала");

    GameMap assigned(2, 2);
    assigned = original;
    const bool copied = assigned.getWidth() == 4 && assigned.getTerrain(cell).getSymbol() == 'f';
    assigned.setTerrain(cell, std::make_unique<Swamp>());
    check(copied && original.getTerrain(cell).getSymbol() == 'f' && assigned.getTerrain(cell).getSymbol() == '~',
        "после присваивания карты изменение клетки не затрагивает оригинал");
}

static void runSavePreview() {
    namespace fs = std::filesystem;
    std::ostringstream output;
    GameFacade game(output);
    const auto requireSuccess = [](const CommandResult& result) {
        if (!result.success) throw std::runtime_error(result.message);
    };
    const auto player = game.createUnit(UnitType::Infantry, {5, 5});
    requireSuccess(player);
    requireSuccess(game.moveUnit(player.objectId, {10, 10}));
    const auto enemy = game.spawnEnemyUnit(UnitType::Infantry, {10, 11});
    requireSuccess(enemy);
    requireSuccess(game.endTurn(1));

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = fs::temp_directory_path() / ("Lab5-preview-" + std::to_string(stamp));
    const auto file = directory / "mid.sav";
    const std::string filename = file.u8string();
    if (!fs::create_directory(directory)) throw std::runtime_error("Не удалось создать каталог демонстрации");

    const auto cleanUp = [&]() {
        std::error_code error;
        fs::remove(file, error);
        fs::remove(directory, error);
    };
    const auto printState = [&](const char* description) {
        std::cout << description << '\n';
        for (const int id : {player.objectId, enemy.objectId}) {
            const auto unit = game.getMediator()->getUnits().getUnitById(id);
            if (!unit) throw std::runtime_error("Не найден юнит для демонстрации");
            std::cout << "  Юнит #" << id << " [" << factionToString(unit->getFaction()) << "] "
                << toString(unit->getPosition()) << " | HP " << unit->getHealth() << '\n';
        }
    };

    try {
        std::cout << "\nПозиции и здоровье до и после загрузки\n";
        requireSuccess(game.saveGame(filename));
        printState("После save mid.sav");
        requireSuccess(game.moveUnit(player.objectId, {9, 10}));
        requireSuccess(game.attack(player.objectId, enemy.objectId));
        printState("После перемещения и боя, перед load");
        requireSuccess(game.loadGame(filename));
        printState("После load mid.sav");
    }
    catch (...) {
        cleanUp();
        throw;
    }
    cleanUp();
}

static void runInteractive() {
    GameFacade game(std::cout);
    std::cout << "\n Интерактивный режим \n"
        << "help - список команд, exit - выход\n";
    game.processInput("stats map");
    std::string line;
    while (true) {
        std::cout << "\n> " << std::flush;
        if (!std::getline(std::cin, line)) break;
        const std::string word = InputParser::firstWord(line);
        if (word == "exit" || word == "quit") break;
        game.processInput(line);
    }
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    // --demo: все проверки, --demo-lab4: проверки ЛР4 и карты, --play: сразу игра
    const std::string mode = argc > 1 ? argv[1] : "";
    try {
        if (mode != "--play") {
            runLoggingTests();
            runMapChecks();
            if (mode != "--demo-lab4") {
                runSavePreview();
                runSaveTests();
                runScenarioTests();
            }
            std::cout << "\nПроверок не пройдено: " << failedChecks << "\n";
            if (failedChecks == 0) std::cout << "Все проверки пройдены.\n";
        }
        if (mode != "--demo" && mode != "--demo-lab4") runInteractive();
    }
    catch (const std::exception& ex) {
        std::cerr << "[FATAL] " << ex.what() << "\n";
        return EXIT_FAILURE;
    }
    return failedChecks == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
