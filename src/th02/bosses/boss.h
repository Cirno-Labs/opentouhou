#pragma once

#include "th02/assets/sprites.h"
#include "th02/display/palette.h"
#include "th02/display/patterns.h"
#include "th02/entity.h"
#include "th02/input.h"
#include "th02/session.h"

#define BOSS_DEFEAT_INVINCIBILITY_FRAMES 200

// WAIT suspends the operation without advancing world clocks.
typedef enum {
    BOSS_WAIT = -1,
    BOSS_RUNNING = 1,
    BOSS_FINISHED = 2,
} BOSS_RESULT;

typedef struct {
    ENTITY_POINT position[2];
    int16_t phase_frame;
    int16_t damage;
    int16_t sprite;
    uint8_t defeated;
    uint8_t hit_flash;
    uint8_t angle;
} BOSS_STATE;

typedef enum {
    BOSS_MUSIC_START,
    BOSS_MUSIC_STOP,
    BOSS_MUSIC_FADE,
} BOSS_MUSIC_REQUEST;

typedef struct {
    // Starts the stage's boss music.
    void (*boss)(void *context);
    // Drives a boss's own mid-fight music change (Mima's form transition).
    void (*transition)(void *context, BOSS_MUSIC_REQUEST request);
    void *context;
} BOSS_MUSIC;

// One stage's talk hooks: the common flow fades out, lets the boss place
// itself and draw its reveal, fades in and continues the script; a boss
// whose dialogue doesn't fit that shape sets begin/update instead, taking
// over the whole flow. Every hook is optional except where noted.
typedef struct {
    // One-time setup before the first box of the pre-fight dialogue runs
    // (Meira forces her entrance sprite here).
    void (*prepare)(BOSS_STATE *boss);
    // Overrides the common flow below; begin and update are set together.
    void (*begin)(
        BOSS_STATE *boss, PATTERN_BANK *patterns, const BOSS_ASSETS *assets,
        const BOSS_MUSIC *music, const TH02_SESSION *session, bool post);
    bool (*update)(
        BOSS_STATE *boss, PATTERN_BANK *patterns, const BOSS_ASSETS *assets,
        const BOSS_MUSIC *music, const TH02_SESSION *session, bool post,
        const TH02_INPUT *input);
    // Common flow: required unless begin/update override it.
    void (*place)(BOSS_STATE *boss);
    void (*draw_scene)(const BOSS_STATE *boss, const PATTERN_BANK *patterns);
    // Swaps in a boss's own combat bank before its reveal (Sigma, from the
    // extra background phase below); bank is the boss's own bank selector,
    // meaningless to a boss that ignores it.
    void (*select_patterns)(
        PATTERN_BANK *patterns, const BOSS_ASSETS *assets, int bank);
    // Disables the tile background and selects patterns before entering
    // (Sigma's bare white room), instead of the ordinary intro box.
    bool extra_background;
    bool music_before;
    bool music_after;
    // Runs the boss's own post-defeat form change, when it has one (Mima);
    // reached through Boss_GetStrategy(stage)->talk.transition by the
    // boss's own update, once it lands.
    BOSS_RESULT (*transition)(
        BOSS_STATE *boss, PATTERN_BANK *patterns, const BOSS_ASSETS *assets,
        const BOSS_MUSIC *music, const TH02_SESSION *session,
        const TH02_INPUT *input);
} BOSS_TALK_HOOKS;

// One boss's lifecycle, calling back into the shared boss state.
typedef struct {
    // Resets the boss's state, once at program start.
    void (*init)(void);
    void (*begin)(
        BOSS_STATE *boss, PATTERN_BANK *patterns, const BOSS_ASSETS *assets,
        const TH02_SESSION *session);
    void (*invalidate)(BOSS_STATE *boss, bool reduce_effects);
    BOSS_RESULT (*update)(
        BOSS_STATE *boss, PATTERN_BANK *patterns, const BOSS_ASSETS *assets,
        const BOSS_MUSIC *music, TH02_SESSION *session,
        const TH02_INPUT *input);
    // Whether a fight ends with the shared post-battle dialogue.
    bool post_dialogue;
    // Optional midboss operations, nullptr when the stage has none.
    bool (*midboss_invalidate)(BOSS_STATE *boss);
    void (*midboss_update)(
        BOSS_STATE *boss, const PATTERN_BANK *patterns, uint8_t rank);
    // The stage's dialogue entrance/reveal hooks; see talk.h.
    BOSS_TALK_HOOKS talk;
} BOSS_STRATEGY;

