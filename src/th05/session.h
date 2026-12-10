#pragma once

// Holds the resident block that OP, MAIN and MAINE hand to each other.

#include "th05/settings.h"

// Raised once startup completes, before the first scene; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

// The original executables: OP, MAIN and MAINE.
typedef enum {
    PROGRAM_OPENING,
    PROGRAM_MAIN,
    PROGRAM_ENDING,
} PROGRAM_KIND;

typedef enum {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_MIMA,
    CHARACTER_YUUKA,
    CHARACTER_COUNT,
} CHARACTER;

typedef enum {
    STAGE_ONE,
    STAGE_TWO,
    STAGE_THREE,
    STAGE_FOUR,
    STAGE_FIVE,
    STAGE_SIX,
    STAGE_EXTRA,
} STAGE;

// The stages with a recorded score, for the verdict.
#define SESSION_STAGE_SCORES 6

// The attract demos: four stage demos that take turns, then the hidden
// Extra demo.
#define SESSION_DEMO_ROTATION 4
#define SESSION_DEMO_COUNT 5

typedef enum {
    END_SEQUENCE_SCORE = 0x00,
    END_SEQUENCE_IN_GAME = 0x37,
    END_SEQUENCE_EXTRA = 0xfd,
    END_SEQUENCE_BAD = 0xfe,
    END_SEQUENCE_GOOD = 0xff,
} END_SEQUENCE;

typedef struct {
    uint8_t score[8];
    uint16_t stage_frames;
    uint16_t items_spawned;
    uint16_t items_collected;
    uint16_t point_items_collected;
    uint16_t max_point_items_collected;
    uint16_t enemies_gone;
    uint16_t enemies_killed;
    uint32_t slow_frames;
    uint32_t frames;
} RUN_STATISTICS;

// Scores are eight little-endian BCD digits; the first counts the
// continues used.
typedef struct {
    SETTINGS options;
    CHARACTER character;
    STAGE stage;
    STAGE resource_stage;
    STAGE demo_stage;
    uint8_t lives;
    uint8_t bombs;
    uint8_t credit_lives;
    uint8_t credit_bombs;
    uint16_t graze;
    uint8_t misses;
    uint8_t bombs_used;
    // 1 to 4 for the demos, 5 for the hidden Extra demo, 0 in play.
    uint8_t demo;
    uint32_t seed;
    uint8_t score[8];
    uint8_t high_score[8];
    uint8_t stage_scores[SESSION_STAGE_SCORES][8];
    END_SEQUENCE end_sequence;
    RUN_STATISTICS statistics;
    bool logo_shown;
    bool demo_prepared;
} SESSION;

// The session, which only the Session_* verbs change.
extern const SESSION *const g_Session;

// Starts an empty session with the current settings.
void Session_Init(void);

// Raises PROGRAM_EVENT_START with the session.
void Session_Announce(void);

void Session_ApplyOptions(const SETTINGS *settings);
void Session_AdvanceMenuSeed(void);
void Session_MarkLogoShown(void);

// Publishes selection's stage and credit resources while OP stays active,
// and stops the demo rotation. Keeps the previous character, which the
// selection does not read. Preserves the process generator.
void Session_PrepareSelection(bool extra);

// Publishes the selected character before selection's final fade.
void Session_ChooseSelection(CHARACTER character);

// Clear the score, the high score and the stage scores, then start the
// run on the menu seed.
void Session_BeginNormal(CHARACTER character);
void Session_BeginExtra(CHARACTER character);

// Publishes the next demo before entering MAIN: the next of the four in
// turn, or the hidden Extra demo when extra. Clears the score and the high
// score. MAIN's stage stays Stage 1 until Session_InitDemo.
void Session_PrepareDemo(bool extra);

// Ends the demo rotation, as a request for the hidden Extra demo does
// before all four characters cleared the Extra Stage. The next demo is
// the first.
void Session_StopDemos(void);

// Starts a prepared demo on the menu seed.
void Session_BeginDemo(void);

// Clears the run's graze, miss and bomb counts at MAIN entry and marks
// the run in game.
void Session_InitGameplay(void);

// Moves a demo to its recorded stage after MAIN's setup and seeds it with
// the fixed seed 318.
void Session_InitDemo(void);

// Keeps the run's score and statistics when MAIN returns to OP. After
// the Extra demo, the next demo is the first.
void Session_ReturnToOpening(const RUN_STATISTICS *statistics);

// Publishes MAIN's lives and bombs.
void Session_SetResources(uint8_t lives, uint8_t bombs);

// Publishes MAIN's miss and bomb counts.
void Session_RecordPlayerStatistics(uint8_t misses, uint8_t bombs);

// Adds a cleared stage's graze to the run's.
void Session_AddGraze(uint16_t amount);

// Keeps the score at the end of Stages 1 to 6.
void Session_RecordStageScore(const uint8_t score[8]);

// Marks a run that ends in Game Over for MAINE's score route.
void Session_PrepareScore(void);

// Marks a run that reaches an ending after Stage 6, bad when it used a
// continue, or after the Extra Stage.
void Session_PrepareEnding(bool extra, bool continued);

// Moves the run to the next stage after a departure.
void Session_AdvanceStage(void);

// Counts a reached ending as the whole run's stage frames, for the verdict.
void Session_CompleteVerdict(uint16_t stage_frames);
