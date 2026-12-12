#pragma once
#include "Unit.h"
#include <vector>
#include <memory>

class GameFieldIterator {
private:
    std::vector<std::shared_ptr<Unit>>::const_iterator current;

public:
    GameFieldIterator(std::vector<std::shared_ptr<Unit>>::const_iterator current)
        : current(current) {
    }

    // достаем текущего юнита
    const Unit* operator*() const {
        return current->get();
    }

    // переходим к следующему
    GameFieldIterator& operator++() {
        ++current;
        return *this;
    }
    bool operator==(const GameFieldIterator& other) const {
        return current == other.current;
    }
    bool operator!=(const GameFieldIterator& other) const {
        return current != other.current;
    }
};
