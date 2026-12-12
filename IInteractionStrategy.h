#pragma once

class Unit;

// стратегия к юниту
class IInteractionStrategy {
public:
    virtual ~IInteractionStrategy() = default;
    virtual void apply(Unit& unit) const = 0;
};