// Initializes a boss state, with the angle at 0x20.
void Boss_Init(BOSS_STATE *boss);

// Clears only the phase frame, damage, defeat and hit-flash flags.
void Boss_BeginStage(BOSS_STATE *boss);

// Clears a damage counter, then passes the replay hook the smallest damage
// that defeats the boss or advances its phase.
void Boss_ResetDamage(int16_t *damage, int16_t threshold);

// Returns the shot damage inside the box and adds it times multiplier to
// total, wrapping to a signed word.
int16_t Boss_Hit(
    int16_t *total, int16_t left, int16_t top, int16_t width, int16_t height,
    int16_t multiplier, uint8_t bomb_frame_mask);

// Copies bank's slots 128..511 into target, borrowing their pixels, and
// imports the optional palette without showing it.
void Boss_SelectPatterns(
    PATTERN_BANK *target, const PATTERN_BANK *bank, const GFX_COLOR *palette);

// Draws the player with both type-A options, whatever the shot and power.
void Boss_DrawPlayer(const PATTERN_BANK *patterns);

// Draws the stationary two-row dialogue border using cached startup patterns.
void Boss_DrawBorder(const PATTERN_BANK *patterns);

// Draws the summon scene from patterns 128..191.
void Boss_DrawSummon(const PATTERN_BANK *patterns);

// Draws the body's hit flash from 48-pixel masks, ignoring clipping.
void Boss_DrawFlash(
    const PATTERN_BANK *patterns, int16_t sprite, ENTITY_POINT position,
    uint8_t parts, uint8_t height);

// Draws explosion frame 0..57; others draw nothing. Frame zero's side
// clearing ignores X clipping, as retail does.
void Boss_DrawExplosion(
    const PATTERN_BANK *patterns, uint8_t angle, int16_t center_x,
    int16_t center_y, int16_t frame);

// Returns the live boss or midboss state.
const BOSS_STATE *Boss_State(void);

// Initializes the boss state and every landed boss, once per MAIN process.
void Boss_InitFight(void);

// Clears the damage, phase and defeat state at stage entry.
void Boss_BeginFightStage(void);

// Starts the stage's boss; keep the banks and music bound until done.
// Returns true at once when the stage's boss hasn't landed yet.
bool Boss_BeginFight(
    PATTERN_BANK *patterns, const BOSS_ASSETS *assets, const BOSS_MUSIC *music,
    const TH02_SESSION *session, const TH02_INPUT *input);

// Invalidates the background under the stage's boss.
void Boss_InvalidateFight(uint8_t stage, bool reduce_effects);

// Runs one boss frame; WAIT suspends the stage until the boss resumes.
// Finishes at once when the stage's boss hasn't landed yet.
BOSS_RESULT Boss_Update(
    PATTERN_BANK *patterns, const BOSS_ASSETS *assets, const BOSS_MUSIC *music,
    TH02_SESSION *session, const TH02_INPUT *input);

// Runs the post-fight dialogue, if any, without awarding again; returns
// true when done.
bool Boss_EndFight(
    PATTERN_BANK *patterns, const BOSS_ASSETS *assets, const BOSS_MUSIC *music,
    const TH02_SESSION *session, const TH02_INPUT *input);

// Reports whether the stage has a landed midboss.
bool Boss_HasMidboss(uint8_t stage);

// Invalidates the background under the midboss; returns whether it is
// active.
bool Boss_InvalidateMidboss(uint8_t stage);

// Runs one midboss frame.
void Boss_UpdateMidboss(
    const PATTERN_BANK *patterns, uint8_t stage, uint8_t rank);

// Clears dialogue cursors and entrance state at stage entry.
void Boss_BeginTalkStage(void);

// Prepares the dialogue with a one-VSync wait; returns true when ready.
bool Boss_PrepareTalk(const PATTERN_BANK *patterns);

// Runs the stage's pre- or post-fight dialogue through its strategy's talk
// hooks; returns true when done. Skips the dialogue when its stage text or
// strategy is missing (no boss landed on that stage yet).
bool Boss_UpdateTalk(
    BOSS_STATE *boss, PATTERN_BANK *patterns, const BOSS_ASSETS *assets,
    const BOSS_MUSIC *music, const TH02_SESSION *session, bool post,
    const TH02_INPUT *input);

// Returns the lifecycle of the stage's boss, or nullptr when it hasn't
// landed yet; callers must handle a null result without crashing.
const BOSS_STRATEGY *Boss_GetStrategy(uint8_t stage);

// Resets every landed boss module's state, once at program start.
void Boss_InitAllStrategies(void);
