#pragma once

#include "th02/assets/loaders/scripts.h"
#include "th02/display/patterns.h"
#include "th02/input.h"
#include "th02/wait.h"

typedef struct {
    uint16_t keys;
    uint8_t box;
} DIALOGUE_RUNTIME;

typedef enum {
    DIALOGUE_FIRST_INPUT,
    DIALOGUE_REVEAL,
    DIALOGUE_REVEAL_FRAME,
    DIALOGUE_CONFIRM_INPUT,
    DIALOGUE_CONFIRM_FRAMES,
    DIALOGUE_FINISHED,
} DIALOGUE_PHASE;

typedef struct {
    const DIALOGUE_ASSETS *assets;
    FONTS_TRAM_TEXT continued_line;
    FONTS_TRAM_GLYPH continued_glyphs[36];
    uint8_t continued_box;
    bool show_continues;
} DIALOGUE_RENDER;

typedef struct {
    DIALOGUE_RUNTIME *runtime;
    const DIALOGUE_RENDER *render;
    WAIT wait;
    DIALOGUE_PHASE phase;
    int16_t face;
    uint16_t cursor;
    uint16_t iterations;
    uint8_t box;
} DIALOGUE;

typedef struct {
    const PATTERN_BANK *patterns;
    int16_t left;
    int16_t top;
    int16_t bottom;
    bool leave;
    bool pending;
    bool done;
    bool restore_disabled;
} DIALOGUE_SLIDE;

typedef struct {
    const PATTERN_BANK *patterns;
    void (*draw)(const PATTERN_BANK *patterns);
    WAIT wait;
    uint16_t radius;
    uint8_t fade;
    bool done;
} DIALOGUE_SUMMON;

typedef enum {
    DIALOGUE_SEQUENCE_ENTER,
    DIALOGUE_SEQUENCE_BOXES,
    DIALOGUE_SEQUENCE_LEAVE,
    DIALOGUE_SEQUENCE_DONE,
} DIALOGUE_SEQUENCE_PHASE;

typedef struct {
    const PATTERN_BANK *patterns;
    DIALOGUE_SLIDE slide;
    DIALOGUE_RENDER render;
    DIALOGUE box;
    DIALOGUE_RUNTIME *runtime;
    WAIT wait;
    const uint8_t *faces;
    uint8_t count;
    uint8_t index;
    uint8_t intro_faces[3];
    DIALOGUE_SEQUENCE_PHASE phase;
    bool leave;
    bool waiting;
    bool box_active;
} DIALOGUE_SEQUENCE;

// Starts the summon, clipping to (32,16)..(416,320). draw, called once the
// circle closes to show whatever the summon reveals, may be null.
void Dialogue_BeginSummon(
    DIALOGUE_SUMMON *summon, const PATTERN_BANK *patterns,
    void (*draw)(const PATTERN_BANK *patterns));

// Runs the summon, 150 one-frame then ten three-frame waits; returns true
// when done. A late counter sample does not catch up missed waits.
bool Dialogue_UpdateSummon(DIALOGUE_SUMMON *summon);

// Blanks the box's two text lines.
void Dialogue_Wipe(const DIALOGUE_SEQUENCE *sequence);

// Writes continues 1..99 into the box; single digits keep the tens field,
// as in retail.
void Dialogue_WriteContinues(
    DIALOGUE_RENDER *render, uint8_t box, const FONTS_TRAM_GLYPH digits[10],
    uint16_t continues);

// Starts a dialogue with a slide in, granting the pending score delta
// without clearing it; keep the caches and runtime alive until done.
void Dialogue_Begin(
    DIALOGUE_SEQUENCE *sequence, const PATTERN_BANK *patterns,
    const DIALOGUE_ASSETS *assets, const DIALOGUE_SCRIPTS *scripts,
    DIALOGUE_RUNTIME *runtime, uint8_t stage, bool post);

// Starts a part that slides in but not out.
void Dialogue_BeginPart(
    DIALOGUE_SEQUENCE *sequence, const PATTERN_BANK *patterns,
    const DIALOGUE_ASSETS *assets, DIALOGUE_RUNTIME *runtime,
    const uint8_t *faces, uint8_t count);

// Starts a part without sliding, score, palette or page changes.
void Dialogue_BeginBare(
    DIALOGUE_SEQUENCE *sequence, const PATTERN_BANK *patterns,
    const DIALOGUE_ASSETS *assets, DIALOGUE_RUNTIME *runtime,
    const uint8_t *faces, uint8_t count);

// Slides a completed part out; disabled tiles stay black until Update is
// done.
void Dialogue_SlideOut(DIALOGUE_SEQUENCE *sequence);

// Starts the next part after a completed one, keeping the box cursor, page
// and pending tile restoration.
void Dialogue_NextPart(
    DIALOGUE_SEQUENCE *sequence, const uint8_t *faces, uint8_t count);

// Starts the stage-2 or Extra introduction, ready for Continue.
void Dialogue_BeginIntro(
    DIALOGUE_SEQUENCE *sequence, const PATTERN_BANK *patterns,
    const DIALOGUE_ASSETS *assets, DIALOGUE_RUNTIME *runtime, uint8_t stage);

// Continues the introduction, keeping its box cursor, front page and
// pending tile restoration.
void Dialogue_Continue(
    DIALOGUE_SEQUENCE *sequence, const DIALOGUE_SCRIPTS *scripts,
    uint8_t stage);

// Runs one dialogue frame; returns true when done. Held input can reveal a
// whole box in one call, but confirming takes counted release/press frames.
bool Dialogue_Update(DIALOGUE_SEQUENCE *sequence, const INPUT_SAMPLE *input);
