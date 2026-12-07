#pragma once

// The title menu that the title, the options and the select share: the
// sprites of the title's anm, and the cursor and the way back that the
// title and the scene pushed over it hand to each other. The title and the
// scenes over it read the view and change the menu only through the
// functions below. What an entry does is up to the scene that shows it.

#include "th06/anm.h"

#include <stdint.h>

// Counts the menu's sprites.
#define MENU_SPRITE_COUNT 0x7a

// Names the tune of the title and its options.
#define MENU_MUSIC "bgm/th06_01.mid"

// Names where the title goes as the scene pushed over it pops: nowhere yet,
// to the title menu, to the title screen after a 36-frame fade, or out of
// the title.
typedef enum {
    MENU_RETURN_NONE,
    MENU_RETURN_MENU,
    MENU_RETURN_CLOSE,
    MENU_RETURN_LEAVE,
} MENU_RETURN;

typedef struct {
    ANM_VM sprites[MENU_SPRITE_COUNT];
    // The title menu's entry: where the scene pushed over the title starts,
    // and where the title goes on as that scene pops.
    int32_t cursor;
    MENU_RETURN return_to;
} MENU;

extern const MENU *const g_Menu;

// Clears the sprites, the cursor and the way back, as the title begins.
void Menu_Clear(void);

// Returns the sprite at index.
ANM_VM *Menu_GetSprite(int32_t index);

// Sends interrupt to every sprite.
void Menu_Interrupt(int16_t interrupt);

// Starts count scripts from first_script on the sprites from first_vm,
// hidden, and with colored in white at their origin.
void Menu_StartScripts(
    int32_t first_vm, int32_t first_script, int32_t count, bool colored);

// Moves cursor through count entries by the repeated up and down,
// wrapping, and returns -1 when it moved up, 1 when down, else 0.
int32_t Menu_MoveCursor(int32_t *cursor, int32_t count);

// Shows whether vm, entry index, is the choice at cursor: by sprite_offset
// and the alpha of selected_color when it is, and else by the alpha of
// color. th06 marks one entry per call, as its original does; th07 marks a
// whole menu with Menu_ShowChoice.
void Menu_ShowEntry(
    ANM_VM *vm, int32_t index, int32_t cursor, uint32_t selected_color,
    uint32_t color, int32_t sprite_offset);

// Sets where the title goes as the scene pushed over it pops, and the
// cursor that it goes on with: the title runs to from its next calc, or
// for MENU_RETURN_LEAVE leaves in this one. The title sets
// MENU_RETURN_NONE with its own cursor as it pushes a scene, which starts
// from that cursor.
void Menu_SetReturn(MENU_RETURN to, int32_t cursor);

// Steps the sprites that have a texture, as the title's calc does after its
// state's.
void Menu_Step(void);

// Draws the sprites of the title screen and its menus.
void Menu_Draw(void);
