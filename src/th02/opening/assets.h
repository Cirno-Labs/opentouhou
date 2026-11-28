#pragma once

#include "th02/assets/fonts.h"
#include "th02/screens/music_room.h"
#include "th02/screens/options.h"
#include "th02/screens/scores.h"
#include "th02/screens/shot_select.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

typedef struct {
    BFNT logo;
    GAIJI gaiji;
    TITLE_ASSETS title;
    OPTIONS_MENU_TEXT reduction[3];
    HIGH_SCORE_VIEW_ASSETS scores;
    MUSIC_ROOM_ASSETS music;
    SHOT_SELECT_ASSETS shots;
} OPENING_ASSETS;

// Loads the opening into an allocator group that outlives every scene;
// failure leaves cleanup to the group.
RESULT OpeningAssets_Load(
    VFS *files, TEXT_FONT *font, const ALLOCATOR *allocator,
    OPENING_ASSETS *assets);
