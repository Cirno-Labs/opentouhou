#pragma once

#include "th08/scene.h"
#include "th08/session.h"

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs the ending and the staff roll of the end*.end scripts: text lines,
// pictures, backgrounds, music, scrolls and fades, then the score entry.

// Holds an ending script. A script is CP932 text. A line that starts with
// '@' is a command; its arguments are decimal numbers or paths, each ended
// by NUL bytes. Any other line is text, shown whole on one of the ending's
// fifteen rows.
//
// A jdiff for the script applies as thcrap's .end patcher applies it: a
// key "<n>", the 0-based number of the line that starts a block of text
// lines, gives the lines that replace the whole block. They keep their
// markup and translator notes, for Anm_RenderText to lay out.
typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the line that starts at each byte of data,
    // where a line can start, and nullptr elsewhere.
    char **lines;
} ENDING_SCRIPT;

// Runs the ending at calc priority 5 and draw priority 4. When the script
// ends, or runs past its last byte, the ending removes itself and notifies
// SCENE_EVENT_ENTER_SCORE.
//
// After a clear (run.game_cleared) it records the clear with
// Progress_MarkCleared and plays the good ending of the character: the
// one of Final A after stage 6A, of Final B after stage 6B. The skip
// button runs the script and the sprites up to nine times a calc once the
// character had the same clear before; a script that "@F" loads takes that
// from whether any shot had opened the Extra (after 6B) or cleared Final A
// (after 6A) before this clear. Without a clear it plays the bad ending,
// skippable as Progress_TakeEndingSkip says. Reports failure when a file
// fails to load.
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
// where no line starts. Lines start at the start of the script and after
// a line break or a NUL.
const char *Ending_GetScriptLine(const ENDING_SCRIPT *script, size_t offset);
