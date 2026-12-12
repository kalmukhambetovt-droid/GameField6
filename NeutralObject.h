#pragma once
#include <iosfwd>
#include "IInteractionStrategy.h"
#include <memory>
#include <string>
#include <utility>

class Unit;

class NeutralObject {
    friend class GameMediator;
    friend class GameSnapshot;
private:
    mutable bool isUsed = false;
    mutable int charges;

protected:
    std::shared_ptr<IInteractionStrategy> strategy;
    virtual std::shared_ptr<IInteractionStrategy> strategyFor(const Unit& unit) const;

public:
    explicit NeutralObject(std::shared_ptr<IInteractionStrategy> strat = nullptr, int initialCharges = 3)
        : charges(initialCharges), strategy(std::move(strat)) {}
    virtual ~NeutralObject() = default;

    virtual void interact(Unit& unit) const;
    // перегруженный оператор 
    virtual Unit& applyOperator(Unit& unit) const = 0;
    virtual char getSymbol() const = 0;
    virtual std::string getName() const = 0;
    int getCharges() const { return charges; }
};

// сундук с золотом unit + chest
class TreasureChest : public NeutralObject {
public:
    explicit TreasureChest(std::shared_ptr<IInteractionStrategy> strat = nullptr);
    Unit& applyOperator(Unit& unit) const override;
    char getSymbol() const override { return '$'; }
    std::string getName() const override { return "TreasureChest"; }
};

// ловушка unit - trap
class Trap : public NeutralObject {
public:
    explicit Trap(std::shared_ptr<IInteractionStrategy> strat = nullptr);
    Unit& applyOperator(Unit& unit) const override;
    char getSymbol() const override { return '!'; }
    std::string getName() const override { return "Trap"; }
};

// алтарь: unit * altar, где эффект зависит от типа юнита
class Altar : public NeutralObject {
protected:
    std::shared_ptr<IInteractionStrategy> strategyFor(const Unit& unit) const override;
public:
    explicit Altar(std::shared_ptr<IInteractionStrategy> strat = nullptr);
    Unit& applyOperator(Unit& unit) const override;
    char getSymbol() const override { return 'A'; }
    std::string getName() const override { return "Altar"; }
};

// источник энергии: unit / source
class EnergySource : public NeutralObject {
public:
    explicit EnergySource(std::shared_ptr<IInteractionStrategy> strat = nullptr);
    Unit& applyOperator(Unit& unit) const override;
    char getSymbol() const override { return 'E'; }
    std::string getName() const override { return "EnergySource"; }
};

// перегрузка операторов для взаимодействия юнита с нейтральными объектами
Unit& operator+(Unit& unit, const TreasureChest& chest);
Unit& operator-(Unit& unit, const Trap& trap);
Unit& operator*(Unit& unit, const Altar& altar);
Unit& operator/(Unit& unit, const EnergySource& source);

std::ostream& operator<<(std::ostream& out, const NeutralObject& object);
