#pragma once
#include "MediatorColleague.h"
#include "Logging.h"

class Unit;
class Building;

// расчёт и применение урона, результат боя уходит посреднику
class CombatSystem : public MediatorColleague {
private:
    std::shared_ptr<ILogger> logger_;
    void reportCombat(const CombatReport& report);
    // поправка за сочетание типов: танк хорошо ломает здания, пехоте танк пробить трудно
    static double typeModifier(UnitType attacker, UnitType target);

public:
    void setLogger(std::shared_ptr<ILogger> logger) { logger_ = std::move(logger); }
    int calculateDamage(const Unit& attacker, const Unit& target) const;
    int calculateDamage(const Unit& attacker, const Building& target) const;

    CombatReport resolve(Unit& attacker, Unit& target);
    CombatReport resolve(Unit& attacker, Building& target);
    // ответный удар выжившей цели, не тратит её действие в ходу
    CombatReport counterattack(Unit& defender, Unit& attacker);
};
