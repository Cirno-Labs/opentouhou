#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/math/vec.h"

#include <stdint.h>

// Shows the stage tips of the hint files, with the options' hints on:
// each waits its delay, then shows as text.anm's text, faded around the
// player. A death's caution goes to hint_auto.txt's record, never shown.

// Counts the stages of a tip file, from 1, Extra being 7.
#define HINT_STAGE_COUNT 8
// Counts the texts on screen; a new one takes the place of the oldest.
#define HINT_TEXT_COUNT 10
// Bounds the tips of one Stage block.
#define HINT_STAGE_TIP_MAX 255
#define HINT_TEXT_SIZE 65

typedef enum : int32_t {
    HINT_ALIGN_CENTER = 0,
    HINT_ALIGN_LEFT = 1,
    HINT_ALIGN_RIGHT = 2,
} HINT_ALIGN;

// Holds a tip. Its delay counts down while its base is 0 (start) or the
// one Hint_SetBase set.
typedef struct {
    VEC3 pos; // on the screen
    char text[HINT_TEXT_SIZE];
    int32_t delay; // the file's Count
    HINT_ALIGN align;
    int32_t base; // a number of the file's Base names
    int32_t time; // the text script's variable 10000, 300 unless set
    float scale; // from -4 to 4
    float width; // 7.5 pixels a byte, scaled
    uint32_t color; // 0xAARRGGBB, white unless set
    // The file's Remain: each death in the tip's stage takes one from its
    // copy in the record, down to 0; -1 unless set.
    int32_t remain;
} HINT_TIP;

// Adds the tips of a tip file to the stages', as the original reads it:
// lines of "Key: value", # comments, a Version of 0.0 (any other drops
// every tip read so far and ends the file), Stage blocks of Tips ... End
// entries. A stage outside 1 to 7 or past 255 tips skips its tips.
// With record set, as for hint_auto.txt, each tip is also copied to the
// record.
void Hint_ReadTips(READER *reader, bool record);

// Returns the tips of stage, from 1, that have not shown, and their count
// in *count.
const HINT_TIP *Hint_GetTips(int32_t stage, int32_t *count);

// Returns the record of stage, from 1: the tips read from hint_auto.txt
// and the cautions added since, and their count in *count.
const HINT_TIP *Hint_GetRecords(int32_t stage, int32_t *count);

// Clears the tips and the texts.
void Hint_Reset(void);

// Reads the tip files hint/hint_auto.txt and hint/hint_user.txt when the
// hints are on, a missing file holding no tips, and adds the update
// element at calc priority 25.
RESULT Hint_Register(void);

// Removes the element and the texts, and frees the tips.
void Hint_Remove(void);

// Sets the base whose tips count down, besides those of start: the part
// of the stage that runs. A new base counts its frames from 0.
void Hint_SetBase(int32_t base);

// Counts a frame of the stage and of its base.
void Hint_CountFrame(void);

// Counts the stage's frames and its base's from 0, as a stage starts.
void Hint_ResetFrames(void);

// Takes one from the Remain of each tip in the record of the session's
// stage that has some left, and adds a "Caution!" tip to the record at
// pos: red for 90 frames, due 60 frames before the frame of the stage, or
// of its base outside start, that is counted now, at least 1, and kept
// for 30 deaths.
void Hint_AddCaution(VEC3 pos);

// Counts down the tips of the session's stage, shows those due and fades
// each text to a quarter where the player stands behind it, back to full
// over 32 pixels around it.
void Hint_Update(void);
