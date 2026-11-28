#pragma once

// The music files: the fifteen PMD songs, loaded once and played by
// their number, and the effect bank huuma.efc.

#include "core/base/types.h"
#include "core/vfs.h"
#include "pc98/pmd_data.h"

typedef enum {
    MUSIC_STAGE0,
    MUSIC_STAGE1,
    MUSIC_STAGE2,
    MUSIC_STAGE3,
    MUSIC_STAGE4,
    MUSIC_STAGE5,
    MUSIC_BOSS1,
    MUSIC_BOSS2,
    MUSIC_BOSS3,
    MUSIC_BOSS4,
    MUSIC_BOSS5,
    MUSIC_MIMA,
    MUSIC_OP,
    MUSIC_END1,
    MUSIC_ENDING,
    MUSIC_SONG_COUNT,
} MUSIC_ID;

typedef struct {
    PMD_SONG *songs[MUSIC_SONG_COUNT];
} MUSIC_ASSETS;

// Returns the PMD filename of id, or nullptr.
const char *Music_Path(MUSIC_ID id);

// Loads every song into the allocator, which keeps partial loads.
RESULT Music_Load(VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);

// Loads the effect bank huuma.efc into the allocator.
RESULT Music_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, PMD_EFFECTS **out);
