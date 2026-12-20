#pragma once

#include "th09/anm.h"
#include "th09/gui/msg.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the interface over both play areas: the frame, the song title,
// the end of each round and its bonus, and each side's HUD of combo,
// score, gauges, lives and round wins. Timers run at the game speed.

// front.anm's sprites and scripts are numbered from here.
#define GUI_FRONT_SPRITE 0x600

#define GUI_FRAME_SPRITE_COUNT 7
#define GUI_ROUND_SPRITE_COUNT 8
#define GUI_COMBO_SPRITE_COUNT 11 // the label, 3 combo digits, 6 bonus digits
#define GUI_LIFE_SPRITE_COUNT 5 // two lives to a sprite
#define GUI_GAUGE_SPRITE_COUNT 7
#define GUI_SCORE_SPRITE_COUNT 10
#define GUI_CHARGE_SPRITE_COUNT 4
#define GUI_LEVEL_SPRITE_COUNT 3
#define GUI_CPU_TIMER_SPRITE_COUNT 6
#define GUI_STORY_LIFE_SPRITE_COUNT 7
#define GUI_WIN_SPRITE_COUNT 5

// Names how far the end of the round has gone.
typedef enum {
    GUI_ROUND_PLAYING = 0,
    // A player lost its last life: the round end counts its frames.
    GUI_ROUND_DECIDED = 1,
    // The match is won and its bonus scored; the dialogue ends it.
    GUI_ROUND_SCORED = 2,
} GUI_ROUND;

// Names the alarms that a side's HUD shows.
typedef enum {
    GUI_ALARM_LAST_LIFE = 0,
    GUI_ALARM_ITEM = 1,
} GUI_ALARM;

// Names the sweep of black triangles over a play area between rounds.
typedef enum {
    GUI_WIPE_NONE = 0,
    GUI_WIPE_IN = 1,
    GUI_WIPE_OUT = 2,
} GUI_WIPE;

typedef struct {
    ANM_VM frame[GUI_FRAME_SPRITE_COUNT]; // around the play areas
    ANM_VM story_labels[2]; // the story round's labels
    ANM_VM song_title;
    int32_t song; // the gui index the song title shows, or -1
    // Mark where the opponent's enemy is under each play area.
    ANM_VM enemy_markers[2];

    // Hold the outline of each play area. It flashes in color on odd
    // frames while frames counts down, as a player dies.
    struct {
        uint32_t color;
        int32_t frames;
        uint32_t shown; // the colour drawn this frame
    } outlines[2];

    struct {
        GUI_ROUND state;
        int32_t frames; // since state last changed
        SIDE_ID winner;
        bool next_round; // the round end starts another round
        // Stops the combos, the drops and the deaths from the round's
        // decision until the next round.
        bool decided;
        ANM_VM sprites[GUI_ROUND_SPRITE_COUNT];
        // Holds the winner's bonuses in points, and their total.
        struct {
            int32_t lives;
            int32_t max_combo;
            int32_t level_1_attacks;
            int32_t level_2_attacks;
            int32_t level_3_attacks;
            int32_t story_lives; // only in the story's last round
            int32_t total;
        } bonus;
    } round;
} GUI;

typedef struct {
    ANM_VM combo[GUI_COMBO_SPRITE_COUNT];
    ANM_VM lives[GUI_LIFE_SPRITE_COUNT];
    // The gauge and the charge bars, then the digits of the two counts.
    ANM_VM gauges[GUI_GAUGE_SPRITE_COUNT];
    ANM_VM combo_timer; // shrinks as the combo's timer runs out
    ANM_VM score[GUI_SCORE_SPRITE_COUNT];
    ANM_VM round_sign;
    ANM_VM charge[GUI_CHARGE_SPRITE_COUNT]; // the meter while charging
    bool charge_shown;
    ANM_VM level[GUI_LEVEL_SPRITE_COUNT]; // the gauge passed a level
    ANM_VM alarm[2];
    ANM_VM cpu_ready;
    ANM_VM cpu_timer[GUI_CPU_TIMER_SPRITE_COUNT];
    ANM_VM story_lives[GUI_STORY_LIFE_SPRITE_COUNT];
    ANM_VM wins[GUI_WIN_SPRITE_COUNT];
    // The faces that the opponent's boss attack shows.
    ANM_VM attack_faces[2];
    GUI_WIPE wipe;
    TIMER wipe_timer;
    TIMER blink; // counts every frame; odd frames blink the full gauge
} GUI_SIDE;

extern const GUI *const g_Gui;
// The HUD of SIDE_P1 and SIDE_P2.
extern const GUI_SIDE *const g_GuiSides;

// Adds the update element (priority 0x16), which runs calc; calc runs
// Gui_Update and applies its result. Adding loads front.anm, the
// dialogue (Gui_LoadMsg) and, for P1 playing Lyrica in the story's last
// round, the story faces, and starts the first round's dialogue. A
// missing file fails the add.
RESULT Gui_Register(CHAIN_STATUS (*calc)(void *arg));

// Steps the interface and the dialogue a frame and moves the end of the
// round on. Returns where the match goes.
GUI_NEXT Gui_Update(void);

// Removes the update element and frees the files.
void Gui_Remove(void);

// Adds side's HUD update element (priority 0x17 + side). Gui_Register
// must have loaded front.anm.
RESULT Gui_RegisterSide(SIDE_ID side);

void Gui_RemoveSide(SIDE_ID side);

// Starts the round again, as the original's GameManager::ResetRound: the
// session's round, the interface with the round's dialogue, and every
// side's stage, player, bullets, effects and enemies, then the shared
// effects.
void Gui_ResetRound(void);

// Counts a round won by side and decides the round. Once side has won the
// match, starts the win and lose signs.
void Gui_CountRoundWin(SIDE_ID side);

// Scores the winner's bonus and adds it to its score, as the dialogue
// after the match does.
void Gui_ScoreRoundBonus(void);

// Flashes side's outline red for 60 frames.
void Gui_FlashOutline(SIDE_ID side);

// Shows the song with gui index song, or nothing for -1.
void Gui_ShowSong(int32_t song);

// Places side's marker under its play area at the opponent's enemy at
// pos, fainter as side's player is nearer; hides it off the play area.
// Makes side's view the camera.
void Gui_ShowEnemyMarker(SIDE_ID side, VEC3 pos);

// Starts both sides' sign that the round starts.
void Gui_StartRoundSign(void);

// Shows and hides side's charge meter.
void Gui_ShowCharge(SIDE_ID side);
void Gui_HideCharge(SIDE_ID side);

// Shows that side's gauge passed level, 1 to 4.
void Gui_ShowLevel(SIDE_ID side, int32_t level);

void Gui_ShowAlarm(SIDE_ID side, GUI_ALARM alarm);

// Shows the CPU's countdown on side, in frames; negative hides it.
void Gui_ShowCpuTimer(SIDE_ID side, int32_t frames);
void Gui_SetCpuTimer(SIDE_ID side, int32_t frames);

// Shows that the CPU on side's opponent is ready.
void Gui_ShowCpuReady(SIDE_ID side);

// Starts side's two attack faces at script and the one after it, as a
// boss attack that side sent lands.
void Gui_ShowAttackFaces(SIDE_ID side, int32_t script);
