#pragma once

#include "th06/scene.h"

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs the ending and the staff roll: the script shows text, pictures and
// backgrounds, changes the music, scrolls and fades, then the ending removes
// itself and notifies SCENE_EVENT_ENTER_SCORE.

#define ENDING_HALF_BYTES 0x20

// Holds an ending script of data/end*.end, CP932 text split into halves
// of 32 bytes that load as UTF-8. A half that does not convert is empty.
typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the half that starts at each byte of data,
    // where one can start, and nullptr elsewhere.
    char **halves;
    // Tells that each text line is one half, as the engine config's
    // ending_layout.whole_lines makes it.
    bool whole_lines;
} ENDING_SCRIPT;

// Runs the ending at calc priority 3 and draw priority 1. Reports failure
// when a file fails to load.
extern const SCENE_STRATEGY g_SceneEnding;

// Prepares a script over a copy of the size bytes of data, with whole
// lines or with halves of 32 bytes.
void Ending_LoadScript(
    const void *data, size_t size, bool whole_lines, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);

// Returns the UTF-8 text of the half that starts at offset, or nullptr
// where no half starts.
const char *Ending_GetScriptHalf(const ENDING_SCRIPT *script, size_t offset);
