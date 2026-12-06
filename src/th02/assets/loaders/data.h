#pragma once

// The data files without a format module of their own: the PF archive
// 東方封魔.録, the demos demo1.rec to demo3.rec, the PMD songs and huuma.efc.

#include "core/base/types.h"
#include "core/vfs.h"
#include "pc98/pmd/data.h"

#define DATA_ARCHIVE "東方封魔.録"

#define DEMO_INPUT_COUNT 7000

typedef struct {
    uint16_t keys[DEMO_INPUT_COUNT];
} DEMO_RECORD;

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

// Mounts the archive over files, so that its files open like loose ones.
RESULT Data_MountArchive(VFS *files);

// Loads the three demos of 7000 input words each.
RESULT Data_LoadDemos(VFS *files, DEMO_RECORD out[3]);

// Loads every song into the allocator, which keeps partial loads.
RESULT Data_LoadMusic(
    VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);

// Loads the effect bank huuma.efc into the allocator.
RESULT Data_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, PMD_EFFECTS **out);
