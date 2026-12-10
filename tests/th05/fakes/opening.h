#pragma once

// A fake OP for the program tests: OpeningAssets_Load,
// SelectAssets_Load, MusicRoomAssets_Load, HighScoresAssets_Load,
// GameplayAssets_Load, NameEntryAssets_Load, CutsceneAssets_Load,
// AllCastAssets_Load, VerdictAssets_Load and StaffRollAssets_Load leave
// the assets empty, and g_SceneOpening holds the program open until the
// host quits.

#include "th05/assets/loaders/all_cast.h"
#include "th05/assets/loaders/cutscene.h"
#include "th05/assets/loaders/dialogue.h"
#include "th05/assets/loaders/gameplay.h"
#include "th05/assets/loaders/high_scores.h"
#include "th05/assets/loaders/music_room.h"
#include "th05/assets/loaders/name_entry.h"
#include "th05/assets/loaders/opening.h"
#include "th05/assets/loaders/select.h"
#include "th05/assets/loaders/staff_roll.h"
#include "th05/assets/loaders/verdict.h"
