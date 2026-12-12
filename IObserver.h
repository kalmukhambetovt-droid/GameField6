#pragma once
#include "UnitEvent.h"

// подписчик получает событие от самого юнита
class IObserver {
public:
    virtual ~IObserver() = default;
    virtual void onUnitEvent(const UnitEvent& event) = 0;
};
