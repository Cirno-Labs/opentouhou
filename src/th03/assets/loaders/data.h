#pragma once

// Mounts the opening/MAINL and battle archives and loads PMD music.

#include "core/vfs.h"
#include "pc98/pmd/data.h"

#define DATA_OPENING_ARCHIVE "夢時空1.DAT"
#define DATA_BATTLE_ARCHIVE "夢時空2.DAT"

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
    MUSIC_GAME_OVER,
    MUSIC_COUNT,
} MUSIC_ID;

typedef struct {
    PMD_SONG *songs[MUSIC_COUNT];
    PMD_EFFECTS *effects;
} MUSIC_ASSETS;

// Mounts both archives only after both directories validate. The VFS
// keeps their readers; a failed mount leaves its namespace unchanged.
RESULT Data_MountArchives(VFS *files);

// Loads all songs and effects; partial allocations stay with the allocator.
RESULT Data_LoadMusic(
    VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);

// Resolves a script's resource name to a preloaded music ID.
RESULT Data_FindMusic(const char *path, MUSIC_ID *out);

// Returns a song's file name, such as "op.m".
const char *Data_GetMusicPath(MUSIC_ID id);
