#pragma once

#include "th07/anm.h"
#include "th07/saves.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs stage setup, pause gating, demo timing and the calcs that slow
// playback and slow mode drop, and drives the session's score counting
// each frame. Unported modules have explicit stand-ins. The depth clear
// and the loading screen come with their presentation modules.

// A rectangle in play-area pixels.
typedef struct {
    float x;
    float y;
    float width;
    float height;
} PLAY_RECT;

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        uint8_t paused; // 0, 1 while the pause menu opens, 2 while it is open
        bool in_continue_menu;
        bool playing; // neither menu is open
        bool next_stage; // a stage ends or begins as the next of the game
        bool retry; // a stage ends or begins as a retry of the game
        int32_t demo_frames;
        uint8_t demo_index; // the demo replay played last, from 0 to 2
        uint8_t replay_speed; // 0 normal, 1 slow, 2 fast
        char replay_path[0x200];
        bool pause_requested; // the replay marks a pause in the next frame
        // Set on a calc that slow mode drops. The next calc adds its
        // buttons to those of the dropped calc.
        bool calc_dropped;
        uint32_t drop_frames; // counts the calcs of slow playback and slow mode
        bool replay_fps_warning;
        int16_t replay_fps; // the frame rate that slow playback follows
    } mode;

    // Holds the records of score.dat that the game keeps during play.
    struct {
        CLEAR_RECORD clears[SCORE_SHOT_COUNT];
        // By shot_index, stage and difficulty.
        PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                                [SCORE_PRACTICE_DIFFICULTY_COUNT];
        SPELL_CARD_RECORD spell_cards[SPELL_CARD_COUNT];
        // Holds spell_cards as the game started; the result screen puts
        // them back when the game records no score.
        SPELL_CARD_RECORD saved_spell_cards[SPELL_CARD_COUNT];
        PLAY_STATS_RECORD play_stats;
        // Phantasm was open when the title last came up.
        bool phantasm_was_open;
    } records;

    // Holds the wall clock milliseconds that play_time.h's functions last
    // measured from, 0 while the play clock is stopped.
    struct {
        uint64_t run_tick;
        uint64_t play_tick;
    } play_time;

    // The play area moves while ScreenEffect_Shake runs; the pause puts
    // it back.
    PLAY_RECT play_area;
    PLAY_RECT player_area; // where the player may move

    struct {
        VIEWPORT viewport;
    } camera;
} GAME_MANAGER;

extern GAME_MANAGER g_GameManager;

// Sets gm up as the game starts: zeroed, with the play area at 32, 16,
// 384 x 448, the last demo at 2, Phantasm open last time and the replay
// frame rate at 60.
void GameManager_Reset(GAME_MANAGER *gm);

// Returns whether a box centered at x, y lies at least partly inside a
// 384 x 448 play area. The original ignores the size of play_area.
bool GameManager_IsInPlayArea(float x, float y, float width, float height);

// Returns a draw on the play area view clipped to the camera viewport,
// blended between ticks.
ANM_DRAW GameManager_GetDrawContext(void);

// Returns whether shot (character * 2 + shot type) opens the Extra stage:
// a clear of Easy, Normal, Hard or Lunatic without continues.
bool GameManager_IsExtraUnlocked(int32_t shot);

// Returns whether any shot opens the Extra stage.
bool GameManager_IsAnyExtraUnlocked(void);

// Returns whether shot opens the Phantasm stage. With 60 spell cards
// captured, first marks Phantasm cleared for shot if it cleared Extra, as
// the original does.
bool GameManager_IsPhantasmUnlocked(int32_t shot);

// Returns whether any shot opens the Phantasm stage, marking the clears
// as GameManager_IsPhantasmUnlocked does for every shot.
bool GameManager_IsAnyPhantasmUnlocked(void);

// Adds the update element (priority 2) and draw element (priority 2).
// Adding resets the game speed to 1, advances the stage number and
// starts the stage. Outside mode.next_stage, also initializes a new
// game, with the random numbers that the original's checksum setup
// draws. Returns failure when setup fails.
RESULT GameManager_Register(void);

// Removes both elements and the gameplay modules, releases the enemy
// scripts and ends the replay stage. Caps the score at 999,999,999 tens
// and shows it in full.
void GameManager_Remove(void);

// Adds amount to the cherry, up to its maximum. Outside the Supernatural
// Border, a gain also fills the plus, and a plus that reaches 50000
// starts the Border. A cherry that this fills shows the full popup.
void GameManager_AddCherry(int32_t amount);

// GameManager_AddCherry without the plus.
void GameManager_AddCherryNoPlus(int32_t amount);
