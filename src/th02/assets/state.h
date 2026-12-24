#pragma once

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/ending.h"
#include "th02/assets/loaders/font_assets.h"
#include "th02/assets/loaders/gameplay.h"
#include "th02/assets/loaders/high_scores.h"
#include "th02/assets/loaders/music_room.h"
#include "th02/assets/loaders/options.h"
#include "th02/assets/loaders/select.h"
#include "th02/assets/loaders/sprite_assets.h"
#include "th02/assets/loaders/title.h"
#include "th02/session.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    TEXT_FONT font;
    BFNT logo;
    TITLE_ASSETS title;
    OPTIONS_ASSETS options;
    MUSIC_ROOM_ASSETS music_room;
    SELECT_ASSETS select;
    HIGH_SCORES_ASSETS scores;
    GAMEPLAY_ASSETS gameplay;
    MUSIC_ASSETS music;
    ENDING_ASSETS ending;
    DEMO_RECORD demos[3];
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
