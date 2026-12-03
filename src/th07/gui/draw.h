#pragma once

#include "th07/anm.h"

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

#define GUI_HUD_BOSS_BAR 11 // the HUD sprite of the boss health bar
#define GUI_SPRITE_COUNT 0x21
#define GUI_TILE_COLUMNS 12
#define GUI_TILE_ROWS 14
#define GUI_TILE_COUNT (GUI_TILE_COLUMNS * GUI_TILE_ROWS)

typedef enum {
    GUI_BOSS_BAR_HIDDEN = 0,
    GUI_BOSS_BAR_APPEARING = 1,
    GUI_BOSS_BAR_SHOWN = 2,
    GUI_BOSS_BAR_LEAVING = 3,
} GUI_BOSS_BAR;

// Holds the HUD, the banner bars and the tiles of the transition between
// stages that the drawing of the interface draws, and what it keeps
// between frames.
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
    ANM_VM spell_score_bar;
    ANM_VM spell_score_digit;
    ANM_VM tiles[GUI_TILE_COUNT]; // break the snapshot up
    int32_t tiles_running; // the tiles whose scripts have not ended
} GUI_DRAW;

extern const GUI_DRAW *const g_GuiDraw;

// Draws the interface of a frame: the HUD, the banners and the dialogue.
CHAIN_STATUS Gui_Draw(void);

// Adds the draw element of the interface (priority 12), which runs
// Gui_Draw. g_Gui must be set up by Gui_Register first.
RESULT Gui_RegisterDraw(void);

// Removes the draw element.
void Gui_RemoveDraw(void);

// Clears g_GuiDraw, as the interface does before it loads.
void Gui_ResetDraw(void);

// Starts the script of every HUD sprite.
void Gui_StartHud(void);

// Hides the boss bar and starts the scripts of the banner bars, as each
// stage starts.
void Gui_StartStageBars(void);

// Steps the HUD sprites a frame. While no dialogue runs, the boss bar
// appears while g_Gui->boss.present and leaves after it, and its shown
// health follows g_Gui->boss.health.
void Gui_StepHud(void);

// Steps the bars of the bomb and spell card names a frame.
void Gui_StepBars(void);

// Shows the bar of the bomb name.
void Gui_ShowBombBar(void);

// Makes the bar of the bomb name leave.
void Gui_EndBombBar(void);

// Shows the bars of the spell card name and its score.
void Gui_ShowSpellBars(void);

// Makes the bars of the spell card name and its score leave.
void Gui_EndSpellBars(void);

// Starts the tiles that break the snapshot of the last stage up.
void Gui_StartTiles(void);

// Steps the running tiles a frame.
void Gui_StepTiles(void);

// Stops drawing the tiles.
void Gui_StopTiles(void);
