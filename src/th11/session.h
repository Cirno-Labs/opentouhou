#pragma once

#include "th11/frame_timer.h"

#include "core/base/result.h"

#include <stdint.h>

// Owns the run's choices, counters and stage routes.
// Exposes a read-only live view for gameplay, replays and presentation.

typedef enum : int32_t {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_COUNT,
} CHARACTER;

#define PARTNER_COUNT 3

typedef enum : int32_t {
    DIFFICULTY_EASY,
    DIFFICULTY_NORMAL,
    DIFFICULTY_HARD,
    DIFFICULTY_LUNATIC,
    DIFFICULTY_EXTRA,
    DIFFICULTY_COUNT,
} DIFFICULTY;

typedef enum : int32_t {
    STAGE_1 = 1,
    STAGE_2,
    STAGE_3,
    STAGE_4,
    STAGE_5,
    STAGE_6,
    STAGE_EXTRA,
} STAGE_NUMBER;

#define SESSION_LIVES_MAX 9
#define SESSION_FRAGMENTS_PER_LIFE 5
#define SESSION_GAUGE_FULL 10000
#define SESSION_GAUGE_MAX 13000
#define SESSION_GRAZE_MAX 99999999

typedef struct {
    const char *background_path;
    const char *enemy_anm_path;
    const char *ecl_path;
    const char *music_paths[2];
    const char *msg_paths[CHARACTER_COUNT][PARTNER_COUNT];
    const char *logo_anm_path;
    int32_t bgm[2];
} SESSION_STAGE_ROUTE;

typedef struct {
    struct {
        int32_t value; // units of ten points
        int32_t high;
        int32_t high_continues;
        bool raised;
    } score;
    struct {
        int32_t lives;
        int32_t fragments;
        int32_t power;
        int32_t power_max;
        int32_t power_unit;
        int32_t continues;
        int32_t extends;
    } player;
    struct {
        int32_t value; // hundredths of displayed points
        int32_t initial;
        int32_t maximum;
    } point;
    struct {
        int32_t value; // 10000 is a full gauge
        // Decays after the hold expires; Session_UpdateGauge caps it to value.
        int32_t secondary;
        FRAME_TIMER timer;
    } gauge;
    int32_t rank;
    int32_t graze;
    struct {
        int32_t base;
        int32_t stage_frames;
        int32_t base_frames;
    } timeline;
    struct {
        int32_t character;
        int32_t partner;
        int32_t difficulty;
        int32_t stage;
        int32_t initial_stage;
        int32_t practice_lives;
        bool practice;
        bool in_replay;
        bool in_demo;
        bool continuing;
    } run;
} SESSION;

extern const SESSION *const g_Session;

// Clears the counters and selects Reimu, partner 0, Normal and stage 1.
// Starts with maximum power 0 and power unit 1 until a shot is loaded.
void Session_Reset(void);

// Replaces the session with a trusted in-memory snapshot.
void Session_Restore(const SESSION *state);

void Session_SetCharacter(int32_t character);
void Session_SetPartner(int32_t partner);
void Session_SetDifficulty(int32_t difficulty);
void Session_SetPractice(bool practice);
void Session_SetStage(int32_t stage);
void Session_SetReplay(bool in_replay);
void Session_SetDemo(bool in_demo);
void Session_SetPracticeLives(int32_t lives);

// Sets the loaded shot's power limits. Rejects a negative maximum or a
// nonpositive unit without changing the prior limits.
RESULT Session_SetPowerLimits(int32_t maximum, int32_t unit);

// Returns the current stage's route, or nullptr for a stage outside 0..7.
const SESSION_STAGE_ROUTE *Session_GetRoute(void);

// Returns stage's route, including debug stage 0, or nullptr outside 0..7.
const SESSION_STAGE_ROUTE *Session_GetStageRoute(int32_t stage);

// Starts fresh counters, retaining the chosen run and loaded power limits.
// Extra forces Extra difficulty. Invalid choices or limits leave state
// unchanged. A continue retains its count and starts rank at -512.
RESULT Session_StartGame(int32_t high_score, int32_t high_continues);

// Counts a continue up to nine only after leaving the initial stage.
// Continuing on the initial stage instead starts a fresh retry.
void Session_Continue(void);

// Returns to the initial stage and clears the pending continue.
void Session_Retry(void);

// Keeps the current score as high when it is higher, without changing its tag.
void Session_KeepHighScore(void);

// Sets the high score and its continue tag, and marks it as raised.
void Session_RaiseHighScore(int32_t score);

// Clears the main gauge and its hold timer, the hint base and both clocks.
// Keeps the secondary gauge and unrelated run counters.
void Session_StartStage(void);

// Advances through stage 6 to Extra, keeping Extra once reached.
void Session_AdvanceStage(void);

// Advances both timeline counters with 32-bit wrap.
void Session_AdvanceClock(void);

// Selects base, resetting its clock only when the base changes.
void Session_SetHintBase(int32_t base);

void Session_SetPower(int32_t power);

// Adds amount unless already full, caps above maximum, then compares the
// new level with (capped power - amount) / power_unit. Requires valid limits.
bool Session_AddPower(int32_t amount);

// Adds a life up to nine. Returns whether the life was awarded.
bool Session_AddLife(void);

// Adds a fragment; five award a life. Full stock clears fragments.
// Returns whether a life was awarded.
bool Session_AddLifeFragment(void);

// Advances the score threshold index and adds a life, up to nine.
// Returns whether a life was awarded.
bool Session_Extend(void);

// Takes a life and 100000 displayed point-item value, down to its initial
// value, clears the main gauge and subtracts 1024 rank, clamped to -1024.
void Session_LoseLife(void);

// Adds tens to score with 32-bit wrap, then caps at 999999999.
void Session_AddScore(int32_t tens);

// Adds points / 10 to the score, truncating toward zero.
void Session_AddPoints(int32_t points);

// Adds (stage + lives) * 1000000 / 10 to score and returns the full bonus.
int32_t Session_AddStageBonus(void);

// Adds hundredths to the point-item value, capped only at its maximum.
void Session_AddPointValue(int32_t amount);

// Adds amount to the main gauge, capped at 13000, and holds it for ten frames.
void Session_AddGauge(int32_t amount);

// Advances the gauge from the player's Y and drains the secondary gauge
// after its hold expires. Gameplay supplies its dialogue and startup gate.
void Session_UpdateGauge(float player_y, float speed);

// Counts a graze up to 99999999.
void Session_AddGraze(void);

// Adds delta with 32-bit wrap, then clamps rank to -1024..1024.
void Session_AddRank(int32_t delta);
