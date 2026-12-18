#pragma once

#include "th09/side.h"

#include <stdint.h>

// Holds the match being played: what the menus chose, the story's
// opponents, the rounds and wins, the rank and each side's counters, read
// through g_Session and changed only through the verbs below.

// Names the playable characters, in the order of their files.
typedef enum : int32_t {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_SAKUYA,
    CHARACTER_YOUMU,
    CHARACTER_REISEN,
    CHARACTER_CIRNO,
    CHARACTER_LYRICA,
    CHARACTER_MYSTIA,
    CHARACTER_TEWI,
    CHARACTER_YUUKA,
    CHARACTER_AYA,
    CHARACTER_MEDICINE,
    CHARACTER_KOMACHI,
    CHARACTER_EIKI,
    CHARACTER_MERLIN,
    CHARACTER_LUNASA,
    CHARACTER_COUNT,
} CHARACTER;

// Names the difficulties, as run.difficulty holds them.
typedef enum : int32_t {
    DIFFICULTY_EASY,
    DIFFICULTY_NORMAL,
    DIFFICULTY_HARD,
    DIFFICULTY_LUNATIC,
    DIFFICULTY_EXTRA,
    DIFFICULTY_COUNT,
} DIFFICULTY;

// Names the mode, as the original's g_GameManager.mode.
typedef enum : int32_t {
    SESSION_MODE_STORY,
    SESSION_MODE_EXTRA,
    SESSION_MODE_MATCH,
} SESSION_MODE;

// Names who plays each side of a match, as the match menu lists them.
typedef enum : int32_t {
    SESSION_MATCH_HUMAN_VS_HUMAN,
    SESSION_MATCH_HUMAN_VS_COM,
    SESSION_MATCH_COM_VS_HUMAN,
    SESSION_MATCH_COM_VS_COM,
    SESSION_MATCH_NETPLAY,
    SESSION_MATCH_COUNT,
} SESSION_MATCH;

// The story round that a match plays as: one past the last of the story.
#define SESSION_MATCH_ROUND 9

// Names the stage choices of a match that pick no character's stage.
enum : int32_t {
    SESSION_STAGE_EITHER = -1, // the stage of one side's character
    SESSION_STAGE_RANDOM = -2, // the stage of a random open character
};

// Describes an opponent of the story, or the stage of a match. A list of
// them ends with a negative round.
typedef struct {
    int16_t round; // the story round it plays in; SESSION_MATCH_ROUND
    int16_t stage;
    // The opponent's character, or the character whose stage it is.
    int16_t character;
    int16_t intro_script; // the dialogue before the first round
    int16_t win_script; // the dialogue after P1 wins
    int16_t lose_script; // the dialogue after P2 wins
    int16_t bgm;
    int16_t weight; // how likely the round's draw picks it
} SESSION_OPPONENT;

// Holds a side's counters, as the original's GameStats.
typedef struct {
    // P1's lives across the story, up to 7 from extends.
    float lives;
    // Counts in units of ten points.
    struct {
        uint32_t value; // up to 999,999,999
        uint32_t shown; // counts up to value by step a frame
        uint32_t step;
    } score;
    int32_t extends; // given; 99999 once none are left
    uint8_t continues_used;
    float lives_lost; // P1's lives that lost rounds took
} SESSION_STATS;

typedef struct {
    struct {
        SESSION_MODE mode;
        SESSION_MATCH match;
        int32_t difficulty; // a DIFFICULTY
        // By side, P1 and P2: the character, the lives it starts each
        // round with, whether the CPU plays it, and its variant: 1 when
        // focus was held as the character was chosen, which picks the
        // character's other face files.
        int32_t characters[2];
        int32_t lives[2];
        bool cpu[2];
        int32_t variants[2];
        // The SETTINGS_CHARGE that each side plays with: a copy of the
        // settings' as the stage loads, SETTINGS_CHARGE_SLOW for a CPU side.
        int32_t charges[2];
        // The stage that the match select chose: a character's, or one of
        // SESSION_STAGE_EITHER and SESSION_STAGE_RANDOM.
        int32_t stage_choice;
        bool in_replay;
        bool in_demo;
        // P1 lost the story: the continue menu is open, or opens at the
        // start of the next calc. It holds the match.
        bool out_of_lives;
        bool paused;
        // A match is loaded and has not ended. Only the gameplay scene
        // writes it.
        bool playing;
        // The game was continued: since its first stage loaded, and since
        // the stage being played loaded.
        bool continued;
        bool continued_this_stage;
        uint16_t rng_seed; // the seed when the opponent was picked
        uint32_t frames; // the calcs that the round has played
        float timeline_speed; // how far the enemy timelines move a frame
    } run;

    struct {
        int32_t round; // from 0; SESSION_MATCH_ROUND in a match
        bool met[CHARACTER_COUNT]; // the opponents met in this game
        const SESSION_OPPONENT *opponent; // or the stage of a match
        // The CPU level of each side, which the CPU's tables index.
        int32_t cpu_levels[2];
    } story;

    struct {
        int32_t stage; // the stage being played
        int32_t prev_stage; // the stage that the last match played
        int32_t prev_characters[2]; // the characters of the last match
        int32_t rounds_played;
        int32_t wins_needed;
        int32_t wins[2];
        // Set for a side as a boss attack lands on it or it loses the
        // round; holds both sides' players, bullets, enemies and effects
        // until the side's spell card clears it (stateFlags & 0x1800).
        bool held[2];
        // Hold the sides' bullets, enemies and effects; set by ECL.
        bool frozen[2];
    } match;

    // The rank rises by one every interval frames up to max while no
    // dialogue runs, and each round lowers it again.
    struct {
        int32_t value;
        int32_t max;
        uint32_t interval;
        uint32_t frames; // the round's frames outside dialogue
        int32_t tier; // rises every 720 frames, from 2 to 6
        uint32_t tier_frames;
        int32_t cpu; // the CPU level's rank
        // Fills while no round is lost; each 10000 spawns a pair of
        // item enemies.
        int32_t item_gauge;
        int32_t last_item; // the item of the last pair, or -1
        uint32_t clock_frames; // the round's clock
    } rank;

    SESSION_STATS sides[2];
} SESSION;

