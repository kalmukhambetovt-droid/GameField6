#include "NeutralObject.h"
#include "InteractionStrategies.h"
#include "Unit.h"
#include <utility>

std::shared_ptr<IInteractionStrategy> NeutralObject::strategyFor(const Unit&) const {
    return strategy;
}

void NeutralObject::interact(Unit& unit) const {
    if (!unit.isAlive() || charges == 0) {
        return;
    }
    const std::shared_ptr<IInteractionStrategy> selectedStrategy = strategyFor(unit);
    if (selectedStrategy) {
        selectedStrategy->apply(unit);
        unit.logInteraction(*this);
        isUsed = true;
        --charges;
    }
}

TreasureChest::TreasureChest(std::shared_ptr<IInteractionStrategy> strat)
    : NeutralObject(strat ? std::move(strat) : std::make_shared<ResourceStrategy>(), 1) {
}

Trap::Trap(std::shared_ptr<IInteractionStrategy> strat)
    : NeutralObject(strat ? std::move(strat) : std::make_shared<DamageStrategy>()) {
}

Altar::Altar(std::shared_ptr<IInteractionStrategy> strat)
    : NeutralObject(std::move(strat)) {
}

std::shared_ptr<IInteractionStrategy> Altar::strategyFor(const Unit& unit) const {
    if (strategy) return strategy;
    // разведчик получает дальность, остальные юниты усиливают атаку
    if (unit.getUnitType() == UnitType::Scout) return std::make_shared<RangeBoostStrategy>();
    return std::make_shared<AttackBoostStrategy>();
}

EnergySource::EnergySource(std::shared_ptr<IInteractionStrategy> strat)
    : NeutralObject(strat ? std::move(strat) : std::make_shared<HealthRestoreStrategy>()) {
}

Unit& operator+(Unit& unit, const TreasureChest& chest) {
    chest.interact(unit);
    return unit;
}

Unit& operator-(Unit& unit, const Trap& trap) {
    trap.interact(unit);
    return unit;
}

Unit& operator*(Unit& unit, const Altar& altar) {
    altar.interact(unit);
    return unit;
}

Unit& operator/(Unit& unit, const EnergySource& source) {
    source.interact(unit);
    return unit;
}

Unit& TreasureChest::applyOperator(Unit& unit) const {
    return unit + *this;
}

Unit& Trap::applyOperator(Unit& unit) const {
    return unit - *this;
}

Unit& Altar::applyOperator(Unit& unit) const {
    return unit * *this;
}

Unit& EnergySource::applyOperator(Unit& unit) const {
    return unit / *this;
}

std::ostream& operator<<(std::ostream& out, const NeutralObject& object) {
    return out << object.getName() << " (" << object.getSymbol() << ")";
}
