#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/math/vec.h"

#include <stdint.h>

// Shows timed stage tips through text.anm and fades them near the player.
// Owns loaded tips, their saved copies and ten active text VMs.

// Counts the stages of a tip file, from 1, Extra being 7.
#define HINT_STAGE_COUNT 8
// Counts the texts on screen; a new one takes the place of the oldest.
#define HINT_TEXT_COUNT 10
// Bounds the tips of one Stage block.
#define HINT_STAGE_TIP_MAX 255
#define HINT_TEXT_SIZE (65 * 4 + 1)

typedef enum : int32_t {
    HINT_ALIGN_CENTER = 0,
    HINT_ALIGN_LEFT = 1,
    HINT_ALIGN_RIGHT = 2,
} HINT_ALIGN;

// Holds a tip.
typedef struct {
    VEC3 pos; // centered play coordinates
    char text[HINT_TEXT_SIZE]; // UTF-8, from at most 65 CP932 bytes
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

typedef struct {
    HINT_TIP *tips;
    int32_t count;
} HINT_STAGE;

typedef struct {
    HINT_STAGE stages[HINT_STAGE_COUNT];
    HINT_STAGE records[HINT_STAGE_COUNT];
} HINT;

extern const HINT *const g_Hint;

// Caches optional hint files outside ticks, preferring user files.
void Hint_Load(void);

// Releases cached files and pending writes after the final flush.
void Hint_Free(void);

// Parses cached files when hints are on and registers calc25 and draw51.
// Both callbacks start disabled until Hint_SetEnabled(true).
RESULT Hint_Register(void);

// Removes callbacks and texts; record mode queues the saved tips for writing.
void Hint_Remove(void);

// Enables or pauses both callbacks.
void Hint_SetEnabled(bool enabled);

// Publishes the stage, selected base and their actual ECL timeline frames.
void Hint_SetTimeline(
    int32_t stage, int32_t base, int32_t stage_frames, int32_t base_frames);

// Publishes the player's position in centered play coordinates.
void Hint_SetPlayerPosition(VEC3 pos);

// Ages the saved tips and adds a caution due sixty frames before this death.
void Hint_AddCaution(VEC3 pos);

// Flushes queued records to user files outside ticks, adding the timestamp.
RESULT Hint_Write(void);
