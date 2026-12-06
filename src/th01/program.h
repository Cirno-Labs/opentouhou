#pragma once

// The program: init, assets and the tick around the scenes.

#include "shell/game.h"

// Raised on each reference VSync, before the frame runs; data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

// Describes the TH01 native game to shell/game.
extern const GAME_DESC g_GameDesc;
