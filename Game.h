#pragma once
#include "CommandTypes.h"
#include "GameRules.h"
#include "GameStates.h"
#include <memory>
#include <type_traits>
#include <utility>

class GameFacade;

class GameSession {
    friend class GameFacade;
    friend class TurnStartState;
    friend class WaitingForActionState;
    friend class TurnEndState;
    friend class GameOverState;

private:
    static GameSession* active_;
    GameFacade* facade_ = nullptr;
    std::unique_ptr<GameState> gameState_;
    TurnStartState turnStart_{ *this };
    WaitingForActionState waiting_{ *this };
    TurnEndState turnEnd_{ *this };
    GameOverState gameOver_{ *this };
    State* state_ = nullptr;

    bool canAttach(const GameFacade& facade) const;
    void attach(GameFacade& facade, std::shared_ptr<GameMediator> world, std::unique_ptr<GameState> state);
    void detach();
    void nextTurn();
    void changeState(State& state);
    void restore(GameFacade& facade, std::shared_ptr<GameMediator> world, const GameSessionData& data);
    void beginTurn();
    void finishTurn();
    std::pair<GameResult, int> evaluateResult(const GameState& state, bool turnEnded) const;
    bool checkResult(bool turnEnded);
    void showResult() const;
    bool acceptsAction() const;
    void finishAction();
    std::string describe() const;

protected:
    GameSession() = default;
    virtual int followingPlayer(int player) const = 0;
    virtual const IGameRules& getRules() const = 0;
    virtual int getPlayerCount() const = 0;

public:
    virtual ~GameSession();
    GameSession(const GameSession&) = delete;
    GameSession& operator=(const GameSession&) = delete;
    GameSession(GameSession&&) = delete;
    GameSession& operator=(GameSession&&) = delete;

    CommandResult start(GameFacade& facade);
    CommandResult endGame();
    bool handleInput(const std::string& input);
    bool isRunning() const;
    int getCurrentPlayer() const;
    const GameState& getState() const;
};

template<class Rules, int Players>
class Game final : public GameSession {
    static_assert(std::is_base_of_v<IGameRules, Rules>, "Rules должен реализовать IGameRules");
    static_assert(Players == 1 || Players == 2, "Поддерживается один или два игрока");
    static_assert(Players == 1 || !std::is_same_v<Rules, SurvivalRules>, "Выживание рассчитано на одного игрока");

private:
    const Rules gameRules_{};
    Game() = default;
    ~Game() override = default;

    const IGameRules& getRules() const override { return gameRules_; }
    int getPlayerCount() const override { return Players; }
    int followingPlayer(int player) const override {
        if constexpr (Players == 2) {
            return 1 - player;
        }
        else {
            return 0;
        }
    }

public:
    static Game& getInstance() {
        static Game instance;
        return instance;
    }
};
