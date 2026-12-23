#pragma once

#include "th10/frame_timer.h"

#include <stdint.h>

// Holds the choices and counters of the run (score, lives, power that pays
// for bombs, faith that drains once its gauge runs out, continues, rank)
// and its stages' files, read through g_Session.

// Names the playable characters.
typedef enum : int32_t {
    CHARACTER_REIMU = 0,
    CHARACTER_MARISA = 1,
    CHARACTER_COUNT = 2,
} CHARACTER;

// Counts each character's shot types, A to C.
#define SHOT_TYPE_COUNT 3

// Names the difficulties, as run.difficulty holds them.
typedef enum : int32_t {
    DIFFICULTY_EASY = 0,
    DIFFICULTY_NORMAL = 1,
    DIFFICULTY_HARD = 2,
    DIFFICULTY_LUNATIC = 3,
    DIFFICULTY_EXTRA = 4,
    DIFFICULTY_COUNT = 5,
} DIFFICULTY;

// Names the stages, as run.stage holds them. Stage 0 is the original's
// default route, which no menu starts.
typedef enum : int32_t {
    STAGE_1 = 1,
    STAGE_2 = 2,
    STAGE_3 = 3,
    STAGE_4 = 4,
    STAGE_5 = 5,
    STAGE_6 = 6,
    STAGE_EXTRA = 7,
} STAGE_NUMBER;

// Holds the power at which the power gauge is full, 5.00 on screen.
#define SESSION_POWER_MAX 100

// Holds the most lives that the panel shows and an extend gives.
#define SESSION_LIVES_MAX 9

// Holds the faith that a game starts with and that faith drains down to,
// in units of ten.
#define SESSION_FAITH_MIN 5000

// Names the files and songs of one stage, as the original's stage route
// records.
typedef struct {
    const char *background_path; // .std
    const char *enemy_anm_path;
    const char *ecl_path;
    const char *music_paths[2]; // the stage's song and the boss's
    const char *msg_paths[CHARACTER_COUNT]; // the dialogue of each character
    const char *logo_anm_path;
    // The music room's pieces of the two songs, which playing them marks as
    // heard.
    int32_t bgm[2];
} SESSION_STAGE_ROUTE;

// The original keeps these as plain integers, with no checksums.
typedef struct {
    // Counts in units of ten points.
    struct {
        int32_t value;
        int32_t high; // the best of the list the run would enter
        int32_t high_continues; // the continues of that best entry
    } score;
    struct {
        int32_t lives;
        int16_t power; // up to SESSION_POWER_MAX
        int32_t continues; // up to 9
        int32_t extends; // the extends that the score gave
    } player;
    // Raises the point items' value. While the gauge has calcs on it,
    // faith holds; once it ran out, each calc drains decay from faith,
    // down to SESSION_FAITH_MIN.
    struct {
        int32_t value; // in units of ten
        int32_t decay;
        FRAME_TIMER gauge;
    } faith;
    int32_t rank;
    int32_t score_mode; // set by the enemies' scripts and the dialogue
    struct {
        int32_t character; // a CHARACTER
        int32_t shot_type; // from 0 below SHOT_TYPE_COUNT
        int32_t difficulty; // a DIFFICULTY
        int32_t stage; // a STAGE_NUMBER
        bool practice; // a stage practice
        bool in_replay;
        bool in_demo;
        bool stage_cleared; // play reaches the stage by clearing the one before
        // The lives a practice starts with, less one; 0 gives 9.
        int32_t practice_lives;
        // The next Session_StartGame continues this game.
        bool continuing;
    } run;
} SESSION;

extern const SESSION *const g_Session;

// Clears the run: Reimu A, Normal, stage 1, no practice.
void Session_Reset(void);

// Replaces the session with state, as a replay stage starts it.
void Session_Restore(const SESSION *state);

void Session_SetCharacter(int32_t character);
void Session_SetShotType(int32_t shot_type);
void Session_SetDifficulty(int32_t difficulty);
void Session_SetPractice(bool practice);
void Session_SetStage(int32_t stage);
void Session_SetReplay(bool in_replay);
void Session_SetDemo(bool in_demo);
void Session_SetStageCleared(bool cleared);
void Session_SetPracticeLives(int32_t lives);

// Returns the files and songs of run.stage.
const SESSION_STAGE_ROUTE *Session_GetRoute(void);

// Returns the files and songs of stage.
const SESSION_STAGE_ROUTE *Session_GetStageRoute(int32_t stage);

// Starts the counters of a new game, as its first stage loads: high holds
// high_score of high_continues, the score is 0, faith SESSION_FAITH_MIN
// with an empty gauge, 2 lives (a practice's own), no continues or extends,
// no rank, and no power on stage 1 but 4.00 on a later one. A game that
// continues keeps its continues and starts the rank at -512.
void Session_StartGame(int32_t high_score, int32_t high_continues);

// Counts a continue, up to 9, and makes the next Session_StartGame
// continue the game.
void Session_Continue(void);

// Keeps the score as the high score when it is higher, as a stage after
// the first loads.
void Session_KeepHighScore(void);

// Makes score, in units of ten, the high score, with the run's continues.
void Session_RaiseHighScore(int32_t score);

// Sets the faith drain that every stage starts with.
void Session_StartStage(void);

// Moves the stage on after a clear: each stage leads to the next, and
// stage 6 and Extra stay.
void Session_AdvanceStage(void);

// Sets faith to points, in points, and empties the gauge.
void Session_SetFaith(int32_t points);

// Sets the faith drain to 1, as each enemy open to the player's shots
// does every calc; the next drain raises it back to its minimum.
void Session_SlowFaithDrain(void);

// Runs the faith gauge down by one calc at speed, or once it is empty
// drains faith.
void Session_DecayFaith(float speed);

// Sets the power, from 0 to SESSION_POWER_MAX.
void Session_SetPower(int32_t power);

// Adds amount to the power, up to SESSION_POWER_MAX, unless it is full
// already. Returns whether the power crossed into another 1.00.
bool Session_AddPower(int32_t amount);

// Adds points / 10 to faith, up to 99999.
void Session_AddFaith(int32_t points);

// Takes amount from faith as is, down to SESSION_FAITH_MIN, as the boss's
// timer does when it runs out: the whole amount, where Session_LoseFaith
// takes a tenth.
void Session_CutFaith(int32_t amount);

// Holds faith for frames more calcs of the gauge at speed, up to 130 in
// all.
void Session_HoldFaith(int32_t frames, float speed);

void Session_SetScoreMode(int32_t mode);

// Adds count lives, up to 9. Returns false when that cut them.
bool Session_AddLives(int32_t count);

// Adds tens to the score, which counts tens and stops at 999999999.
void Session_AddScore(int32_t tens);

// Adds points as the screen shows them: a tenth of them, in tens, to the
// score. Kills, items, damage, spell cards and clear bonuses add this way.
void Session_AddPoints(int32_t points);

// Adds a life, up to SESSION_LIVES_MAX, and counts an extend.
void Session_Extend(void);

// Takes a life on a death, and a third of the faith above
// SESSION_FAITH_MIN.
void Session_LoseLife(void);

// Takes points, counted as Session_SetFaith counts them, from faith in its
// units of ten, as a bomb does, down to SESSION_FAITH_MIN: a tenth of
// points, where Session_CutFaith takes the whole amount.
void Session_LoseFaith(int32_t points);

// Adds delta to the rank, kept from -1024 to 1024.
void Session_AddRank(int32_t delta);
