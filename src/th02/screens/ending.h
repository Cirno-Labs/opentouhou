#pragma once

// The game-clear ending: story scene, credits and verdict, run in
// sequence.

#include "th02/assets/pictures.h"
#include "th02/assets/scripts.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/patterns.h"
#include "th02/display/text.h"
#include "th02/input.h"
#include "th02/session.h"

#include "core/gfx/types.h"
#include "core/vfs.h"

#define ENDING_REVEAL_STEPS 3

typedef struct {
    uint16_t rows[ENDING_REVEAL_STEPS][16];
} ENDING_REVEAL_MASKS;

typedef enum {
    ENDING_STORY_BAD,
    ENDING_STORY_GOOD,
    ENDING_STORY_COUNT,
} ENDING_STORY;

typedef struct {
    ENDING_IMAGES images;
    PATTERN_BANK title;
    GFX_COLOR title_palette[16];
    GAIJI gaiji;
    ENDING_LABELS labels;
    ENDING_REVEAL_MASKS masks;
    ENDING_TEXT_SCRIPT story[ENDING_STORY_COUNT];
    ENDING_TEXT_SCRIPT verdict[ENDING_STORY_COUNT];
} ENDING_ASSETS;

typedef enum {
    ENDING_TEXT_INPUT,
    ENDING_TEXT_DELAY,
    ENDING_TEXT_DONE,
} ENDING_TEXT_WAIT;

typedef struct {
    ENDING_TEXT_WAIT wait;
    uint16_t frames;
} ENDING_TEXT_EVENT;

typedef enum {
    ENDING_TEXT_BEGIN,
    ENDING_TEXT_REVEAL,
    ENDING_TEXT_REVEAL_WAIT,
    ENDING_TEXT_HOLD,
    ENDING_TEXT_HOLD_WAIT,
    ENDING_TEXT_FINISHED,
} ENDING_TEXT_PHASE;

typedef struct {
    const DRAW_TEXT *line;
    int16_t left;
    int16_t top;
    uint16_t length;
    uint16_t cursor;
    uint16_t frames_per_pair;
    uint16_t style;
    uint16_t keys;
    uint8_t holds;
    bool fast_forward;
    ENDING_TEXT_PHASE phase;
} ENDING_TEXT;

typedef struct {
    int16_t radii[5];
    uint8_t angles[5];
    uint8_t speed;
    uint8_t step;
} ENDING_ROTATION;

typedef enum {
    ENDING_CREDIT_PROGRAM,
    ENDING_CREDIT_GRAPHICS,
    ENDING_CREDIT_MUSIC,
    ENDING_CREDIT_TESTERS,
} ENDING_CREDIT;

typedef struct {
    const ENDING_REVEAL_MASKS *masks;
    int16_t left;
    int16_t top;
    uint16_t columns;
    uint8_t step;
} ENDING_REVEAL;

typedef enum {
    STORY_MUSIC_INTRO,
    STORY_MUSIC_CREDITS,
} STORY_MUSIC;

// Requests a song; a null callback requests nothing.
typedef void (*STORY_AUDIO)(void *context, STORY_MUSIC song);

// Draws an image, ignoring its file position, color key and X clipping.
// Requires disabled charging.
void Ending_DrawImage(const ENDING_IMAGES *images, ENDING_IMAGE image);

// Shows the image's palette at the live tone.
void Ending_ApplyImagePalette(const ENDING_IMAGES *images, ENDING_IMAGE image);

// Recolors with Pictures_ReadPalette's partial reads and nibble expansion.
void Ending_RecolorImage(const ENDING_IMAGES *images, ENDING_COLOR color);

// Clears the text line at X=144..495, Y=332..347, ignoring clipping.
void Ending_ClearText(void);

// Draws the first bytes of line; bytes must end on a character or past
// the terminator.
void Ending_PutText(
    const DRAW_TEXT *line, uint16_t bytes, int16_t left, int16_t top,
    uint16_t style);

// Starts typing line out; length is even, <=78 and splits into whole
// characters at every two bytes. Keep line alive until done.
void Ending_BeginText(
    ENDING_TEXT *text, const DRAW_TEXT *line, int16_t left, int16_t top,
    uint16_t length, uint16_t frames_per_pair, uint16_t style,
    bool fast_forward);

