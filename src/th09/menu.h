#pragma once

#include "th09/anm.h"
#include "th09/side.h"
#include "th09/strings.h"

#include <stdint.h>

// Holds the title menu that the title, the selects and the options share:
// the sprites of title01.anm, the help line, and the cursor and the way
// back that the title and the scene pushed over it hand to each other.

// Counts the menu's sprites.
#define MENU_SPRITE_COUNT 0xdf

// Counts the help sprites, one per help text.
#define MENU_HELP_COUNT 0xe

// Numbers title01.anm's sprites and scripts from this one on, and
// resulttext.anm's from the other.
#define MENU_FIRST_SPRITE 0x800
#define MENU_FIRST_RESULT_TEXT_SPRITE 0x500

// Names where the title goes as the scene pushed over it pops: nowhere yet,
// to the title menu from the next calc or from this one, or out of the
// title.
typedef enum {
    MENU_RETURN_NONE,
    MENU_RETURN_MENU,
    MENU_RETURN_MENU_NOW,
    MENU_RETURN_LEAVE,
} MENU_RETURN;

typedef struct {
    ANM_VM sprites[MENU_SPRITE_COUNT];
    bool sprites_started;
    ANM_VM help_sprites[MENU_HELP_COUNT];
    int32_t help; // the help sprite shown, or -1 for none
    // The title menu's entry: where the scene pushed over the title starts,
    // and where the title goes on as that scene pops.
    int32_t cursor;
    MENU_RETURN return_to;
} MENU;

extern const MENU *const g_Menu;

// Clears the sprites, the help, the cursor and the way back, as the title
// begins.
void Menu_Clear(void);

// Returns the sprite at index.
ANM_VM *Menu_GetSprite(int32_t index);

// Sends interrupt to every sprite.
void Menu_Interrupt(int16_t interrupt);

// Starts the sprites' scripts, once after Menu_Clear.
void Menu_StartSprites(void);

// Steps the sprites once, without the help sprite.
void Menu_StepSprites(void);

// Moves cursor through count entries by the repeated up and down of the
// shared input, wrapping, and returns -1 when it moved up, 1 when down,
// else 0.
int32_t Menu_MoveCursor(int32_t *cursor, int32_t count);

// Moves cursor through count entries by the repeated left and right of the
// shared input, wrapping, and returns -1 when it moved left, 1 when right,
// else 0.
int32_t Menu_MoveCursorLR(int32_t *cursor, int32_t count);

// Moves cursor through count entries by the repeated left and right, then
// up and down, of side's input, wrapping: left and up step back, right and
// down forward. Returns the step, or 0.
int32_t Menu_MoveCursor4(SIDE_ID side, int32_t *cursor, int32_t count);

// Shows variant 1 of count sprites from first, and variant 0 of the one at
// chosen. Unlike th08's, it also sends interrupt 8 to each, then 7 to chosen.
void Menu_ShowChoice(int32_t first, int32_t count, int32_t chosen);

// Shows variant frame of the sprite at index, with interrupt 7.
void Menu_ShowEntryFrame(int32_t frame, int32_t index);

// Starts the help sprites' scripts and shows the first one.
void Menu_StartHelp(void);

// Renders text into the help sprite at index.
void Menu_RenderHelpText(int32_t index, STRING text);

// Shows the help sprite at index, from its start.
void Menu_ShowHelp(int32_t index);

// Hides the help sprite.
void Menu_HideHelp(void);

// Sends interrupt to the help sprite shown, if any.
void Menu_InterruptHelp(int16_t interrupt);

// Sets where the title goes as the scene pushed over it pops, and the
// cursor that it goes on with. The title sets MENU_RETURN_NONE with its
// own cursor as it pushes a scene, which starts from that cursor.
void Menu_SetReturn(MENU_RETURN to, int32_t cursor);

// Plays the piece of music with id and marks it heard, as the original's
// PlayMusicById.
void Menu_PlayMusic(int32_t id);

// Steps the sprites and the help sprite shown, as the title's calc does
// after its state's.
void Menu_Step(void);

// Draws the sprites and the help sprite shown.
void Menu_Draw(void);
