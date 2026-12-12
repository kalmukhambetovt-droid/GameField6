#pragma once
#include <chrono>
#include <string>

enum class EventType {
    Created,
    Damaged,
    Destroyed,
    ResourceCollected
};

struct UnitEvent {
    EventType type;
    int unitId;
    int damage; 
    std::chrono::system_clock::time_point timestamp;
    std::string unitType;
    int resourceAmount = 0;
};

inline const char* eventTypeToString(EventType type) {
    switch (type) {
    case EventType::Created:          return "Created";
    case EventType::Damaged:          return "Damaged";
    case EventType::Destroyed:        return "Destroyed";
    case EventType::ResourceCollected:return "ResourceCollected";
    default:                          return "Unknown";
    }
}
