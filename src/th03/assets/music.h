#pragma once

// Preloads the game's PMD songs and effect bank. Partial allocations stay
// with the allocator on failure, so an asset arena can release them together.

#include "core/vfs.h"
#include "pc98/pmd_data.h"

typedef enum {
    MUSIC_OP,
    MUSIC_SELECT,
    MUSIC_REIMU,
    MUSIC_MIMA,
    MUSIC_MARISA,
    MUSIC_ELLEN,
    MUSIC_KOTOHIME,
    MUSIC_KANA,
    MUSIC_RIKAKO,
    MUSIC_DECISIVE,
    MUSIC_CHIYURI,
    MUSIC_YUMEMI,
    MUSIC_DEMO1,
    MUSIC_DEMO2,
    MUSIC_DEMO3,
    MUSIC_DEMO4,
    MUSIC_DEMO5,
    MUSIC_ENDING,
    MUSIC_SCORE,
    MUSIC_WIN,
    MUSIC_COUNT,
} MUSIC_ID;

typedef struct {
    PMD_SONG *songs[MUSIC_COUNT];
    PMD_EFFECTS *effects;
} MUSIC_ASSETS;

RESULT MusicAssets_Load(
    VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);
