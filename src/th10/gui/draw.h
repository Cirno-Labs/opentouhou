#pragma once

#include "th10/anm.h"

#include "core/base/result.h"

#include <stdint.h>

#define GUI_SCORE_DIGITS 9
#define GUI_LIFE_ICONS 9
#define GUI_POWER_SPRITES 4
#define GUI_FAITH_DIGITS 5
#define GUI_TIMER_DIGITS 2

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
    ANM_VM timer[GUI_TIMER_DIGITS]; // the boss's seconds, the tens first
    ANM_VM marker; // under the boss, from ascii.anm
} GUI_DRAW;

extern const GUI_DRAW *const g_GuiDraw;

// Adds the draw element of the interface (priority 43), which draws the
// side panel, the faith gauge under it, and for boss 0 its life gauge with
// its marks, its marker and its timer.
RESULT Gui_RegisterDraw(void);

// Draws the faith gauge, as long as calcs are left on it: its shadow from
// at, in shadow_color, and a pixel above and left of it the bar, in
// bar_color, both two pixels high.
void Gui_DrawFaithGauge(VEC2 at, uint32_t shadow_color, uint32_t bar_color);

// Removes the draw element.
void Gui_RemoveDraw(void);

// Starts the script of every panel sprite, of the timer and of the
// marker, and shows the lives and power of g_Session.
void Gui_StartPanel(void);

// Steps the panel sprites and the timer a frame. Shows g_Session's lives,
// power, faith, high score and continues, and score as the score; dims the
// faith row while the player stands under it.
void Gui_StepPanel(int32_t score);

// Steps the score rows alone a frame: shows g_Session's high score and
// continues, and score as the score. The rest of the panel stands, as in
// the original's score update (0x00417040) during a pause.
void Gui_StepScore(int32_t score);

// Shows the ninth digit of the score row, or of the high score row.
void Gui_ShowNinthDigit(bool high);

// Sends interrupt to the timer digits unless it is 0, and shows seconds on
// them.
void Gui_ShowTimer(int32_t seconds, int16_t interrupt);

// Sends interrupt to the marker unless it is 0, steps it a frame, and puts
// it at the bottom of the play area under x with alpha.
void Gui_StepMarker(int16_t interrupt, float x, uint8_t alpha);
