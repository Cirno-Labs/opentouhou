#pragma once

#include "th09/scene.h"

#include <stddef.h>
#include <stdint.h>

// Runs a character's ending and the staff roll of the end*.end scripts:
// text lines, pictures, backgrounds, music, scrolls and fades, then the
// title.

// Holds an ending script. A script is CP932 text. A line that starts with
// '@' is a command; its arguments are decimal numbers or paths, each ended
// by NUL bytes. Any other line is text, shown whole on one of the ending's
// fifteen rows. Text lines keep their markup and translator notes, for
// Anm_RenderText to lay out.
typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the line that starts at each byte of data,
    // where a line can start, and nullptr elsewhere.
    char **lines;
} ENDING_SCRIPT;

// Holds the number of characters with an ending: those that play the
// story, CHARACTER_REIMU to CHARACTER_EIKI.
#define ENDING_COUNT 14

// Runs the ending at calc priority 5 and draw priority 4. In the story
// and the Extra story it counts P1's clear on the difficulty played and
// opens the characters that the clears earn, then plays P1's character's
// script. The skip button always runs the script and the sprites up to
// nine times a calc. When the script ends, or runs past its last byte,
// the ending removes itself and notifies SCENE_EVENT_DONE. Reports
// failure when the script fails to load.
extern const SCENE_STRATEGY g_SceneEnding;

// By character, the script of its ending.
extern const char *const g_EndingPaths[ENDING_COUNT];

// Prepares a script over a copy of the size bytes of data.
void Ending_LoadScript(const void *data, size_t size, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);

// Returns the UTF-8 text of the line that starts at offset, or nullptr
// where no line starts. Lines start at the start of the script and after
// a line break or a NUL.
const char *Ending_GetScriptLine(const ENDING_SCRIPT *script, size_t offset);
