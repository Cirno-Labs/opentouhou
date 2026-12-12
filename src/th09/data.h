#pragma once

#include "core/archive/format.h"
#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/json/types.h"
#include "core/patch/stack.h"

// Mounts th09's data files into Host_GetFiles: th09.dat above the data
// directory and the files of thcrap patches above them. Callers open files
// with Vfs_Open on Host_GetFiles, VFS_STREAM for thbgm.dat.

// Describes th09 to thcrap patches: build v1.50a, the layout that keeps
// the archive's directories, and these kinds of files. ECL, STD and SHT
// files and whole MSG files change what happens in play. Of the ANM files,
// only those of the menus, the screens and the text rows are taken from
// patches: front, text, and title*, result*, music* and staff*. Every
// other file replaces the game's file.
extern const PATCH_GAME g_PatchGame;

// Describes th09.dat: PBGZ with th09's keys for its encrypted entries.
extern const ARCHIVE_FORMAT g_DataFormat;

#define DATA_ARCHIVE_COUNT 2

// Names the files that the data directory must hold, as g_GameDesc's
// data_files: th09.dat and thbgm.dat.
extern const char *const g_DataArchives[DATA_ARCHIVE_COUNT];

// Mounts th09.dat of Host_GetFiles into it at priority 11. An archive that
// is missing, or that has no th09_0150a.ver, is a failure: the original
// refuses to start without the version file of 1.50a. So is a thbgm.dat
// that is not th09's, which the original refuses as well, or that is
// missing: the original then plays MIDI, which is not ported.
RESULT Data_Mount(void);

// Mounts the files of patches into Host_GetFiles above the archive, so
// that a file of a patch replaces the archived file of the same name. The
// stack must stay open while Host_GetFiles holds it. A nullptr stack
// mounts nothing.
void Data_SetPatches(const PATCH_STACK *patches);

// Returns the merged jdiff of path from the patches, from allocator, or
// nullptr when no patch has one.
JSON_VALUE *Data_LoadDiff(const char *path, const ALLOCATOR *allocator);

// Returns whether a patch replaces path or has a jdiff for it.
bool Data_IsPatched(const char *path);

// Visits the image replacements of path in patch order, as
// Patch_VisitFiles does for the patches of Data_SetPatches. The reader
// stays open only during the visit. Reports the first read or visit
// failure.
RESULT Data_VisitPatches(
    const char *path, RESULT (*visit)(void *user, READER *reader), void *user);
