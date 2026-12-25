#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"
#include "th10/gui/msg.h"

#include "core/base/result.h"

#include <stdint.h>

// Runs the side panel (score, high score, lives, power and faith with its
// gauge) and the frame around the play area, from g_Session, and the
// stage's dialogue scripts.

#define GUI_SLOT 6 // front.anm
#define GUI_LOGO_SLOT 0x1c // the stage's logo ANM

typedef enum {
    GUI_MSG_SIDE_PLAYER = 0,
    GUI_MSG_SIDE_BOSS = 1,
    GUI_MSG_SIDE_COUNT = 2,
} GUI_MSG_SIDE;

#define GUI_BOSS_SECTION_COUNT 4
#define GUI_BOSS_LIVES_MAX 10 // the stars beside the boss's name
#define GUI_BONUS_DIGITS 8

// Holds a mark on the boss's life gauge, at ratio of its full life.
typedef struct {
    float ratio;
    int32_t color;
} GUI_BOSS_SECTION;

// Holds the marker under boss 0.
typedef struct {
    bool shown;
    float x; // in the play area
    // Holds the life left above the next interrupt's. The marker blinks
    // faster as it falls.
    int32_t life_to_interrupt;
    bool spell_card; // a spell card is active
    int32_t pace; // counts up as the marker blinks faster, from 0 to 3
} GUI_BOSS_MARKER;

typedef struct {
    // Follows g_Session->score.value: climbs by at least a 32nd of the
    // difference a frame, at most 580958, in units of ten points.
    int32_t displayed_score;
    int32_t score_velocity;
    // The high score of the last frame, tracked from frame 20 on.
    int32_t previous_high_score;
    FRAME_TIMER timer; // counts the frames since the stage loaded
    ANM_ID banner; // the extend or full power banner, 0 for none
    struct {
        // Points to the running script, or holds nullptr while none runs.
        const GUI_MSG_SCRIPT *script;
        int32_t index; // of the running script
        int32_t pc; // the next instruction of script
        FRAME_TIMER timer;
        FRAME_TIMER wait; // the frames left of a wait
        // Counts down the frames that the script releases the timeline
        // for.
        int32_t release_frames;
        bool skippable; // the skip button fast-forwards the script
        bool second_line_next; // GUI_MSG_OP_TEXT writes the second line next
        GUI_MSG_SIDE speaker; // whose color and place the lines take
        // Holds the script after the last one started, or what an
        // enemy's script set, or 0 once a script ended or a stage loaded,
        // as the original's 0x00474c84: the boss bar picks its name from
        // it, the Extra stage its spell backgrounds.
        int32_t progress;
        ANM_ID portraits[GUI_MSG_SIDE_COUNT];
        ANM_ID text_box;
        ANM_ID lines[2];
        ANM_ID boss_title;
    } msg;
    // Holds boss 0 as the enemies and their scripts show it, and what
    // Gui_Update makes of it.
    struct {
        bool present; // Gui_ShowBoss sets, Gui_HideBoss clears
        float health; // Gui_ShowBossHealth: a fraction of the full life
        float gauge; // Gui_Update: climbs to health by a 40th a frame
        int32_t lives; // Gui_ShowBossLives
        // Gui_ShowBossSection; Gui_Update clears them while no boss shows.
        GUI_BOSS_SECTION sections[GUI_BOSS_SECTION_COUNT];
        int32_t seconds; // Gui_ShowBossSeconds, up to 99; -1 until a timer runs
        int32_t shown_seconds; // Gui_Update: on the timer, -1 for none
        ANM_ID name; // Gui_Update
        ANM_ID stars[GUI_BOSS_LIVES_MAX]; // Gui_Update: one per life
        bool dimmed; // Gui_Update: the player stands under the name
        GUI_BOSS_MARKER marker; // Gui_ShowBossMarker, Gui_HideBossMarker
    } boss;
    // The spell card's bonus caption with its digits from the highest, the
    // caption of a failed card, or the stage clear's, which a next stage
    // keeps, all in the original's 0x9e14.
    ANM_ID caption;
    ANM_ID bonus_digits[GUI_BONUS_DIGITS];
    // A clear of stage 6 outside replays fades the screen out and counts
    // the frames up to the ending, as the original's 0x9ecc.
    struct {
        bool pending;
        int32_t frames;
    } ending;
} GUI;

// Holds what the dialogue script asks of the stage in the current frame.
typedef struct {
    bool stage_cleared; // GUI_MSG_OP_STAGE_CLEAR ran: the stage is cleared
    bool msg_ended; // the script reached its GUI_MSG_OP_END
} GUI_RESULT;

extern const GUI *const g_Gui;

