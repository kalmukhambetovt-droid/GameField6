#include "CombatSystem.h"
#include "Unit.h"
#include "Building.h"
#include <cmath>

double CombatSystem::typeModifier(UnitType attacker, UnitType target) {
    if (attacker == UnitType::Infantry && target == UnitType::Tank) return 0.5;
    if (attacker == UnitType::Tank && target != UnitType::Tank) return 1.25;
    return 1.0;
}

// урон = атака с поправкой за типы минус броня цели вместе с бонусом ландшафта
int CombatSystem::calculateDamage(const Unit& attacker, const Unit& target) const {
    const double power = attacker.getDamage() * (attacker.canCriticalHit() ? 2.0 : 1.0);
    const double modified = power * typeModifier(attacker.getUnitType(), target.getUnitType());
    const Armor targetArmor(target.getArmorValue());
    return targetArmor.reduceDamage(static_cast<int>(std::lround(modified)));
}

int CombatSystem::calculateDamage(const Unit& attacker, const Building& target) const {
    const double modifier = attacker.getUnitType() == UnitType::Tank ? 1.5 : 1.0;
    const Armor targetArmor(target.getArmorValue());
    const double power = attacker.getDamage() * (attacker.canCriticalHit() ? 2.0 : 1.0);
    return targetArmor.reduceDamage(static_cast<int>(std::lround(power * modifier)));
}

CombatReport CombatSystem::resolve(Unit& attacker, Unit& target) {
    const int damage = calculateDamage(attacker, target);
    attacker.attack(target, damage);

    CombatReport report;
    report.critical = attacker.canCriticalHit();
    report.attackerId = attacker.getId();
    report.targetId = target.getId();
    report.damage = damage;
    report.targetHealthLeft = target.getHealth();
    report.targetDestroyed = !target.isAlive();
    // что делать с погибшим юнитом решает посредник, а не система боя
    reportCombat(report);
    return report;
}

CombatReport CombatSystem::counterattack(Unit& defender, Unit& attacker) {
    const int damage = calculateDamage(defender, attacker);
    attacker.takeDamage(damage);

    CombatReport report;
    report.critical = defender.canCriticalHit();
    report.attackerId = defender.getId();
    report.targetId = attacker.getId();
    report.damage = damage;
    report.targetHealthLeft = attacker.getHealth();
    report.targetDestroyed = !attacker.isAlive();
    reportCombat(report);
    return report;
}

CombatReport CombatSystem::resolve(Unit& attacker, Building& target) {
    const int damage = calculateDamage(attacker, target);
    attacker.attackBuilding(target, damage);

    CombatReport report;
    report.critical = attacker.canCriticalHit();
    report.attackerId = attacker.getId();
    report.targetId = target.getId();
    report.targetIsBuilding = true;
    report.damage = damage;
    report.targetHealthLeft = target.getHealth();
    report.targetDestroyed = !target.isAlive();
    reportCombat(report);
    return report;
}

void CombatSystem::reportCombat(const CombatReport& report) {
    logger_->record(report.targetDestroyed ? "ALERT" : "INFO", "COMBAT", "Атакующий #", report.attackerId,
        report.targetIsBuilding ? ", здание #" : ", юнит #", report.targetId, ", урон ", report.damage,
        report.critical ? " (критический удар)" : "", ", осталось HP ", report.targetHealthLeft, report.targetDestroyed ? ", цель уничтожена" : "");
    lockMediator()->notifyCombatResolved(report);
}
