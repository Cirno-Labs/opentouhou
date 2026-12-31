#pragma once

#include "th11/scene_strategy.h"

#include <stdint.h>

// Runs the ending of the e*.msg scripts and, after a good one, the staff
// roll of staff.msg: pictures and text lines, with music and fades.

// Names the opcodes of the ending scripts.
typedef enum : uint8_t {
    // Ends the script.
    ENDING_OP_END = 0,
    // Does nothing: the original's switch skips opcodes 1 and 2.
    ENDING_OP_NOP_1 = 1,
    ENDING_OP_NOP_2 = 2,
    // Writes text to the next of the five lines.
    ENDING_OP_TEXT = 3,
    // Hides the five lines.
    ENDING_OP_CLEAR_TEXT = 4,
    // Waits for a button or args[0] frames.
    // A negative args[0] waits for a button alone.
    ENDING_OP_WAIT = 5,
    // Waits for a button or args[0] frames, then starts a new page.
    // A negative args[0] starts the page at once.
    ENDING_OP_WAIT_PAGE = 6,
    // Loads the ANM file of text into slot args[0] of the ending's four.
    ENDING_OP_LOAD_ANM = 7,
    // Starts script args[2] of slot args[1] on sprite args[0].
    ENDING_OP_SPRITE = 8,
    // Sets the text color, a COLORREF with red in the low byte.
    ENDING_OP_TEXT_COLOR = 9,
    // Plays the music file of text.
    ENDING_OP_MUSIC = 10,
    // Fades out the music.
    // After it, holding the skip button no longer jumps ahead.
    ENDING_OP_FADE_OUT_MUSIC = 11,
    // Goes on with the script file of text, the staff roll.
    ENDING_OP_NEXT_SCRIPT = 12,
    // Fades in over args[0] frames.
    ENDING_OP_FADE_IN = 13,
    // Fades out over args[0] frames.
    ENDING_OP_FADE_OUT = 14,
    // Starts a sprite as ENDING_OP_SPRITE does, on Normal only.
    ENDING_OP_SPRITE_NORMAL = 15,
    // Starts a sprite as ENDING_OP_SPRITE does, on Hard only.
    ENDING_OP_SPRITE_HARD = 16,
    // Starts a sprite as ENDING_OP_SPRITE does, on Lunatic only.
    ENDING_OP_SPRITE_LUNATIC = 17,
    ENDING_OP_COUNT = 18,
} ENDING_OP;

// Runs the ending of g_Session's run at calc priority 28 and marks it
// seen with Progress_MarkEnding. Reports failure when the script or the
// text animations do not load.
extern const SCENE_STRATEGY g_SceneEnding;
