#pragma once

#include "th08/anm.h"
#include "th08/strings.h"

#include <stddef.h>
#include <stdint.h>

// Holds the title menu that the title, the options and the select share:
// the sprites of title01.anm, the help line, and the cursor and the way
// back that the title and the scene pushed over it hand to each other.

// Counts the menu's sprites.
#define MENU_SPRITE_COUNT 0x8e

// Counts the help sprites, one per help text.
#define MENU_HELP_COUNT 0xe

// Numbers title01.anm's sprites and scripts from this one on.
#define MENU_FIRST_SPRITE 0x900
// Numbers resulttext.anm's sprites and scripts, which the title loads
// after title01.anm, from this one on.
#define MENU_FIRST_RESULT_TEXT_SPRITE (MENU_FIRST_SPRITE + 0xa0)

// Names the tune of the title and its options.
#define MENU_MUSIC "bgm/th08_01.mid"

// Names where the title goes as the scene pushed over it pops: nowhere yet,
// to the title menu, or out of the title.
typedef enum {
    MENU_RETURN_NONE,
    MENU_RETURN_MENU,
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
    // The title came back from a practice and opens the select again, which
    // walks back through to its practice stage select.
    bool from_practice;
} MENU;

extern const MENU *const g_Menu;

// Clears the sprites, the help, the cursor and the way back, as the title
// begins.
void Menu_Clear(void);

// Returns the sprite at index.
ANM_VM *Menu_GetSprite(int32_t index);

// Sends interrupt to every sprite.
void Menu_Interrupt(int16_t interrupt);

// Starts the sprites' scripts, once after Menu_Clear. Unlike th06's, it
// takes no range: th08 keeps a menu's sprites in one array and starts all.
void Menu_StartSprites(void);

// Moves cursor through count entries by the repeated up and down,
// wrapping, and returns -1 when it moved up, 1 when down, else 0.
int32_t Menu_MoveCursor(int32_t *cursor, int32_t count);

// Moves cursor through count entries by the repeated left and right,
// wrapping, and returns -1 when it moved left, 1 when right, else 0.
int32_t Menu_MoveCursorLR(int32_t *cursor, int32_t count);

// Moves cursor by step through count entries until open accepts the
// entry, wrapping. Stops after count steps, so that no open entry ends the
// loop.
void Menu_SkipLocked(
    int32_t *cursor, int32_t count, int32_t step, bool (*open)(int32_t));

// Shows shot, a SHOT_TYPE_ID, on the character sprites of the selects.
// Sends them 8, then 9 to the shot's sprites from column first on (0 the
// portrait, 1 and 2 the characters) and 0x17 to the character in front.
// Shows those, and the other character sprites only with show_all.
void Menu_ShowShot(int32_t shot, int32_t first, bool show_all);

// Returns the count of shots that the selects offer: every shot once each
// has the Extra stage open, else the four teams.
int32_t Menu_GetShotCount(void);

// Shows the sprite variant entries after vm's base sprite.
void Menu_SetSprite(ANM_VM *vm, int32_t variant);

// Shows variant 1 of count sprites from first, and variant 0 of the one at
// chosen. th08 marks a whole menu per call, as its original does; th06
// marks one entry with Menu_ShowEntry.
void Menu_ShowChoice(int32_t first, int32_t count, int32_t chosen);

// Starts the help sprites' scripts and shows the first one.
void Menu_StartHelp(void);

// Renders count help texts into the help sprites.
void Menu_RenderHelp(const STRING *texts, size_t count);

// Renders text into the help sprite at index.
void Menu_RenderHelpText(int32_t index, STRING text);

// Shows the help sprite at index, from its start.
void Menu_ShowHelp(int32_t index);

// Hides the help sprite.
void Menu_HideHelp(void);

// Sends interrupt to the help sprite shown, if any.
void Menu_InterruptHelp(int16_t interrupt);

// Sets where the title goes as the scene pushed over it pops, and the
// cursor that it goes on with: the title runs to from its next calc, or
// for MENU_RETURN_LEAVE leaves in this one. The title sets
// MENU_RETURN_NONE with its own cursor as it pushes a scene, which starts
// from that cursor.
void Menu_SetReturn(MENU_RETURN to, int32_t cursor);

// Sets whether the title came back from a practice.
void Menu_SetFromPractice(bool from_practice);

// Steps the sprites and the help sprite shown, as the title's calc does
// after its state's.
void Menu_Step(void);

// Draws the sprites and the help sprite shown.
void Menu_Draw(void);
