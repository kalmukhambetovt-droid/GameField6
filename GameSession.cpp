#include "Game.h"
#include "GameFacade.h"
#include "GameMediator.h"
#include <sstream>

GameSession* GameSession::active_ = nullptr;

GameSession::~GameSession() {
    if (facade_) detach();
}

bool GameSession::canAttach(const GameFacade& facade) const {
    return !active_ || active_->facade_ == &facade;
}

void GameSession::attach(GameFacade& facade, std::shared_ptr<GameMediator> world, std::unique_ptr<GameState> state) {
    if (facade.session_) facade.session_->detach();
    facade.mediator_.swap(world);
    facade.history_.clear();
    gameState_ = std::move(state);
    facade_ = &facade;
    facade.session_ = this;
    active_ = this;
}

void GameSession::detach() {
    facade_->session_ = nullptr;
    facade_ = nullptr;
    state_ = nullptr;
    gameState_.reset();
    active_ = nullptr;
}

CommandResult GameSession::start(GameFacade& facade) {
    if (!canAttach(facade) || (facade.session_ && facade.session_->isRunning())) {
        return CommandResult::fail("Сначала завершите текущую игровую сессию командой end_game");
    }
    const auto& rules = getRules();
    auto world = GameMediator::create(facade.logger_);
    GameSessionData data{};
    data.mode = rules.getMode();
    data.playerCount = getPlayerCount();
    data.currentPlayer = rules.getStartingPlayer();
    auto state = std::make_unique<GameState>(std::move(data), *world);
    rules.setup(*state);
    world->setScenarioTurn(state->data.currentPlayer, false);
    attach(facade, std::move(world), std::move(state));
    changeState(turnStart_);
    state_->handleInput("");
    return CommandResult::ok(describe());
}

void GameSession::restore(GameFacade& facade, std::shared_ptr<GameMediator> world, const GameSessionData& data) {
    if (!canAttach(facade)) throw std::runtime_error("Другая игровая сессия уже открыта");
    const auto& rules = getRules();
    auto state = std::make_unique<GameState>(data, *world);
    if (data.playerCount != getPlayerCount() || data.mode != rules.getMode() ||
        state->getTerrainMap().getWidth() != 16 || state->getTerrainMap().getHeight() != 16) {
        throw std::runtime_error("Некорректное состояние сценария: правила, участники или размер карты");
    }
    rules.validate(*state);
    const bool running = data.result == GameResult::InProgress;
    const auto [result, winner] = evaluateResult(*state, !running && data.result != GameResult::Abandoned);
    const int expectedPlayer = (state->getTurnNumber() - 1 + rules.getStartingPlayer()) % getPlayerCount();
    if (data.currentPlayer != expectedPlayer ||
        (running ? (data.actionsLeft <= 0 || data.actionsLeft > rules.getMaxActionsPerTurn()) : data.actionsLeft != 0) ||
        (data.result == GameResult::Abandoned ? (data.winner != -1 || result != GameResult::InProgress)
            : (data.result != result || data.winner != winner))) {
        throw std::runtime_error("Некорректное состояние сценария: игрок, действия или результат");
    }
    world->maxBuildings = rules.getMaxBuildings();
    world->produceNearBase = rules.producesNearBase();
    world->setScenarioTurn(data.currentPlayer, false);
    attach(facade, std::move(world), std::move(state));
    // В файле сохранён конец предыдущей команды. Очки действий и волна уже восстановлены.
    changeState(running ? static_cast<State&>(waiting_) : static_cast<State&>(gameOver_));
}

void GameSession::changeState(State& state) {
    const char* previous = state_ ? state_->getName() : "Game";
    if (state_) state_->exit();
    state_ = &state;
    facade_->logGameState(previous, state_->getName());
    state_->enter();
}

bool GameSession::isRunning() const {
    return gameState_ && gameState_->data.result == GameResult::InProgress;
}

int GameSession::getCurrentPlayer() const {
    return getState().data.currentPlayer;
}

const GameState& GameSession::getState() const {
    if (!gameState_) throw std::logic_error("Игровая сессия ещё не запущена");
    return *gameState_;
}

bool GameSession::handleInput(const std::string& input) {
    return state_ && state_->handleInput(input);
}

void GameSession::beginTurn() {
    auto& state = *gameState_;
    state.getWorld().prepareScenarioTurn();
    if (state.getTurnNumber() > 1) getRules().beginNextTurn(state);
    state.data.actionsLeft = getRules().getMaxActionsPerTurn();
    getRules().afterAction(state);
    facade_->printMessage("Ход " + std::to_string(state.getTurnNumber()) + ", игрок " +
        std::to_string(state.data.currentPlayer + 1) + ", действий: " + std::to_string(state.data.actionsLeft));
    if (state.data.mode == GameMode::Survival) {
        const auto waveUnit = state.getUnits().getUnitById(state.data.waveUnitId);
        facade_->printMessage("Волна " + std::to_string(state.data.wave) + "/" +
            std::to_string(SurvivalRules::kWaves) + (state.data.wave == SurvivalRules::kWaves ? " (босс)" : "") +
            ": юнит #" + std::to_string(waveUnit->getId()) + ", атака " + std::to_string(waveUnit->getDamage()) +
            ", HP " + std::to_string(waveUnit->getHealth()));
    }
}

