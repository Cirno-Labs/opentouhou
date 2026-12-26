#pragma once

#include "th07/scene.h"

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs the ending and the staff roll: the script shows text, pictures and
// backgrounds, changes the music, scrolls and fades, then the ending removes
// itself and notifies SCENE_EVENT_ENTER_SCORE.

// Holds an ending script of data/end*.end. A script is CP932 text.
typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the line that starts at each byte of data,
    // where a line can start, and nullptr elsewhere.
    char **lines;
} ENDING_SCRIPT;

// Runs the ending at calc priority 4 and draw priority 1. Reports failure
// when a file fails to load.
extern const SCENE_STRATEGY g_SceneEnding;

// Prepares a script over a copy of the size bytes of data. A script that
// runs past its last byte ends there, where the original reads on.
void Ending_LoadScript(const void *data, size_t size, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);

// Returns the UTF-8 text of the line that starts at offset, or nullptr
// where no line starts.
const char *Ending_GetScriptLine(const ENDING_SCRIPT *script, size_t offset);
