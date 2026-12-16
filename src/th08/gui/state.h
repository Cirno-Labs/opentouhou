#pragma once

#include "th08/anm.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/chain.h"
#include "stg/msg.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the dialogue scripts (MSG) of a stage and the interface over the
// play area: the boss bar, popups, night clock, stage clear screen and
// loading screen. Timers run at the game speed.

#define GUI_BOX_OPEN_FRAMES 60
#define GUI_TRACK_TITLE_COUNT 4
#define GUI_LOADING_TRAIL_COUNT 8
#define GUI_BOSS_SECTION_COUNT 8
#define GUI_MSG_NONE -1
// Numbers the first script and sprite of times.anm, which show the steps of
// the night.
#define GUI_TIMES_SCRIPT 0x630
// Numbers the sprites and scripts of face ANM face, 0 to 3, which the
// spell card loads and the dialogue shows: the player's two characters,
// then the boss's two.
#define GUI_FACE_FIRST_SPRITE(face) (0x840 + 0x10 * (face))

typedef enum {
    GUI_NOTICE_NONE = 0,
    GUI_NOTICE_FULL_POWER = 1,
    GUI_NOTICE_BORDER_START = 2,
    GUI_NOTICE_CHERRY_MAX = 3,
    GUI_NOTICE_BORDER_BONUS = 4,
    GUI_NOTICE_SPELL_BONUS_FAILED = 5,
    GUI_NOTICE_LAST_SPELL_FAILED = 6,
} GUI_NOTICE;

// Holds a message shown for a while at a fixed place.
typedef struct {
    bool shown;
    TIMER timer;
    int32_t value;
    VEC3 pos;
} GUI_POPUP;

typedef struct {
    int32_t frames; // counts the stage's update calls

    struct {
        int32_t script; // GUI_MSG_NONE while no dialogue runs
        int32_t pc; // the next instruction of script
        TIMER timer;
        int32_t wait_frames; // since the last line of text showed
        // Sets how long a wait runs before the shoot button ends it: 30
        // once a wait ran out, 8 once the button ended one.
        int32_t min_wait_frames;
        // Holds the releases that the script grants the timeline. The
        // timeline does not wait while it is above 0. Counts down each
        // frame.
        uint32_t timeline_release;
        bool skippable; // the skip button fast-forwards the script
        int32_t speaker; // the portrait whose colours MSG_OP_TEXT takes
        bool new_page; // MSG_OP_TEXT clears the second line first
        int32_t next_line; // the line that MSG_OP_TEXT writes next
        int32_t active_portrait; // in front, or -1 for none
        bool text_box_shown;
        // The ending that the player picks after stage 5: 0 for 6A, 1 for
        // 6B.
        uint8_t clear_level;
        ANM_VM portraits[MSG_PORTRAIT_COUNT];
        ANM_VM lines[MSG_LINE_COUNT];
        ANM_VM nameplates[MSG_LINE_COUNT];
    } msg;

    // Holds the boss of the boss bar, which the enemies and their scripts
    // show.
    struct {
        bool present; // stops the spawns of the timeline
        int32_t seconds; // left on the timer
        int32_t lives; // the marks at the left of the bar
        float health; // the life as a fraction of the maximum
        // Hold the bar sections that ECL sets, as fractions of the bar;
        // unused while start is 0. A section shows from end up to start.
        struct {
            float start;
            float end;
            int32_t color;
        } sections[GUI_BOSS_SECTION_COUNT];
    } boss;

    struct {
        ANM_VM tracks[GUI_TRACK_TITLE_COUNT]; // the stage and its songs
        ANM_VM time; // the night's time under the stage title
    } titles;

    ANM_VM clock; // the night clock over the play area
    ANM_VM clock_step; // the steps that a stage clear advances the clock
    ANM_VM lives_bombs_overlay; // over the lives and bombs in a Last Spell
    ANM_VM difficulty;

    // Holds the screen between stages. Each sprite shows while it is not
    // negative.
    struct {
        ANM_VM icon;
        ANM_VM caption;
        ANM_VM bar; // the play area as the last stage ended
        ANM_VM trail[GUI_LOADING_TRAIL_COUNT];
    } loading;

    struct {
        GUI_POPUP bonus; // the bonus of a boss's clear
        GUI_POPUP notice;
        GUI_NOTICE notice_kind;
        GUI_POPUP spell_bonus; // the bonus of a captured spell card
    } popups;

    // Holds the stage clear screen. Its bonuses are in tens of points.
    struct {
        // 0 while hidden, 1 for the frame that adds the total, then 2.
        int32_t shown;
        int32_t total;
        int32_t bonus;
        float power;
        int32_t point_items;
        int32_t graze;
        int32_t time_orbs;
        int32_t clock_step;
        // Hold times of the night in minutes from midnight: as the stage
        // ended, after the clock step, and the time that counts from the
        // first to the second once 60 frames have passed. counted is 0
        // while no stage clear screen shows.
        int32_t start_time;
        int32_t end_time;
        int32_t counted;
        int32_t count_frames;
    } stage_clear;
} GUI;

