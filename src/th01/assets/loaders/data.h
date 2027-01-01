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
    MDRV_SONG songs[MUSIC_SONG_COUNT];
} MUSIC_ASSETS;

// Mounts the archive above loose files, falling back to its CP932 name.
RESULT Data_MountArchive(VFS *files);

// Loads every song, ST0.MDT to IRIS.MDT, into the allocator.
RESULT Data_LoadMusic(
    VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);

// Returns a song's file name, such as "ST0.MDT".
const char *Data_GetMusicPath(MUSIC_ID id);

// Loads ZIGOKU.MDE into the allocator; unlike th02's, it plays on MDRV.
RESULT Data_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, MDRV_EFFECTS *out);
