#pragma once

#include "th06/anm.h"

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

#define GUI_HUD_BOSS_BAR 0x13 // the HUD sprite of the boss health bar
#define GUI_SPRITE_COUNT 0x1a

typedef enum {
    GUI_BOSS_BAR_HIDDEN = 0,
    GUI_BOSS_BAR_APPEARING = 1,
    GUI_BOSS_BAR_SHOWN = 2,
    GUI_BOSS_BAR_LEAVING = 3,
} GUI_BOSS_BAR;

// The values on the right of the HUD. The screen keeps them between
// frames, and each is drawn again only in the frame it changes and the
// next, as the original's double-buffered HUD does.
typedef enum {
    GUI_HUD_LIVES,
    GUI_HUD_BOMBS,
    GUI_HUD_POWER,
    GUI_HUD_GRAZE,
    GUI_HUD_POINTS,
    GUI_HUD_VALUE_COUNT,
} GUI_HUD_VALUE;

// Holds the HUD and the banner bars that the drawing of the interface
// draws, and what it keeps between frames.
typedef struct {
    ANM_VM sprites[GUI_SPRITE_COUNT];
    GUI_BOSS_BAR boss_bar;
    // Rises by 4 a frame to 0xff while the bar shows, and falls by 4
    // while it leaves. It wraps below 0, as unsigned arithmetic does.
    uint32_t boss_bar_alpha;
    float boss_health_shown; // follows g_Gui->boss.health
    int32_t boss_seconds_drawn; // g_Gui->boss.seconds when last drawn
    ANM_VM bomb_bar;
    ANM_VM spell_bar;
    // Frames left to draw the HUD's frame, labels and every value in.
    int32_t frame_frames;
    // Frames left to draw each GUI_HUD_VALUE in, and the values as they
    // were last drawn, which start a redraw when they change.
    int32_t value_frames[GUI_HUD_VALUE_COUNT];
    int32_t values_drawn[GUI_HUD_VALUE_COUNT];
    int8_t extend_drawn; // the next extend when lives were last drawn
} GUI_DRAW;

extern const GUI_DRAW *const g_GuiDraw;

// Adds the draw element of the interface (priority 11), which draws the
// HUD, the banners and the dialogue. g_Gui must be set up by Gui_Register
// first.
RESULT Gui_RegisterDraw(void);

// Removes the draw element.
void Gui_RemoveDraw(void);

// Clears g_GuiDraw, as the interface does before it loads.
void Gui_ResetDraw(void);

// Starts the script of every HUD sprite.
void Gui_StartHud(void);

// Draws the HUD's frame, labels and values in this frame and the next 2,
// as the original does when the screen behind may have changed.
void Gui_RedrawHud(void);

// Draws value in this frame and the next, as the original does wherever
// it sets the value, even to what it was.
void Gui_RedrawHudValue(GUI_HUD_VALUE value);

// Hides the boss bar and starts the scripts of the banner bars, as each
// stage starts.
void Gui_StartStageBars(void);

// Steps the HUD sprites a frame. While no dialogue runs, the boss bar
// appears while g_Gui->boss.present and leaves after it, and its shown
// health follows g_Gui->boss.health.
void Gui_StepHud(void);
