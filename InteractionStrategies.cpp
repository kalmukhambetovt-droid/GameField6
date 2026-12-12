#include "InteractionStrategies.h"
#include "Unit.h"

void AttackBoostStrategy::apply(Unit& unit) const {
    unit.upgradeAttack(bonus);
}

void HealthRestoreStrategy::apply(Unit& unit) const {
    if (amount == 0) {
        unit.heal(unit.getMaxHealth() - unit.getHealth());
    }
    else {
        unit.heal(amount);
    }
}


void DamageStrategy::apply(Unit& unit) const {
    unit.takeDamage(Armor(unit.getArmorValue()).reduceDamage(amount));
}

void ResourceStrategy::apply(Unit& unit) const {
    unit.collectResources(amount);
}

void RangeBoostStrategy::apply(Unit& unit) const {
    unit.increaseRange(bonus);
}
