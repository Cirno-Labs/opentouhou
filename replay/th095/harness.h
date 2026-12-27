#pragma once

#include "replay/harness/game.h"
#include "replay/th095/fields.h"

// Describes th095 to the harness: its button word and the state columns
// of fields.h.

#define TH095_COLUMN_ENUM(name, kind) TH095_COLUMN_##name,
enum { TH095_COLUMNS(TH095_COLUMN_ENUM) TH095_COLUMN_COUNT };
#undef TH095_COLUMN_ENUM

// Gives id "th095", version "1.02a", 60 frames per second and the 640 by
// 480 screen.
extern const HARNESS_GAME g_Th095Harness;
