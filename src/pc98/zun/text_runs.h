#pragma once

#include "core/base/result.h"
#include "core/text/text_overlay.h"

#include <stddef.h>
#include <stdint.h>

// Follows the text runs of a ZUN script, so that its overlay
// (core/text/text_overlay) can replace them.

// A run is the glyphs between two commands that end one; the loader tells
// where runs end and keys each run. The glyphs of a replaced run are
// dropped, and the overlay text compiles in their place one UTF-8
// character at a time.
typedef struct {
    const TEXT_OVERLAY *overlay;
    int32_t ended; // the runs that ended so far
    bool in_run; // a run has begun and not ended
    bool replacing; // the overlay replaces the current run
} TEXT_RUNS;

// Compiles one character of overlay text, size bytes at character; a
// "\n" character is a line break.
typedef RESULT (*TEXT_RUN_COMPILE)(
    void *user, const char *character, size_t size);

// Starts following runs with overlay, which may be nullptr.
void TextRuns_Init(TEXT_RUNS *runs, const TEXT_OVERLAY *overlay);

// Tells whether the next glyph begins a run.
bool TextRuns_AtStart(const TEXT_RUNS *runs);

// Begins a run at its first glyph. When the overlay has key, the run is
// replaced, and its text compiles through compile, a call per character.
RESULT TextRuns_Begin(
    TEXT_RUNS *runs, const char *key, TEXT_RUN_COMPILE compile, void *user);

// Ends the current run, if one has begun.
void TextRuns_End(TEXT_RUNS *runs);
