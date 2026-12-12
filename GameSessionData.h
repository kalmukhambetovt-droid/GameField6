#pragma once
#include "GameTypes.h"
#include <array>
#include <vector>

enum class GameMode { Capture, Survival };
enum class GameResult { InProgress, Victory, Defeat, Draw, Abandoned };

struct ControlPoint {
    Position position;
    int owner = -1;
};

struct GameSessionData {
    GameMode mode;
    int playerCount;
    int currentPlayer = 0;
    int actionsLeft = 0;
    std::array<int, 2> scores{};
    std::vector<ControlPoint> points;
    int wave = 0;
    int waveUnitId = 0;
    int winner = -1;
    GameResult result = GameResult::InProgress;
};
