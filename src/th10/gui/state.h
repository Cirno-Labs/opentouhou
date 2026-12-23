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
// Numbers the ANM slot of the boss's portraits and title: the first ANM
// that the stage's enemy script loads.
#define GUI_MSG_BOSS_SLOT 9

typedef enum {
    GUI_MSG_SIDE_PLAYER = 0,
    GUI_MSG_SIDE_BOSS = 1,
    GUI_MSG_SIDE_COUNT = 2,
} GUI_MSG_SIDE;

#define GUI_BOSS_SECTION_COUNT 4
#define GUI_BONUS_DIGITS 8

// Holds a mark on the boss's life gauge, at ratio of its full life.
typedef struct {
    float ratio;
    int32_t color;
} GUI_BOSS_SECTION;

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
        // Holds the script after the last one started, or 0 once one
        // ended; the boss bar reads it.
        int32_t progress;
        ANM_ID portraits[GUI_MSG_SIDE_COUNT];
        ANM_ID text_box;
        ANM_ID lines[2];
        ANM_ID boss_title;
    } msg;
    // What the boss's scripts show: its lives, the marks on its life gauge
    // and the seconds left on its timer, up to 99.
    int32_t boss_lives;
    GUI_BOSS_SECTION boss_sections[GUI_BOSS_SECTION_COUNT];
    int32_t boss_seconds;
    // The spell card's bonus caption with its digits from the highest, or
    // the caption of a failed card.
    ANM_ID caption;
    ANM_ID bonus_digits[GUI_BONUS_DIGITS];
    // Counts the dialogues that started, which pick the boss's name and
    // the Extra stage's spell backgrounds; no dialogue runs yet.
    int32_t stage_progress;
} GUI;

// Holds what the dialogue script asks of the stage in the current frame.
typedef struct {
    bool stage_cleared; // GUI_MSG_OP_STAGE_CLEAR ran: the stage is cleared
    bool msg_ended; // the script reached its GUI_MSG_OP_END
} GUI_RESULT;

extern const GUI *const g_Gui;

// Adds the update element (priority 24), which runs Gui_Update. Adding
// loads front.anm, the stage's logo ANM and the dialogue file of
// g_Session's stage and character, sets up the panel from g_Session, and
// spawns the frame around the play area, the stage logo (a practice run
// spawns a caption instead), the first stage's caption before any extend or
// continue, and the difficulty caption on layer 15. A missing file or a
// dialogue file that GuiMsg_Load rejects fails the add.
RESULT Gui_Register(void);

// Steps the panel a frame: shows the lives, power and faith, and lets the
// score shown climb to the score, which raises the high score once past
// it and gives the extends that it reaches outside practice. Then runs
// the dialogue script for a frame, from the instruction whose frame its
// timer reached: a wait holds it until the shoot or confirm button, or the
// skip button of a skippable script. Once the script ends, removes its
// sprites. Returns what the script asks of the stage.
GUI_RESULT Gui_Update(void);

// Removes the update element and frees the dialogue file.
void Gui_Remove(void);

// Starts script index of the dialogue file, with its two text lines. A
// negative index or one past the file fails.
RESULT Gui_StartMsg(int32_t index);

// Returns whether a dialogue script runs.
bool Gui_IsMsgRunning(void);

// Shows the full power banner in place of the last banner.
void Gui_ShowFullPowerBanner(void);

// Shows lives of the boss.
void Gui_ShowBossLives(int32_t lives);

// Removes every mark of the boss's life gauge.
void Gui_ClearBossSections(void);

// Shows mark index of the boss's life gauge at ratio of its full life, in
// color.
void Gui_ShowBossSection(int32_t index, float ratio, int32_t color);

// Shows seconds left on the boss's timer.
void Gui_ShowBossSeconds(int32_t seconds);

// Shows the spell card bonus caption with bonus in eight digits, the
// leading zeros hidden, in place of the last caption.
void Gui_ShowSpellCardBonus(int32_t bonus);

// Shows the caption of a failed spell card in place of the last caption.
// Takes no last_spell flag: the game has no last spells.
void Gui_ShowSpellFailedPopup(void);
