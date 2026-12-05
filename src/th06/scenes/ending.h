#pragma once

#include "th06/scene.h"

#include "core/base/result.h"

#include <stddef.h>
#include <stdint.h>

// Runs the ending and the staff roll: the script shows text lines, pictures and
// backgrounds, changes the music, scrolls and fades. When the script ends, the
// ending removes itself and notifies SCENE_EVENT_ENTER_SCORE. A script that
// runs past its last byte ends there, where the original reads on.
//
// Since a clear of the same shot and difficulty was recorded before, or
// after a script loaded with "@F" finds any clear, the skip button runs the
// script and the sprites up to five times a calc. The fade steps once a
// draw.
//
// Holds an ending script of data/end*.end. A script is CP932 text. A line
// that starts with '@' is a command; its arguments are decimal numbers or
// paths, each ended by NUL bytes. Any other line is text, which shows two
// bytes at a time in halves of 32 bytes, two halves to a screen line. The
// original splits by bytes, so the script splits the CP932 bytes and
// converts each half that can start in the script to UTF-8 when it loads.
// A half that does not convert is empty.
//
// A script that a patch replaces or has a jdiff for shows each text line
// whole, as thcrap's base_tsa patch makes the original do: the line is one
// half, from its start to its NUL or line break, and text that is valid
// UTF-8 loads as UTF-8. The jdiff applies as thcrap's .end patcher applies
// it: a key "<n>", the 0-based number of the line that starts a block of
// text lines, gives the lines that replace the whole block. They keep
// their markup and translator notes, for Anm_RenderText to lay out.
//
#define ENDING_HALF_BYTES 0x20

typedef struct {
    uint8_t *data;
    size_t size;
    // Holds the UTF-8 text of the half that starts at each byte of data,
    // where one can start, and nullptr elsewhere.
    char **halves;
    // Tells that each text line is one half, as the patches make it.
    bool whole_lines;
} ENDING_SCRIPT;

// Runs the ending at calc priority 3 and draw priority 1. Records the
// clear of the shot and difficulty and loads the staff sprites and the
// script: the bad ending of the character after Easy or a continue, else the
// good ending of the shot. Reports failure when a file fails to load.
extern const SCENE_STRATEGY g_SceneEnding;

// Prepares a script over a copy of the size bytes of data, with whole
// lines or with halves of 32 bytes.
void Ending_LoadScript(
    const void *data, size_t size, bool whole_lines, ENDING_SCRIPT *out);

// Releases a script and leaves it empty.
void Ending_FreeScript(ENDING_SCRIPT *script);

// Returns the UTF-8 text of the half that starts at offset, or nullptr
// where no half starts. Halves start at the start of the script, after a
// line break or a NUL, and after a full half. With whole lines, a half
// starts only at the start of a text line.
const char *Ending_GetScriptHalf(const ENDING_SCRIPT *script, size_t offset);
