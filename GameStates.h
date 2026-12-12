#pragma once
#include <string>

class GameSession;

class State {
protected:
    GameSession& game_;

public:
    explicit State(GameSession& game) : game_(game) {}
    virtual ~State() = default;
    virtual void enter() = 0;
    virtual void exit() = 0;
    virtual bool handleInput(const std::string& input) = 0;
    virtual const char* getName() const = 0;
};

class TurnStartState : public State {
public:
    using State::State;
    void enter() override;
    void exit() override {}
    bool handleInput(const std::string& input) override;
    const char* getName() const override { return "TurnStartState"; }
};

class WaitingForActionState : public State {
public:
    using State::State;
    void enter() override {}
    void exit() override {}
    bool handleInput(const std::string& input) override;
    const char* getName() const override { return "WaitingForActionState"; }
};

class TurnEndState : public State {
public:
    using State::State;
    void enter() override;
    void exit() override {}
    bool handleInput(const std::string& input) override;
    const char* getName() const override { return "TurnEndState"; }
};

class GameOverState : public State {
public:
    using State::State;
    void enter() override;
    void exit() override {}
    bool handleInput(const std::string& input) override;
    const char* getName() const override { return "GameOverState"; }
};
