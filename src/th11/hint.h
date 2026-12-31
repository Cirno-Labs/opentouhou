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
// Bounds a tip's text in bytes: the file's 65 CP932 bytes, decoded to
// UTF-8 at up to 4 bytes each, and the terminator.
#define HINT_TEXT_SIZE (65 * 4 + 1)

typedef enum : int32_t {
    HINT_ALIGN_CENTER = 0,
    HINT_ALIGN_LEFT = 1,
    HINT_ALIGN_RIGHT = 2,
} HINT_ALIGN;

// Holds a tip.
typedef struct {
    VEC3 pos; // centered play coordinates
    char text[HINT_TEXT_SIZE]; // UTF-8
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

// Holds the tips of a stage.
typedef struct {
    HINT_TIP *tips;
    int32_t count;
} HINT_STAGE;

typedef struct {
    // Holds the tips of each stage, from 1, that have not shown.
    HINT_STAGE stages[HINT_STAGE_COUNT];
    // Holds the record of each stage: the tips read from hint_auto.txt and
    // the cautions added since.
    HINT_STAGE records[HINT_STAGE_COUNT];
} HINT;

extern const HINT *const g_Hint;

// Reads the tip files hint/hint_auto.txt and hint/hint_user.txt into
// memory, each from the user's files if there and else the game's. A
// missing file holds no tips. Runs outside a tick.
void Hint_Load(void);

// Frees what Hint_Load read and any record Hint_Write has not written.
void Hint_Free(void);

// Reads the tips of the files Hint_Load read when the hints are on, and
// adds the update element at calc priority 25 and the draw element at 51.
// Both stay off until Hint_SetEnabled turns them on.
RESULT Hint_Register(void);

// Removes the elements and the texts, and frees the tips. In record mode,
// queues the record for Hint_Write first.
void Hint_Remove(void);

// Turns the update and draw elements on or off.
void Hint_SetEnabled(bool enabled);

// Sets the stage, the base that runs and the frames each has counted, as
// the stage script counts them.
void Hint_SetTimeline(
    int32_t stage, int32_t base, int32_t stage_frames, int32_t base_frames);

// Sets the player's position, in centered play coordinates, that the texts
// fade around.
void Hint_SetPlayerPosition(VEC3 pos);

// Takes one from the Remain of each tip in the record of the stage that
// has some left, and adds a red "Caution!" tip to the record at pos, due
// 60 frames before the frame counted now.
void Hint_AddCaution(VEC3 pos);

// Writes a queued record to hint/hint_auto.txt in the user's files, under
// a timestamped header. Runs outside a tick.
RESULT Hint_Write(void);
