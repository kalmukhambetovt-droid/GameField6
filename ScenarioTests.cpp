#include "Tests.h"
#include "Game.h"
#include "GameFacade.h"
#include "GameMediator.h"
#include "GameSaveFile.h"
#include <iostream>
#include <sstream>
#include <type_traits>

using CaptureOne = Game<CaptureTerritoryRules, 1>;
using CaptureTwo = Game<CaptureTerritoryRules, 2>;
using SurvivalOne = Game<SurvivalRules, 1>;

static_assert(!std::is_copy_constructible_v<CaptureTwo> && !std::is_copy_assignable_v<CaptureTwo>);
static_assert(!std::is_move_constructible_v<CaptureTwo> && !std::is_move_assignable_v<CaptureTwo>);

static void captureOne() {
    std::cout << "\nЛР6. Сценарий 1. Захват территории одним игроком\n";
    std::ostringstream output;
    GameFacade facade(output);
    auto& game = CaptureOne::getInstance();
    auto& same = CaptureOne::getInstance();
    facade.processInput("start_game capture 1");
    check(&game == &same && same.isRunning() &&
        game.getState().getBase(0).getUnitCount() == 2 && game.getState().data.points.size() == 3,
        "синглтон сценария запускает базу, два юнита и три точки");

    facade.processInput("create unit infantry at 10,2");
    facade.processInput("build barracks at 10,2");
    check(game.getState().getBase(0).getUnitCount() == 2 && game.getState().getBase(0).getBuildingCount() == 0 &&
        game.getState().data.actionsLeft == 3, "в захвате нельзя нанимать и строить производственные здания вдали от базы");
    facade.processInput("move unit 2 to 6,2");
    const auto first = facade.createMemento();
    facade.processInput("move unit 2 to 6,2");
    facade.processInput("stats game");
    check(first.getSessionData()->scores[0] == 1 && game.getState().data.actionsLeft == 2,
        "ошибка команды и статистика не отнимают действия");

    facade.processInput("move unit 2 to 8,7");
    facade.processInput("move unit 1 to 4,2");
    check(game.getCurrentPlayer() == 0 && game.getState().getTurnNumber() == 2 &&
        game.getState().data.actionsLeft == 3 && game.getState().getUnits().getUnitById(2)->getMovePoints() == 8,
        "после трёх действий начался новый ход, восстановились действия и очки движения");

    facade.processInput("move unit 2 to 11,11");
    check(first.getSessionData()->scores[0] == 1 && game.getState().data.scores[0] == 3 &&
        game.getState().data.result == GameResult::Victory && game.getState().data.winner == 0,
        "третья точка приносит победу, старый снимок сохраняет прежний счёт");

    const std::string log = output.str();
    check(log.find("TurnStartState -> WaitingForActionState") != std::string::npos &&
        log.find("WaitingForActionState -> TurnEndState") != std::string::npos &&
        log.find("WaitingForActionState -> GameOverState") != std::string::npos,
        "переходы всех четырёх состояний записываются через журнал");
}

static void captureTwo() {
    std::cout << "\nЛР6. Сценарий 2. Два игрока на одной карте\n";
    std::ostringstream output;
    GameFacade facade(output);
    auto& game = CaptureTwo::getInstance();
    facade.processInput("start_game capture 2");
    facade.processInput("create unit scout at 2,3");
    facade.processInput("move unit 2 to 6,2");

    std::ostringstream otherOutput;
    GameFacade other(otherOutput);
    check(!facade.startGame("survival", 1).success && !other.startGame("capture", 2).success &&
        game.isRunning() && game.getState().data.scores[0] == 1,
        "активная сессия сохраняется при попытке изменить конфигурацию или открыть её через другой фасад");

    facade.processInput("next_turn");
    const int actions = game.getState().data.actionsLeft;
    facade.processInput("move unit 2 to 8,7");
    check(game.getCurrentPlayer() == 1 && game.getState().data.actionsLeft == actions &&
        game.getState().getUnits().getUnitById(2)->getPosition() == Position{6, 2},
        "второй игрок не может управлять юнитом первого");

    facade.processInput("move unit 4 to 11,11");
    const auto& state = game.getState();
    check(state.data.scores == std::array<int, 2>{1, 1} && state.getBase(0).getUnitCount() == 3 &&
        state.getBase(1).getUnitCount() == 2 &&
        state.getResources(0).getWood() < state.getResources(1).getWood(),
        "игроки занимают общие точки и ведут отдельный учёт юнитов, ресурсов и очков");

    facade.processInput("next_turn");
    facade.processInput("move unit 2 to 8,7");
    facade.processInput("next_turn");
    facade.processInput("move unit 4 to 8,7");
    check(game.getState().data.scores == std::array<int, 2>{2, 1},
        "занятая клетка не позволяет сразу перехватить точку");
    facade.processInput("next_turn");
    facade.processInput("move unit 2 to 8,6");
    facade.processInput("next_turn");
    facade.processInput("move unit 4 to 8,7");
    check(game.getState().data.scores == std::array<int, 2>{1, 2} &&
        game.getState().data.points[1].owner == 1, "при перехвате очко переходит другому игроку");

    const auto target = state.getUnits().getUnitById(2);
    const int health = target->getHealth();
    facade.processInput("attack unit 4 target 2");
    check(target->getHealth() < health, "соперники сражаются на общей карте");

    facade.processInput("next_turn");
    facade.processInput("next_turn");
    facade.processInput("move unit 4 to 6,2");
    check(game.getState().data.result == GameResult::Victory && game.getState().data.winner == 1 &&
        game.getState().data.scores == std::array<int, 2>{0, 3}, "второй игрок может самостоятельно выиграть захват");

    facade.processInput("start_game survival 1");
    check(!game.isRunning() && SurvivalOne::getInstance().isRunning() && facade.getMediator()->getTurn() == 1,
        "после завершения можно запустить другую конфигурацию с чистым миром");
}

