#pragma once

#include "th08/anm.h"
#include "th08/saves.h"
#include "th08/scene.h"

#include <stdint.h>

// Runs the calcs of the result scene: its menus, the name entry and the
// replay save menu, and loads and saves score.dat.

#define SCORES_SPRITE_COUNT 0x48
#define SCORES_TEXT_SPRITE_COUNT 0x1c
#define SCORES_SPELL_LIST_COUNT 6
#define SCORES_PANEL_SPRITE 0x28 // shows the high scores or the spell cards
#define SCORES_SLOT_FRAME_SPRITE 0x31
#define SCORES_SLOT_HEADER_SPRITE 0x37
#define SCORES_SLOT_SPRITE 0x38
#define SCORES_STATISTICS_SPRITE 0x47
#define SCORES_STATS_TEXT_COUNT 0x14
#define SCORES_SPELL_PAGE_SIZE 10
#define SCORES_SPELL_HEADER_TEXT 10
#define SCORES_ALPHABET_SIZE 0x60
#define SCORES_NAME_LENGTH 8

// Names the states of the board, as the original numbers them.
typedef enum {
    SCORES_STATE_OPEN_MENU = 0,
    SCORES_STATE_MENU = 1,
    SCORES_STATE_LEAVE = 2,
    SCORES_STATE_SCORE_DIFFICULTY = 3,
    SCORES_STATE_SCORE_SHOT = 4,
    SCORES_STATE_SCORES = 5,
    SCORES_STATE_SPELL_LIST = 6,
    SCORES_STATE_SPELL_SHOT = 7,
    SCORES_STATE_SPELL_CARDS = 8,
    SCORES_STATE_NAME_ENTRY = 9,
    SCORES_STATE_REPLAY_PROMPT = 10,
    SCORES_STATE_REPLAY_REFUSED = 11,
    SCORES_STATE_REPLAY_SLOTS = 12,
    SCORES_STATE_REPLAY_NAME = 13,
    SCORES_STATE_REPLAY_OVERWRITE = 14,
    SCORES_STATE_STATISTICS = 15,
    SCORES_STATE_STATISTICS_LEAVE = 16,
    SCORES_STATE_PLAY_STATS_OPEN = 19,
    SCORES_STATE_PLAY_STATS = 20,
    SCORES_STATE_PLAY_STATS_CLOSE = 21,
} SCORES_STATE;

// Holds the board of the result scene.
typedef struct {
    bool score_loaded;
    int32_t frame;
    SCORES_STATE state;
    // Counts the calcs of a column of choices: while sub_state is 0 the
    // column opens, then it takes input.
    int32_t sub_state;
    int32_t sub_frames;
    int32_t cursor;
    int32_t replay_slot;
    int32_t char_index;
    // Holds the shot whose spell cards show, chosen with up and down,
    // SCORE_ALL_SHOTS for every shot.
    int32_t spell_shot;
    int32_t shown_spell_shot;
    bool spell_rows_sliding;
    int32_t shot; // the shot whose high scores show, or -1
    int32_t spell_page; // the page of spell cards rendered, or -1
    int32_t difficulty;
    int32_t spell_list;
    int32_t unlock_progress;
    bool name_entry_at_end; // score.dat holds a last name
    bool leaving_spell_cards;
    uint8_t name[12];
    int32_t captured_counts[SCORES_SPELL_LIST_COUNT][SCORE_SHOT_SLOT_COUNT];
    uint8_t shown_run_seconds;
    // Holds each list of spell cards; the last holds every card.
    int16_t spell_lists[SCORES_SPELL_LIST_COUNT][SPELL_CARD_COUNT];
    int32_t spell_list_sizes[SCORES_SPELL_LIST_COUNT];
    ANM_VM sprites[SCORES_SPRITE_COUNT];
    ANM_VM text_sprites[SCORES_TEXT_SPRITE_COUNT];
    ANM_VM divider;
    HIGH_SCORE_LIST scores[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    // Points at the entry being named in its list, or at entry when it
    // ranks below the tenth.
    HIGH_SCORE *named;
    HIGH_SCORE entry;
    LAST_NAME last_name;
    SAVED_REPLAY slots[SAVED_REPLAY_SLOT_COUNT];
    char replay_date[6];
    uint32_t replay_score;
} SCORES_BOARD;

extern const SCORES_BOARD *const g_ScoresBoard;

// Holds the glyphs of the name entry grid, 16 to a row. The last two cells
// stand for a space and for the end of the name.
extern const char g_ScoresNameAlphabet[SCORES_ALPHABET_SIZE + 1];

// Opens the score browser at calc priority 0x10 and draw priority 0x12.
// Loads the high score lists and the last name of score.dat as it begins,
// and saves score.dat as it ends, with two draws from the gameplay RNG.
// Reports failure when an image fails to load.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Opens the name entry after a game as g_SceneScoreBrowse opens, or after
// a practice keeps a better practice score and opens the replay save menu.
// A game in a replay or with the score disabled names no score and puts
// back its spell cards. Throws the run's replay away as it ends.
extern const SCENE_STRATEGY g_SceneScoreEntry;

// Returns the slowdown of the run in percent, from the frame counts of
// th08/saves.
float Scores_GetSlowdown(void);

// Returns the position that the next byte of a name goes to. A cursor at
// the end of the name replaces the last byte.
int32_t Scores_GetNamePosition(void);
