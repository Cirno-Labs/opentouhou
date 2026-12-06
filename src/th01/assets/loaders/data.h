#pragma once

// The data files without a format module of their own: the PF archive
// 東方靈異.伝, the MDRV songs and the effect bank ZIGOKU.MDE.

#include "core/vfs.h"
#include "pc98/mdrv/data.h"

#define MUSIC_SONG_COUNT 18

typedef struct {
    MDRV_MUSIC songs[MUSIC_SONG_COUNT];
} MUSIC_ASSETS;

// Opens the canonical UTF-8 archive name, with a literal CP932 fallback
// for POSIX data folders, and mounts it above loose files.
RESULT Data_MountArchive(VFS *files);

// Loads every song, ST0.MDT to IRIS.MDT, into the allocator.
RESULT Data_LoadMusic(
    VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out);

// Loads the effect bank ZIGOKU.MDE into the allocator.
RESULT Data_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, MDRV_EFFECTS *out);
