#pragma once

#include "th10/anm.h"

#include "core/base/result.h"

#include <stdint.h>

#define GUI_SCORE_DIGITS 9
#define GUI_LIFE_ICONS 9
#define GUI_POWER_SPRITES 4
#define GUI_FAITH_DIGITS 5

// Holds a row of the score or the high score: the continues before the
// digits, whose first is the ones.
typedef struct {
    ANM_VM continues;
    ANM_VM digits[GUI_SCORE_DIGITS];
} GUI_SCORE_ROW;

// Holds the sprites of the side panel, from front.anm.
typedef struct {
    GUI_SCORE_ROW high;
    GUI_SCORE_ROW score;
    ANM_VM lives[GUI_LIFE_ICONS]; // shown up to the lives left
    // The whole power, the point, then the tenths and hundredths.
    ANM_VM power[GUI_POWER_SPRITES];
    struct {
        ANM_VM label;
        ANM_VM digits[GUI_FAITH_DIGITS]; // the highest first
        ANM_VM trailer; // the zero after the digits
        // Set while the player stands under the faith row, which then
        // fades.
        bool dimmed;
    } faith;
} GUI_DRAW;

extern const GUI_DRAW *const g_GuiDraw;

// Adds the draw element of the interface (priority 43), which draws the
// side panel and the faith gauge under it.
RESULT Gui_RegisterDraw(void);

// Removes the draw element.
void Gui_RemoveDraw(void);

// Starts the script of every panel sprite, and shows the lives and power
// of g_Session.
void Gui_StartPanel(void);

// Steps the panel sprites a frame. Shows g_Session's lives, power, faith,
// high score and continues, and score as the score; dims the faith row
// while the player stands under it.
void Gui_StepPanel(int32_t score);

// Shows the ninth digit of the score row, or of the high score row.
void Gui_ShowNinthDigit(bool high);
