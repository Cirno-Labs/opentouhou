#pragma once

// Holds the counters and flags of the run being played: score, lives,
// bombs, power, graze, point items, rank and the run's choices. Other
// modules read them through g_Session and change them only through the
// verbs below.

#include <stdint.h>

// Names the playable characters, as run.character holds them.
typedef enum {
    CHARACTER_REIMU = 0,
    CHARACTER_MARISA = 1,
    CHARACTER_COUNT = 2,
} CHARACTER;

// Names the two shot types of each character, as run.shot_type holds them.
typedef enum {
    SHOT_TYPE_A = 0,
    SHOT_TYPE_B = 1,
    SHOT_TYPE_COUNT = 2,
} SHOT_TYPE_ID;

// Names the difficulties, as run.difficulty holds them.
typedef enum {
    DIFFICULTY_EASY = 0,
    DIFFICULTY_NORMAL = 1,
    DIFFICULTY_HARD = 2,
    DIFFICULTY_LUNATIC = 3,
    DIFFICULTY_EXTRA = 4,
    DIFFICULTY_COUNT = 5,
} DIFFICULTY;

// Names the stages, as run.stage holds them.
typedef enum {
    STAGE_1 = 1,
    STAGE_2 = 2,
    STAGE_3 = 3,
    STAGE_4 = 4,
    STAGE_5 = 5,
    STAGE_6 = 6,
    STAGE_EXTRA = 7,
} STAGE_NUMBER;

typedef struct {
    struct {
        uint32_t value;
        uint32_t shown; // counts up to value by step a frame
        uint32_t step;
        uint32_t high;
        int8_t next_extend; // index of the next extend score
    } score;

    struct {
        int8_t lives;
        int8_t bombs;
        uint16_t power;
        uint16_t point_items; // this stage
        uint16_t point_items_total;
        int8_t power_item_combo; // power items in a row at full power, up to 30
        int32_t graze; // up to 9999
        int32_t graze_total; // up to 999999
    } player;

    struct {
        int32_t difficulty;
        uint8_t character;
        uint8_t shot_type;
        int32_t stage; // 1 to 6, 7 for the extra stage
        int32_t last_practice_stage;
        uint16_t rng_seed; // the gameplay seed when the stage started
        int32_t progress_frames; // frames the enemy timelines ran outside boss
                                 // fights
        // Hold the lives and bombs that the game started with: a respawn
        // restores the bombs, and the stage clear bonus counts the lives.
        uint8_t start_lives;
        uint8_t start_bombs;
        bool in_practice;
        bool in_replay;
        bool in_demo;
        // The player has no life left: the continue menu is open, or opens
        // at the start of the next calc.
        bool out_of_lives;
        // A stage is open and neither the pause nor the continue menu is.
        // Only the gameplay scene writes it.
        bool playing;
        int32_t stage_frames; // the calcs that the stage has played
        bool stage_cleared; // play reaches the stage by clearing the one before
        bool game_cleared;
    } run;

    // Moves between min and max in hundredths, through sub.
    struct {
        int32_t value;
        int32_t min;
        int32_t max;
        int32_t sub;
    } rank;

    struct {
        int32_t deaths;
        int32_t bombs_used;
        int32_t spell_cards_captured;
        uint8_t continues_used;
    } stats;
} SESSION;

extern const SESSION *const g_Session;

// Zeroes the session.
void Session_Reset(void);

// Replaces the session with state, as a replay stage or a test starts it.
void Session_Restore(const SESSION *state);

// Starts a new game: keeps the chosen lives and bombs as the start
// stock, zeroes the score, power and totals, moves stage 6 and later to
// Extra and sets the high score to 100000.
void Session_StartGame(void);

// Sets the rank and its bounds for the difficulty and zeroes the deaths,
// bombs used and spell cards captured.
void Session_ResetRank(void);

// Starts the next stage: when the one before was cleared, shows the
// whole score; zeroes the sub rank, the stage's point items and graze;
// advances the stage. In practice, gives the stage's start power.
void Session_StartStage(void);

// Moves the next extend past the shown score and resets the rank bounds,
// as a replay stage starts.
void Session_ResumeReplay(void);

// Zeroes the score value, which counts back up to the shown score, and
// clears game_cleared.
void Session_PrepareStage(void);

// Counts the shown score toward the value and grants the extends and
// the high score it reaches. Runs once a gameplay frame.
void Session_CountScore(void);

// Continues the game: counts the continue into the shown and real score
// and restores the start lives and bombs with no power.
void Session_Continue(void);

// Adds points to the score.
void Session_AddScore(int32_t points);

// Shows the whole score at once.
void Session_ShowScore(void);

// Sets the high score the run plays against.
void Session_SetHighScore(uint32_t high);

// Stops all further extends.
void Session_EndExtends(void);

void Session_SetLives(int8_t lives);
void Session_AddLives(int32_t lives);
void Session_LoseLife(void);
void Session_SetBombs(int8_t bombs);
void Session_AddBombs(int32_t bombs);

// Counts bombs used and takes them from the stock.
void Session_AddBombsUsed(int32_t bombs);
void Session_SetPower(uint16_t power);
void Session_SetPowerItemCombo(int8_t combo);

// Counts a point item for the stage and the game.
void Session_AddPointItem(void);

// Counts one graze for the stage and the game, up to their caps.
void Session_AddGraze(void);

void Session_AddDeaths(int32_t deaths);
void Session_AddSpellCardCapture(void);
void Session_AddProgressFrames(int32_t frames);

void Session_SetRank(int32_t rank);

// Adds amount hundredths to the rank, up to rank.max.
void Session_AddRank(int32_t amount);

// Takes amount hundredths from the rank, down to rank.min.
void Session_SubRank(int32_t amount);

void Session_SetDifficulty(int32_t difficulty);
void Session_SetCharacter(uint8_t character);
void Session_SetShotType(uint8_t shot_type);
void Session_SetStage(int32_t stage);

// Sets the stage and remembers it as the last practice stage.
void Session_SetPracticeStage(int32_t stage);
void Session_SetRngSeed(uint16_t seed);
void Session_SetPractice(bool in_practice);
void Session_SetReplay(bool in_replay);
void Session_SetDemo(bool in_demo);
void Session_SetOutOfLives(bool out_of_lives);
void Session_SetPlaying(bool playing);
void Session_SetStageFrames(int32_t frames);

// Records whether play reaches the stage that ends or begins by clearing
// the one before.
void Session_SetStageCleared(bool cleared);
void Session_MarkCleared(void);
