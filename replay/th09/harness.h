#pragma once

#include "replay/harness/game.h"
#include "replay/th09/fields.h"

// Describes th09 to the harness: P1's button word and the state columns
// of fields.h.

#define TH09_COLUMN_ENUM(name, kind) TH09_COLUMN_##name,
enum { TH09_COLUMNS(TH09_COLUMN_ENUM) TH09_COLUMN_COUNT };
#undef TH09_COLUMN_ENUM

// Gives id "th09", version "1.50a", 60 frames per second, the 640 by 480
// screen and shows_fps.
extern const HARNESS_GAME g_Th09Harness;
