#pragma once
#include "IInteractionStrategy.h"

class AttackBoostStrategy : public IInteractionStrategy {
private:
    int bonus;
public:
    explicit AttackBoostStrategy(int value = 5) : bonus(value) {}
    void apply(Unit& unit) const override;
};

class HealthRestoreStrategy : public IInteractionStrategy {
private:
    int amount;
public:
    // если 0 то восстанавливается фулл здоровье
    explicit HealthRestoreStrategy(int value = 0) : amount(value) {}
    void apply(Unit& unit) const override;
};


class DamageStrategy : public IInteractionStrategy {
private:
    int amount;
public:
    explicit DamageStrategy(int value = 15) : amount(value) {}
    void apply(Unit& unit) const override;
};

class ResourceStrategy : public IInteractionStrategy {
private:
    int amount;
public:
    explicit ResourceStrategy(int value = 25) : amount(value) {}
    void apply(Unit& unit) const override;
};

class RangeBoostStrategy : public IInteractionStrategy {
private:
    int bonus;
public:
    explicit RangeBoostStrategy(int value = 1) : bonus(value) {}
    void apply(Unit& unit) const override;
};
