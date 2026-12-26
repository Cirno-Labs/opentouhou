#pragma once

#include "th08/scene.h"
#include "th08/session.h"

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs the ending and the staff roll of the end*.end scripts: text lines,
// pictures, backgrounds, music, scrolls and fades, then the score entry.

// Holds an ending script. A script is CP932 text.
typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the line that starts at each byte of data,
    // where a line can start, and nullptr elsewhere.
    char **lines;
} ENDING_SCRIPT;

// Runs the ending at calc priority 5 and draw priority 4. Reports failure
// when a file fails to load.
extern const SCENE_STRATEGY g_SceneEnding;

// By character (a SHOT_TYPE_ID), the scripts of the bad ending, of the
// good ending after stage 6A and of the good ending after stage 6B.
extern const char *const g_EndingBadPaths[SHOT_TYPE_COUNT];
extern const char *const g_EndingFinalAPaths[SHOT_TYPE_COUNT];
extern const char *const g_EndingFinalBPaths[SHOT_TYPE_COUNT];

// Prepares a script over a copy of the size bytes of data.
void Ending_LoadScript(const void *data, size_t size, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);

// Returns the UTF-8 text of the line that starts at offset, or nullptr
// where no line starts.
const char *Ending_GetScriptLine(const ENDING_SCRIPT *script, size_t offset);
