#pragma once

#include "replay/harness/game.h"
#include "replay/th10/fields.h"

// Describes th10 to the harness: its button word and the state columns
// of fields.h.

#define TH10_COLUMN_ENUM(name, kind) TH10_COLUMN_##name,
enum { TH10_COLUMNS(TH10_COLUMN_ENUM) TH10_COLUMN_COUNT };
#undef TH10_COLUMN_ENUM

// Gives id "th10", version "1.00a", 60 frames per second and the 640 by
// 480 screen.
extern const HARNESS_GAME g_Th10Harness;
