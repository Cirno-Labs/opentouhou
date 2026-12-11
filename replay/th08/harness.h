#pragma once

#include "replay/harness/game.h"
#include "replay/th08/fields.h"

// Describes th08 to the harness: its button word and the state columns
// of fields.h.

#define TH08_COLUMN_ENUM(name, kind) TH08_COLUMN_##name,
enum { TH08_COLUMNS(TH08_COLUMN_ENUM) TH08_COLUMN_COUNT };
#undef TH08_COLUMN_ENUM

// Gives id "th08", version "1.00d", 60 frames per second, the 640 by 480
// screen and shows_fps.
extern const HARNESS_GAME g_Th08Harness;