static void survival() {
    std::cout << "\nЛР6. Сценарии 3 и 4. Волны, победа и уничтожение базы\n";
    std::ostringstream output;
    GameFacade facade(output);
    auto& game = SurvivalOne::getInstance();
    facade.processInput("start_game survival 1");
    check(game.getState().getBase(0).getHealth() == 300 &&
        game.getState().getResources(0).getStock().wood == 90 && game.getState().data.wave == 1,
        "у выживания отдельные настройки базы, ресурсов и первой волны");

    int lastAttack = 0;
    int lastHealth = 0;
    bool stronger = true;
    bool protectedBase = true;
    for (int wave = 1; wave <= SurvivalRules::kWaves; ++wave) {
        const auto& state = game.getState();
        const int id = state.data.waveUnitId;
        const auto enemy = state.getUnits().getUnitById(id);
        if (!enemy) throw std::runtime_error("Отсутствует юнит волны");
        stronger = stronger && state.data.wave == wave && enemy->getDamage() > lastAttack &&
            enemy->getHealth() > lastHealth && (enemy->getUnitType() == UnitType::Tank) == (wave == 15);
        lastAttack = enemy->getDamage();
        lastHealth = enemy->getHealth();

        if (wave <= 4) {
            for (int unit = 1; unit <= 3 && enemy->isAlive(); ++unit) {
                facade.processInput("attack unit " + std::to_string(unit) + " target " + std::to_string(id));
            }
        }
        facade.processInput("next_turn");
        if (wave <= 4) protectedBase = protectedBase && game.getState().getBase(0).getHealth() == 300;
    }
    check(stronger && lastAttack == 54, "все 15 волн усиливаются, пятнадцатая выводит босса");
    check(protectedBase && game.getState().data.result == GameResult::Victory &&
        game.getState().getBase(0).getHealth() > 0, "перехват волн даёт пережить босса и выиграть");

    facade.processInput("start_game survival 1");
    for (int i = 0; i < SurvivalRules::kWaves; ++i) facade.processInput("next_turn");
    const auto before = serializeMemento(facade.createMemento());
    facade.processInput("move unit 1 to 4,1");
    facade.processInput("next_turn");
    check(game.getState().getBase(0).getHealth() == 0 && game.getState().data.result == GameResult::Defeat &&
        game.getState().getTurnNumber() == 15 && before == serializeMemento(facade.createMemento()),
        "без защиты база разрушается, GameOverState не принимает игровые действия");
    check(output.str().find("Поражение: база уничтожена") != std::string::npos,
        "в конце игры отображается причина поражения");
}

static void facadeActionsAndTurnLimits() {
    std::cout << "\nЛР6. Проверка фасада и предельного хода\n";
    std::ostringstream output;
    GameFacade facade(output);
    auto& solo = CaptureOne::getInstance();
    facade.processInput("start_game capture 1");

    const auto first = facade.moveUnit(2, {6, 2});
    const auto repeated = facade.moveUnit(2, {6, 2});
    check(first.success && !repeated.success && solo.getState().data.scores[0] == 1 &&
        solo.getState().data.actionsLeft == 2, "прямой вызов фасада учитывает только успешные действия");
    const auto battle = facade.moveUnit(1, {4, 2});
    const auto remaining = facade.moveUnit(2, {8, 7});
    check(battle.success && remaining.success && solo.getState().getTurnNumber() == 2 &&
        solo.getState().data.actionsLeft == 3, "вызовы фасада автоматически передают ход при исчерпании действий");

    check(facade.endGame().success && !facade.moveUnit(1, {4, 3}).success &&
        solo.getState().data.result == GameResult::Abandoned, "после конца игры фасад отклоняет игровые действия");

    facade.processInput("start_game capture 1");
    facade.processInput("next 9");
    check(solo.getState().getTurnNumber() == 1, "сценарий запрещает пропускать сразу несколько ходов");
    for (int i = 1; i < CaptureTerritoryRules::kTurnLimit; ++i) facade.processInput("next_turn");
    const bool soloFinalTurn = solo.isRunning() && solo.getState().getTurnNumber() == CaptureTerritoryRules::kTurnLimit;
    facade.processInput("next_turn");
    check(soloFinalTurn && solo.getState().data.result == GameResult::Defeat &&
        solo.getState().getTurnNumber() == CaptureTerritoryRules::kTurnLimit,
        "последний ход можно сыграть, затем без захвата всех точек засчитывается поражение");

    facade.processInput("start_game capture 2");
    auto& duel = CaptureTwo::getInstance();
    facade.processInput("next_turn");
    facade.processInput("move unit 3 to 14,13");
    facade.processInput("move unit 4 to 14,12");
    for (int i = 2; i <= CaptureTerritoryRules::kTurnLimit; ++i) facade.processInput("next_turn");
    check(duel.getState().data.result == GameResult::Draw && duel.getState().data.winner == -1 &&
        duel.getState().getTurnNumber() == CaptureTerritoryRules::kTurnLimit,
        "если цель не выполнена к лимиту в игре вдвоём, засчитывается ничья");
}

void runScenarioTests() {
    captureOne();
    captureTwo();
    survival();
    facadeActionsAndTurnLimits();
}
