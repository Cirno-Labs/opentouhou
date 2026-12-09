#pragma once

// The data files without a format module of their own: the PF archive
// 東方靈異.伝, the MDRV songs and the effect bank ZIGOKU.MDE.

#include "core/vfs.h"
#include "pc98/mdrv/data.h"

// The songs, named by their files.
typedef enum {
    MUSIC_ST0,
    MUSIC_ST1,
    MUSIC_ST2,
    MUSIC_ST3,
    MUSIC_ST4,
    MUSIC_ST5,
    MUSIC_ST6,
    MUSIC_POSITIVE,
    MUSIC_LEGEND,
    MUSIC_KAMI,
    MUSIC_KAMI2,
    MUSIC_INIT,
    MUSIC_ALICE,
    MUSIC_TENSI,
    MUSIC_SYUGEN,
    MUSIC_REIMU,
    MUSIC_ZIPANGU,
    MUSIC_IRIS,
    MUSIC_SONG_COUNT,
} MUSIC_ID;

typedef struct {
    MDRV_MUSIC songs[MUSIC_SONG_COUNT];
} MUSIC_ASSETS;

// Opens the canonical UTF-8 archive name, with a literal CP932 fallback
// for POSIX data folders, and mounts it above loose files.
RESULT Data_MountArchive(VFS *files);

// Loads every song, ST0.MDT to IRIS.MDT, into the allocator.
RESULT Data_LoadMusic(
    VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);

// Loads the effect bank ZIGOKU.MDE into the allocator. Unlike th02's, fills
// MDRV_EFFECTS: th01's effects play on MDRV, not PMD.
RESULT Data_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, MDRV_EFFECTS *out);
