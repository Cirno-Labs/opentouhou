#pragma once

#include "th09/anm.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the match dialogue: the MSG scripts of the characters' files, in
// which both sides' portraits speak. A script also brings the players in
// and scores the round. Timers run at the game speed.

#define GUI_MSG_NONE -1
#define GUI_MSG_LINE_COUNT 2
// Two sprites for each of four faces: P1, P2 and two story faces.
#define GUI_MSG_PORTRAIT_COUNT 8
// The text box opens over this many frames; the skip button hurries it.
#define GUI_MSG_BOX_FRAMES 60

// Selects what a dialogue instruction does at its frame. The opcodes
// missing from the list do nothing.
typedef enum {
    GUI_MSG_OP_END = 0,
    GUI_MSG_OP_PORTRAIT_SCRIPT = 1,
    GUI_MSG_OP_PORTRAIT_SPRITE = 2,
    GUI_MSG_OP_LINE = 3,
    GUI_MSG_OP_WAIT = 4,
    GUI_MSG_OP_INTERRUPT = 5,
    GUI_MSG_OP_RELEASE_TIMELINE = 6,
    GUI_MSG_OP_SONG = 7, // -1 stops the music
    GUI_MSG_OP_NAMEPLATE = 8,
    GUI_MSG_OP_ROUND_BONUS = 9,
    GUI_MSG_OP_HALT = 10,
    GUI_MSG_OP_NEXT_SCENE = 11,
    GUI_MSG_OP_FADE_OUT_MUSIC = 12,
    GUI_MSG_OP_SKIPPABLE = 13,
    GUI_MSG_OP_FADE_OUT_SCREEN = 14,
    GUI_MSG_OP_SPEAKER = 15, // a face speaks; sets the sprite of each side
    GUI_MSG_OP_TEXT = 16, // the speaker's next line
    GUI_MSG_OP_SPEAKER_SPRITE = 17, // a face speaks; sets its sprite
    GUI_MSG_OP_TEXT_BOX = 18,
    GUI_MSG_OP_ENTER = 23, // brings the player of a side in
    GUI_MSG_OP_OPEN_BOX = 24,
    GUI_MSG_OP_ROUND_SIGN = 25, // both sides' sign that the round starts
    GUI_MSG_OP_SET_SPEAKER = 26, // the colours of the next lines
    GUI_MSG_OP_STAGE_LABEL = 28, // both stages run on from a label
} GUI_MSG_OP;

// Says where the match goes once a dialogue or a round ends.
typedef enum {
    GUI_NEXT_NONE = 0,
    GUI_NEXT_STAGE, // the story's next stage
    GUI_NEXT_ENDING,
    GUI_NEXT_REPLAY_END, // a replay of the story's last stage ends
    GUI_NEXT_CONTINUE, // P1 lost: the continue menu opens
    GUI_NEXT_MATCH_OVER, // the menu after a match opens
} GUI_NEXT;

typedef struct {
    int32_t script; // GUI_MSG_NONE while no dialogue runs
    SIDE_ID side; // whose file the script is of; faces 0 and 1 swap for P2
    int32_t pc; // the next instruction of script
    TIMER timer;
    int32_t wait_frames; // since the last line of text showed
    // Sets how long a wait runs before the shoot button ends it: 6 at the
    // start, 30 once a wait ran out, 8 once the button ended one.
    int32_t min_wait_frames;
    // Counts up from 1 while the text box opens; 0 before the script
    // opens it.
    int32_t box_frames;
    // Holds the releases that the script grants the timelines. Counts
    // down each frame.
    uint32_t timeline_release;
    bool skippable; // the skip button fast-forwards the script
    bool text_box_shown;
    int32_t speaker; // the face whose colours the text takes
    bool new_page; // GUI_MSG_OP_TEXT clears the second line first
    // The next text slot; slot 2 writes into the nameplate.
    int32_t next_line;
    int32_t active_portrait; // in front, or -1 for none
    ANM_VM portraits[GUI_MSG_PORTRAIT_COUNT];
    ANM_VM lines[GUI_MSG_LINE_COUNT];
    ANM_VM nameplate;
} GUI_MSG;

extern const GUI_MSG *const g_GuiMsg;

// Loads the dialogue: in the story P1's character's file, in a match
// both sides' match files, P2's for the scripts of SIDE_P2. A missing
// file or one whose scripts run past it fails.
RESULT Gui_LoadMsg(void);

// Frees the dialogue files and stops the dialogue.
void Gui_FreeMsg(void);

// Starts script index of side's file. A script past the file is fatal.
void Gui_StartMsg(SIDE_ID side, int32_t index);

// Starts a script of side's file drawn by weight among the ten for the
// other side's character, else among scripts 210 to 219, else 210. Each
// draw takes a number from the gameplay generator.
void Gui_StartRandomMsg(SIDE_ID side);

// Runs the dialogue up to the current frame and steps its sprites.
// Returns where the match goes, as GUI_MSG_OP_NEXT_SCENE says.
GUI_NEXT Gui_RunMsg(void);

// Returns whether a dialogue runs.
bool Gui_IsMsgRunning(void);