// Holds what the dialogue and the stage clear screen ask of the scene in
// the current frame.
typedef struct {
    bool stage_cleared; // the stage clear screen shows
    // The stage is over: the game goes on to the next stage, the score
    // entry, the ending or the title.
    bool stage_ended;
} GUI_RESULT;

// Holds the song that the spell card practice plays for the cards up to
// last_card.
typedef struct {
    int32_t last_card;
    int32_t bgm; // the piece the music room lists
    const char *path; // the song file, which names its music track
    int32_t title; // the sprite of the song title, from 3
    bool restarts; // the song starts again at each retry
} GUI_PRACTICE_SONG;

extern const GUI *const g_Gui;

// Adds the update element (priority 15), which runs calc; calc runs
// Gui_Update and applies its result. Adding loads the dialogue file of
// g_Session->run.stage and run.character (none in spell card practice)
// and the stage's text ANM. Except on the next stage, it also resets
// g_Gui and loads front.anm, times.anm and the character's loading ANM;
// on the next stage, it lays the loading bar over the play area. A
// missing file or a dialogue file that Msg_Load rejects fails the add.
RESULT Gui_Register(CHAIN_STATUS (*calc)(void *arg));

// Runs the interface and the dialogue script for a frame. Returns what
// they ask of the scene.
GUI_RESULT Gui_Update(void);

// Removes the update element and releases the dialogue and the stage's
// text ANM. Outside the next stage, also releases the rest.
void Gui_Remove(void);

// Starts dialogue script index of the dialogue file, or the one that
// replaces it: script 10 of stage 5 picks the ending by the clears of
// the shot type (3 once it opens the Extra stage, 2 once it cleared Final
// A, else 1; 1 after a continue), and script 6 and later of stage 6B a
// shorter one once 12 steps of the night have passed. A
// negative index or one past the file is fatal, as it crashes the
// original. Starting turns the bullets into items, kills the enemies
// but the bosses (EnemyPool_ClearForBonus, for no bonus) and collects
// every item; while the dialogue runs, the items keep flying to the player
// unless it is dying.
void Gui_StartMsg(int32_t index);

// Returns whether a dialogue runs.
bool Gui_IsMsgRunning(void);

// Returns whether a dialogue script runs and grants the timeline no
// release.
bool Gui_MsgHoldsTimeline(void);

// Returns whether the skip button may hurry the running dialogue.
bool Gui_IsMsgSkippable(void);

// Returns whether the loading screen is fully up: its icon shows and its
// script waits at a stop. The stage background is not drawn then.
bool Gui_IsLoadingShown(void);

// Lays the loading bar over the play area, as the pause and continue
// menus do when they leave the game.
void Gui_StartLoadingBar(void);

// Copies the name of the stage's boss, or of the practised card's, to
// front.anm's sprite 10, which the boss bar shows at the top left, as the
// original does before the stage's music starts.
void Gui_ShowBossName(void);

// Returns the song of g_Session->run.practice_spell_card, or nullptr
// past the last card.
const GUI_PRACTICE_SONG *Gui_GetPracticeSong(void);

// Shows bonus in popups.spell_bonus until its timer reaches 280.
void Gui_ShowSpellCardBonus(int32_t bonus);

// Shows bonus in popups.bonus until its timer reaches 250.
void Gui_ShowBonusPopup(int32_t bonus);

// Each shows its notice in popups.notice until its timer reaches 180; a
// later notice replaces an earlier one.
void Gui_ShowFullPowerPopup(void);
void Gui_ShowSpellFailedPopup(bool last_spell);

// Each restarts the clock on the hour of g_Session->night.clock: it
// appears, steps to the hour, steps to the end of the night, or hides.
void Gui_StartClock(void);
void Gui_AdvanceClock(void);
void Gui_AdvanceClockToEnd(void);
void Gui_HideClock(void);

// Shows the boss bar for a new boss at full health.
void Gui_ShowBoss(void);

// Lets the boss bar leave.
void Gui_HideBoss(void);

// Shows seconds left on the boss timer.
void Gui_ShowBossSeconds(int32_t seconds);

// Shows the life of the boss, as a fraction of the maximum.
void Gui_ShowBossHealth(float health);

// Shows the number of lives at the left of the boss bar.
void Gui_ShowBossLives(int32_t lives);

// Removes every section of the boss bar.
void Gui_ClearBossSections(void);

// Shows section index of the boss bar from end up to start, as fractions
// of the bar, in color.
void Gui_ShowBossSection(int32_t index, float end, float start, int32_t color);