// Adds the update element (priority 24), which runs Gui_Update. Adding
// loads front.anm, the stage's logo ANM and the dialogue file of
// g_Session's stage and character and sets up the panel from g_Session. A
// missing file or a dialogue file that GuiMsg_Load rejects fails the add.
RESULT Gui_Register(void);

// Lets the score shown climb to the score a frame, which raises the high
// score once past it and gives the extends that it reaches outside
// practice. The gameplay runs it in its update (priority 10), before the
// player and the enemies score that frame, as the original's (0x00418190)
// does.
void Gui_UpdateScore(void);

// Counts a frame of the wait after a stage 6 clear, which goes on to the
// ending 120 frames after the clear. Then steps the panel a frame: shows
// the lives, power, faith and the score shown. Then runs the dialogue
// script for a frame, from the instruction whose frame its timer reached:
// a wait holds it until the shoot or confirm button, or the skip button of
// a skippable script. Once the script ends, removes its sprites. Returns
// what the script asks of the stage.
GUI_RESULT Gui_Update(void);

// Frees the parts of the interface that a cleared stage owns: its logo
// ANM, its dialogue file and the sprites of a dialogue still running. The
// rest stays for the next stage.
void Gui_EndStage(void);

// Loads the interface of a next stage after Gui_EndStage: the logo ANM and
// the dialogue file of g_Session's stage, and counts the stage's frames
// from 0. The score, the panel and the stage clear caption go on. Fails as
// Gui_Register does.
RESULT Gui_LoadStage(void);

// Spawns the captions of a stage on layer 15, as the stage's first calc
// does (0x00413bc0 from 0x00418190): the frame around the play area once
// for the run, the stage logo (a practice run spawns a caption instead),
// the first stage's caption outside replays before any continue, the
// difficulty caption, which blinks at the top of the play area unless a
// cleared stage led to this one (the original's word 0x00491fc4, which
// only its next stage mode clears), and the difficulty label.
void Gui_StartStage(void);

// Sends the caption, and its children, interrupt 1, which ends it, as a
// next stage starts: the stage clear's, or a spell card's.
void Gui_EndCaption(void);

// Removes the update element, every sprite of front.anm, the frame
// among them, as the original's interface does as it goes (0x004145f0),
// and frees the dialogue file and the stage's logo ANM, whose captions
// end with it.
void Gui_Remove(void);

// Starts script index of the dialogue file, with its two text lines, and
// makes index + 1 the hints' base until the script ends. A negative index
// or one past the file fails.
RESULT Gui_StartMsg(int32_t index);

// Sets the progress the boss bar and the Extra stage read, and makes it
// the hints' base, as an enemy's script does.
void Gui_SetProgress(int32_t progress);

// Returns whether a dialogue script runs.
bool Gui_IsMsgRunning(void);

// Returns whether the faith gauge over the player may show: no boss is
// up, no dialogue runs and no menu is open over gameplay (0x00426360).
bool Gui_ShowsPlayerGauge(void);

// Shows the full power banner in place of the last banner.
void Gui_ShowFullPowerBanner(void);

// Shows the extend banner in place of the last banner.
void Gui_ShowExtendBanner(void);

// Shows lives of the boss.
void Gui_ShowBossLives(int32_t lives);

// Removes every mark of the boss's life gauge.
void Gui_ClearBossSections(void);

// Shows mark index of the boss's life gauge at ratio of its full life, in
// color.
void Gui_ShowBossSection(int32_t index, float ratio, int32_t color);

// Shows seconds left on the boss's timer.
void Gui_ShowBossSeconds(int32_t seconds);

// Shows the boss's name, gauge and timer for a new boss 0 at full health.
// Gui_Update then fills the gauge, shows the name and the stars of its
// lives, runs its timer and moves its marker.
void Gui_ShowBoss(void);

// Shows no boss 0: Gui_Update lets the name go and empties the gauge and
// its marks.
void Gui_HideBoss(void);

// Shows the life of boss 0, as a fraction of its full life.
void Gui_ShowBossHealth(float health);

// Shows the marker under boss 0 at x in the play area. It blinks faster as
// life_to_interrupt, the life left above the next interrupt's, falls, on
// the thresholds of a spell card while spell_card is set.
void Gui_ShowBossMarker(float x, int32_t life_to_interrupt, bool spell_card);

// Hides the marker under boss 0.
void Gui_HideBossMarker(void);

// Shows the spell card bonus caption with bonus in eight digits, the
// leading zeros hidden, in place of the last caption.
void Gui_ShowSpellCardBonus(int32_t bonus);

// Shows the caption of a failed spell card in place of the last caption.
// Takes no last_spell flag: the game has no last spells.
void Gui_ShowSpellFailedPopup(void);