// Runs one typing step, returning INPUT before it samples input. Keeps
// retail's counter resets on zero frames and fast-forward delays; only
// fast_forward clears the line at the end.
ENDING_TEXT_EVENT Ending_StepText(ENDING_TEXT *text, const TH02_INPUT *sample);

// Starts a rotation at a byte speed in either direction, drawing nothing.
void Ending_BeginRotation(
    ENDING_ROTATION *rotation, uint8_t speed, uint8_t angle);

// Runs the rotation over 20 frames; returns true when done. White RMW
// charging stays on until then.
bool Ending_StepRotation(ENDING_ROTATION *rotation);

// Draws image on page one, first showing its palette when asked.
void Ending_DrawStage(
    const ENDING_IMAGES *images, ENDING_IMAGE image, bool apply_palette);

// Copies rows of a picture quarter to an on-screen X divisible by 16, without
// clipping; source_top + rows <= 200.
void Ending_CopyQuarter(
    int16_t left, int16_t top, uint8_t quarter, int16_t source_top,
    int16_t rows);

// Draws a credits screen; as in retail, the last two lines fall below the
// cleared rectangle.
void Ending_DrawCredits(const ENDING_LABELS *labels, ENDING_CREDIT section);

// Draws one verdict row; requires normal rank, up to three continues,
// starting lives 0..4 and bombs 0..5. Skill 77 has its own title.
void Ending_DrawVerdictRow(
    const ENDING_LABELS *labels, const ENDING_TEXT_SCRIPT *titles,
    const GAIJI *gaiji, const TH02_SESSION *session, uint8_t row,
    uint16_t style);

// Loads the three reveal masks, bit 15 leftmost.
RESULT Ending_LoadRevealMasks(VFS *files, ENDING_REVEAL_MASKS *out);

// Starts revealing an on-screen row at X divisible by eight; even an empty
// row takes three ten-frame waits.
void Ending_BeginReveal(
    ENDING_REVEAL *reveal, const ENDING_REVEAL_MASKS *masks, int16_t left,
    int16_t top, uint16_t columns);

// Reveals the next part of the row from page one, without clipping;
// returns true when done.
bool Ending_StepReveal(ENDING_REVEAL *reveal);

void Ending_InitCredits(void);

// Starts the credits; requires opaque 16x32 titles in slots 0..54.
void Ending_BeginCredits(const ENDING_ASSETS *assets);

// Runs the credits paced by music measures, or 100 frames per gate
// without music; returns true when done.
bool Ending_UpdateCredits(
    const TH02_INPUT *input, bool music_active, uint16_t measure);

void Ending_InitStory(void);

// Starts the story for the current shot type, the good one only without
// continues. Requires page zero, charging off and full-screen clipping.
void Ending_BeginStory(
    const ENDING_ASSETS *assets, const TH02_SESSION *session, STORY_AUDIO music,
    void *music_context);

// Runs the story; returns true when done. The measure-five gate waits for
// the music, or 100 frames without it.
bool Ending_UpdateStory(
    const TH02_INPUT *input, bool music_active, uint16_t measure);

void Ending_InitVerdict(void);

// Starts the verdict, changing no counter, page or palette until Update.
// Requires charging off; keep session and assets alive until done.
void Ending_BeginVerdict(
    const ENDING_ASSETS *assets, const TH02_SESSION *session,
    ENDING_STORY route, uint16_t style);

// Runs the verdict; returns true when done. Frame delays clear count1,
// while fades keep the counters.
bool Ending_UpdateVerdict(const TH02_INPUT *input);

void Ending_Init(void);

// Starts the ending at stage 127; it unlocks Extra after a clear without
// continues, and the Extra ending needs all normal clears.
void Ending_Begin(
    const ENDING_ASSETS *assets, const TH02_SESSION *session, STORY_AUDIO music,
    void *music_context, bool extra_unlocked);

// Runs the ending, paced by music progression or counted waits; returns
// true when done.
bool Ending_Update(
    const TH02_INPUT *input, bool music_active, uint16_t measure);

// Loads the ending into the allocator group, which must outlive every
// scene; discard the group on failure.
RESULT Ending_Load(
    VFS *files, const DRAW_TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);
