#pragma once

#include "th07/scene.h"

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs the ending and the staff roll: the script shows text lines, pictures and
// backgrounds, changes the music, scrolls and fades. When the script ends, the
// ending removes itself and notifies SCENE_EVENT_ENTER_SCORE. A script that
// runs past its last byte ends there, where the original reads on.
//
// Since a clear of the same shot and difficulty was recorded before, or
// after a script loaded with "@F" finds any clear of difficulty 0 to 3 by
// any shot, the skip button runs the script and the sprites up to five
// times a calc. The fade steps once a draw.
//
// Holds an ending script of data/end*.end. A script is CP932 text. A line
// that starts with '@' is a command; its arguments are decimal numbers or
// paths, each ended by NUL bytes. Any other line is text, shown whole on
// one of the ending's fifteen rows (the original has no half-splitting:
// it accumulates a whole line, then renders it in one call).
//
// A jdiff for the script applies as thcrap's .end patcher applies it: a
// key "<n>", the 0-based number of the line that starts a block of text
// lines, gives the lines that replace the whole block. They keep their
// markup and translator notes, for Anm_RenderText to lay out.
//
typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the line that starts at each byte of data,
    // where a line can start, and nullptr elsewhere.
    char **lines;
} ENDING_SCRIPT;

// Runs the ending at calc priority 4 and draw priority 1. Records the clear
// of the shot and difficulty and loads the staff sprites and the script:
// the bad ending of the character after a continue, else the good ending
// of the shot. Reports failure when a file fails to load.
extern const SCENE_STRATEGY g_SceneEnding;

// Prepares a script over a copy of the size bytes of data.
void Ending_LoadScript(const void *data, size_t size, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);

// Returns the UTF-8 text of the line that starts at offset, or nullptr
// where no line starts. Lines start at the start of the script and after
// a line break or a NUL.
const char *Ending_GetScriptLine(const ENDING_SCRIPT *script, size_t offset);
