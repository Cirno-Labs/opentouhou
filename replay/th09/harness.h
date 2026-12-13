#pragma once

#include "replay/harness/game.h"
#include "replay/th09/fields.h"

// Describes th09 to the harness: the button word of both sides and the state
// columns of fields.h.

// Shifts P2's buttons into the high half of the button word; P1's take the
// low half.
#define TH09_P2_SHIFT 16

#define TH09_COLUMN_ENUM(name, kind) TH09_COLUMN_##name,
enum { TH09_COLUMNS(TH09_COLUMN_ENUM) TH09_COLUMN_COUNT };
#undef TH09_COLUMN_ENUM

// Gives id "th09", version "1.50a", 60 frames per second, the 640 by 480
// screen and shows_fps.
extern const HARNESS_GAME g_Th09Harness;
