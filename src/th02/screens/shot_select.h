#pragma once

// The shot type selection before a run.

#include "th02/assets/fonts.h"
#include "th02/display/draw.h"
#include "th02/input.h"
#include "th02/screens/title.h"
#include "th02/session.h"

typedef struct {
    TITLE_IMAGE background;
    TITLE_FLASH_IMAGE portraits[3];
    FONTS_TEXT descriptions[3][3];
    FONTS_TEXT choose;
    FONTS_TEXT extra_note[2];
    FONTS_TEXT cleared;
} SHOT_SELECT_ASSETS;

typedef enum {
    SHOT_SELECT_INPUT,
    SHOT_SELECT_FRAME,
    SHOT_SELECT_FADE_OUT,
    SHOT_SELECT_COMPLETE,
} SHOT_SELECT_WAIT;

typedef struct {
    SHOT_SELECT_WAIT wait;
    uint8_t release_images;
} SHOT_SELECT_EVENTS;

// Loads tselect.pi, the three portraits and the texts.
RESULT ShotSelect_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    SHOT_SELECT_ASSETS *assets);

void ShotSelect_Init(void);

// Draws the shot selection with the mode's clear flags and starts the
// black-in fade.
void ShotSelect_Begin(
    SESSION *session, const SHOT_SELECT_ASSETS *assets, const bool cleared[3]);

// Starts input on the middle choice after the black-in fade.
void ShotSelect_BeginInput(void);

// Runs one frame for keys; releases the portraits before the black-out
// fade.
SHOT_SELECT_EVENTS ShotSelect_Update(uint16_t keys);

void ShotSelect_BeginFadeOut(void);
bool ShotSelect_FadeVSync(void);
