#pragma once

#include "th08/anm.h"

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

#define GUI_HUD_BOSS_BAR 12 // the HUD sprite of the boss health bar
#define GUI_SPRITE_COUNT 0x10
#define GUI_TILE_COLUMNS 12
#define GUI_TILE_ROWS 14
#define GUI_TILE_COUNT (GUI_TILE_COLUMNS * GUI_TILE_ROWS)

typedef enum {
    GUI_BOSS_BAR_HIDDEN = 0,
    GUI_BOSS_BAR_APPEARING = 1,
    GUI_BOSS_BAR_SHOWN = 2,
    GUI_BOSS_BAR_LEAVING = 3,
} GUI_BOSS_BAR;

#define GUI_ROW_DRAWS_MAX 64

// Tells what a frame drew of the Player and Spell rows.
typedef enum {
    GUI_ROWS_LIVES = 1, // the Player row's background and stars
    GUI_ROWS_BOMBS = 2, // the Spell row's background and stars
    GUI_ROWS_NULLITY = 4, // the Nullity stamp over both
} GUI_ROWS;

// Holds the HUD and the tiles of the transition between stages that the
// drawing of the interface draws, and what it keeps between frames.
typedef struct {
    ANM_VM sprites[GUI_SPRITE_COUNT];
    GUI_BOSS_BAR boss_bar;
    // Rises by 4 a frame to 0xff while the bar shows, and falls by 4
    // while it leaves. It wraps below 0, as unsigned arithmetic does.
    uint32_t boss_bar_alpha;
    float boss_health_shown; // follows g_Gui->boss.health
    int32_t boss_seconds_drawn; // g_Gui->boss.seconds when last drawn
    ANM_VM tiles[GUI_TILE_COUNT]; // break the play area of the last stage up
    int32_t tiles_running; // the tiles whose scripts have not ended
    // Counts the frames left that draw the whole HUD, the original's
    // g_App.redrawFrames. The frames between draw only the backgrounds of
    // the values over what the screen kept.
    int32_t redraw_frames;
    // Count the frames left that draw the Player and Spell rows again, the
    // original's livesChanged and bombsChanged.
    int32_t lives_frames;
    int32_t bombs_frames;
    // Counts the frames left that draw the Time row again, the original's
    // timeOrbsChanged, and holds the count of time orbs that it drew last.
    int32_t time_orbs_frames;
    int32_t time_orbs_shown;
    // Lists what each frame that drew the Player or Spell row drew since
    // the whole HUD was last drawn, oldest first, as GUI_ROWS flags: the
    // screen keeps them, and the Nullity stamp builds up over itself where
    // no row's background covers it.
    uint8_t row_draws[GUI_ROW_DRAWS_MAX];
    int32_t row_draw_count;
} GUI_DRAW;

extern const GUI_DRAW *const g_GuiDraw;

// Adds the draw element of the interface (priority 17), which draws the
// stage clear screen, the dialogue, the banners, the HUD and the popups.
// g_Gui must be set up by Gui_Register first.
RESULT Gui_RegisterDraw(void);

// Removes the draw element.
void Gui_RemoveDraw(void);

// Clears g_GuiDraw, as the interface does before it loads.
void Gui_ResetDraw(void);

// Starts the script of every HUD sprite.
void Gui_StartHud(void);

// Draws the whole HUD for the next frames, not only the values.
void Gui_RedrawHud(int32_t frames);

// Draws the Player row again for the next frames.
void Gui_RedrawLives(int32_t frames);

// Draws the Spell row again for the next frames.
void Gui_RedrawBombs(int32_t frames);

// Draws the Time row again for the next frames.
void Gui_RedrawTimeOrbs(int32_t frames);

// Hides the boss bar at once, as each stage starts.
void Gui_HideBossBar(void);

// Steps the HUD sprites a frame. While no dialogue runs, the boss bar
// appears while g_Gui->boss.present and leaves after it, and its shown
// health follows g_Gui->boss.health.
void Gui_StepHud(void);

// Starts the tiles that break the play area of the last stage up.
void Gui_StartTiles(void);

// Steps the running tiles a frame.
void Gui_StepTiles(void);

// Stops drawing the tiles.
void Gui_StopTiles(void);