std::pair<GameResult, int> GameSession::evaluateResult(const GameState& state, bool turnEnded) const {
    const auto& rules = getRules();
    const auto& data = state.data;
    const bool victory = rules.isVictory(state);
    const bool defeat = rules.isDefeat(state);
    if (defeat) {
        if (data.playerCount == 1) return { GameResult::Defeat, -1 };
        const auto& rivalBase = state.getBase(followingPlayer(data.currentPlayer));
        if (!rivalBase.isAlive() || rivalBase.getUnitCount() == 0) return { GameResult::Draw, -1 };
        return { GameResult::Victory, followingPlayer(data.currentPlayer) };
    }
    if (victory) return { GameResult::Victory, data.currentPlayer };
    if (turnEnded && rules.isTurnLimitReached(state)) {
        return { data.playerCount == 1 ? GameResult::Defeat : GameResult::Draw, -1 };
    }
    return { GameResult::InProgress, -1 };
}

bool GameSession::checkResult(bool turnEnded) {
    const auto [result, winner] = evaluateResult(*gameState_, turnEnded);
    if (result == GameResult::InProgress) return false;
    gameState_->data.result = result;
    gameState_->data.winner = winner;
    gameState_->data.actionsLeft = 0;
    changeState(gameOver_);
    return true;
}

void GameSession::finishTurn() {
    if (!isRunning()) return;
    changeState(turnEnd_);
    state_->handleInput("");
}

void GameSession::nextTurn() {
    if (state_ != &turnEnd_ || !isRunning()) return;
    auto& state = *gameState_;
    state.data.currentPlayer = followingPlayer(state.data.currentPlayer);
    state.getWorld().setScenarioTurn(state.data.currentPlayer, true);
    changeState(turnStart_);
    state_->handleInput("");
}

CommandResult GameSession::endGame() {
    if (!isRunning()) return CommandResult::fail("Активной игровой сессии нет");
    gameState_->data.result = GameResult::Abandoned;
    gameState_->data.actionsLeft = 0;
    changeState(gameOver_);
    return CommandResult::ok("Сессия закрыта. Для новой игры используйте start_game");
}

bool GameSession::acceptsAction() const {
    return state_ == &waiting_;
}

void GameSession::finishAction() {
    auto& state = *gameState_;
    getRules().afterAction(state);
    --state.data.actionsLeft;
    if (!checkResult(false) && state.data.actionsLeft == 0) finishTurn();
}

std::string GameSession::describe() const {
    const auto& state = getState();
    const auto& data = state.data;
    std::ostringstream out;
    out << (data.mode == GameMode::Capture ? "Захват территории" : "Выживание")
        << ". Игроков: " << data.playerCount << ", ход: " << state.getTurnNumber()
        << ", текущий игрок: " << data.currentPlayer + 1 << ", действий осталось: " << data.actionsLeft;
    for (int player = 0; player < data.playerCount; ++player) {
        const auto& base = state.getBase(player);
        out << "\nИгрок " << player + 1 << ": база " << toString(base.getPosition())
            << ", HP " << base.getHealth() << "/" << base.getMaxHealth();
        if (data.mode == GameMode::Capture) out << ", очки " << data.scores[player];
    }
    for (const auto& point : data.points) {
        out << "\nТочка " << toString(point.position) << ": ";
        if (point.owner < 0) out << "свободна";
        else out << "игрок " << point.owner + 1;
    }
    if (data.mode == GameMode::Survival) {
        out << "\nВолна " << data.wave << "/" << SurvivalRules::kWaves;
        const auto unit = state.getUnits().getUnitById(data.waveUnitId);
        if (unit) out << ", юнит #" << unit->getId() << ", атака " << unit->getDamage() << ", HP " << unit->getHealth();
    }
    if (data.result != GameResult::InProgress) out << "\nСессия завершена";
    return out.str();
}

void GameSession::showResult() const {
    const auto& data = getState().data;
    switch (data.result) {
    case GameResult::Victory:
        facade_->printMessage("Победа игрока " + std::to_string(data.winner + 1) + "!");
        break;
    case GameResult::Defeat:
        facade_->printMessage(getState().getBase(0).isAlive() ? "Поражение: цель не выполнена" : "Поражение: база уничтожена");
        break;
    case GameResult::Draw: facade_->printMessage("Ничья"); break;
    case GameResult::Abandoned: facade_->printMessage("Игра завершена игроком"); break;
    case GameResult::InProgress: break;
    }
}
