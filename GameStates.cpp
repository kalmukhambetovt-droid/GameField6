#include "GameStates.h"
#include "Game.h"
#include "GameFacade.h"

void TurnStartState::enter() {
    game_.beginTurn();
}

bool TurnStartState::handleInput(const std::string&) {
    if (!game_.checkResult(false)) game_.changeState(game_.waiting_);
    return true;
}

bool WaitingForActionState::handleInput(const std::string& input) {
    return game_.facade_->dispatchInput(input);
}

void TurnEndState::enter() {
    game_.getRules().endTurn(*game_.gameState_);
}

bool TurnEndState::handleInput(const std::string&) {
    if (!game_.checkResult(true)) game_.nextTurn();
    return true;
}

void GameOverState::enter() {
    game_.showResult();
}

bool GameOverState::handleInput(const std::string&) {
    game_.facade_->printMessage("Игра окончена. Для новой сессии используйте start_game");
    return true;
}