extern const SESSION *const g_Session;

// Says what a frame of the rank asks of the modules it does not own.
typedef struct {
    // The players' shot levels rise, every 3600 frames.
    bool raise_players;
    // The item of the pair of item enemies to spawn, or -1 for none.
    int32_t item;
} SESSION_RANK_RESULT;

// Empties the session: the story on Easy, Reimu against Marisa.
void Session_Reset(void);

// Replaces the session with state, as a replay round starts it.
void Session_Restore(const SESSION *state);

void Session_SetMode(SESSION_MODE mode);
void Session_SetMatch(SESSION_MATCH match);
void Session_SetDifficulty(int32_t difficulty);
void Session_SetCharacter(SIDE_ID side, int32_t character);
void Session_SetLives(SIDE_ID side, int32_t lives);
void Session_SetCpu(SIDE_ID side, bool cpu);
void Session_SetVariant(SIDE_ID side, int32_t variant);
void Session_SetStageChoice(int32_t stage);
void Session_SetReplay(bool in_replay);
void Session_SetDemo(bool in_demo);
void Session_SetOutOfLives(bool out_of_lives);
void Session_SetPaused(bool paused);
void Session_SetPlaying(bool playing);
void Session_SetRngSeed(uint16_t seed);

// Copies the charge settings that the match plays with; a CPU side, as
// run.cpu says now, charges slowly whatever its setting.
void Session_SetCharges(const int32_t charges[2]);

// Sets the rank of the CPU level, as the CPU does each frame it plays.
void Session_SetCpuRank(int32_t rank);

// Sets the story round; a new game starts at 0.
void Session_SetRound(int32_t round);

// Starts a stage: clears the round's holds and counters, sets the rank's
// tier to 2, empties its item gauge and clock and needs 2 wins in a match,
// else 1. A game that keeps its resources moves the story on a round; one
// that loads them, and every replay, forgets the opponents met.
void Session_StartStage(bool loads);

// Starts a new game's counters: zeroes both sides' stats and gives P1 the
// story's lives, extra_lives + 2, or none outside the story.
void Session_StartGame(int32_t extra_lives);

// Picks the stage and P2's character. In the story it draws an opponent
// of the round from P1's character's list by weight, one not met yet, and
// counts it met; in a match the stage of the choice, drawing a side for
// SESSION_STAGE_EITHER and an open character for SESSION_STAGE_RANDOM.
// Sets the CPU levels for the round.
void Session_PickOpponent(void);

// Zeroes P2's stats, as each story stage does after its pick.
void Session_ResetOpponentStats(void);

// Sets the rank, its interval and its max for the difficulty, the mode
// and the story round, as a stage's loading does.
void Session_ResetRank(void);

// Starts the next round: clears the round's holds and counters and sets
// the rank again by the rounds played, lowered by 8 in a match and by 2
// per round played in the story, and takes 1000 from the item gauge.
void Session_ResetRound(void);

// Takes amount from the item gauge, down to 0, as a boss attack takes 500.
void Session_LowerItemGauge(int32_t amount);

// Lowers the rank for a death: takes 1500 from the item gauge, and lowers
// the tier by 2 above 4, else by 1 above 2.
void Session_LowerRankOnDeath(void);

// Sets P2's CPU level for the story round that starts after a lost one:
// by the rounds played, or the level after the fourth once 4 are played
// on a stage that was continued. Does nothing in a match.
void Session_SetStoryCpuLevel(void);

// Takes a life from P1 and counts it lost, as a story round that P2 wins
// does while P1 has one.
void Session_LoseLife(void);

// Continues the story: counts the continue, zeroes both scores and wins,
// gives P1 the story's lives, extra_lives + 2, again and marks the game
// and the stage as continued. The round starts again apart from this.
void Session_Continue(int32_t extra_lives);

// Counts a round won by side. Returns whether side has won the match.
bool Session_AddRoundWin(SIDE_ID side);

// Moves the rank on a frame while no dialogue runs and no round is lost.
SESSION_RANK_RESULT Session_AdvanceRank(bool dialogue_running);

// Counts each side's shown score toward its value. Runs once a frame.
void Session_CountScore(void);

// Caps each side's score at 999,999,999 tens and shows it in full.
void Session_EndScore(void);

// Adds points to side's score, which counts tens, and drops the remainder.
void Session_AddScore(SIDE_ID side, int32_t points);

// Gives P1 the extend that its shown score has reached: in the story
// every 2,000,000 from 1,000,000, up to 5; in Extra every 500,000, up to
// 8. Returns whether P1 gained a life, which stops at 7.
bool Session_GiveExtend(void);

// Gives P1 no further extends, as winning the story's last round does.
void Session_StopExtends(void);

void Session_SetFrozen(SIDE_ID side, bool frozen);
void Session_SetHeld(SIDE_ID side, bool held);

// Returns whether a side is held: then nothing in the match moves but the
// spell cards, the interface and the shared effects.
bool Session_IsHeld(void);

// Counts the frames of a round.
void Session_AddFrame(void);

// Records the stage and the characters that the match played, as it ends.
void Session_EndMatch(void);
