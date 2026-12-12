#pragma once

#include <stdint.h>

// Opens test patches for th08: nmlgc/base_tsa with a notes region, and a
// translation patch, a/lang.

// Holds a file of a/lang/th08: its path under that directory and its
// content.
typedef struct {
    const char *path;
    const char *content;
} PATCH_SETUP_FILE;

// Writes the patches under directory/patches, with the count files of
// a/lang/th08, and opens them. Sets them as the patches of the mounted
// data, then starts the translations and the notes with the built-in
// fonts. Call after the data is mounted.
void PatchSetup_Start(
    const char *directory, const PATCH_SETUP_FILE *files, int32_t count);

// Stops the notes and the translations, and closes the patches. Call after
// the data is unmounted.
void PatchSetup_Stop(void);

// Returns whether a translator note shows in a tick.
bool PatchSetup_NoteShows(void);
