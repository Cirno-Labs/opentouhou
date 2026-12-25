#include "th10/scenes/game_over.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/game_time.h"
#include "th10/progress.h"
#include "th10/scenes/gameplay.h"
#include "th10/scenes/scores.h"
#include "th10/session.h"
#include "th10/sound.h"

#include <string.h>

// Is the original's menu task's (0x00422A90): after the secondary sprites
// step, so that what the menu sends them shows from the next calc.
#define M_CALC_PRIORITY 9
// Is front.anm's slot, as th10/loading loads it.
#define M_FRONT_SLOT 6
#define M_LAYER 15
#define M_BACKGROUND_SCRIPT 128
#define M_CAPTURE_SCRIPT 0
// Names the child of the background that shows the first row as chosen.
#define M_FIRST_ROW_CHILD 124
// Name the interrupts of the background.
#define M_CHOSEN_INTERRUPT 6
#define M_CONFIRM_INTERRUPT 2
#define M_ROWS_INTERRUPT 3
#define M_FIRST_ROW_INTERRUPT 7
#define M_CLOSE_INTERRUPT 1
#define M_RESULT_BGM 17

#define M_WAIT_FRAMES 10
#define M_LEAVE_FRAMES 12

typedef enum {
    M_CONTINUE = 0,
    M_SAVE_REPLAY = 1,
    M_TITLE = 2,
    M_ROW_COUNT = 3,
} M_ROW;

typedef enum {
    M_WAITING, // for ok, under the result
    M_SCORING, // before the score entry opens
    M_ENTERING, // while the score entry is open
    M_CHOOSING,
    M_SAVING, // while the replay save is open
    M_LEAVING,
} M_PHASE;

typedef struct {
    M_PHASE phase;
    int32_t frames; // since the phase began
    int32_t row; // an M_ROW
    ANM_ID capture;
    ANM_ID background;
    bool continues; // a continue for M_End to count; M_Begin clears it
} M_GAME_OVER;

static M_GAME_OVER m_GameOver;

static void M_SetPhase(const M_PHASE phase)
{
    m_GameOver.phase = phase;
    m_GameOver.frames = 0;
}

static void M_InterruptChild(const int32_t child, const int16_t interrupt)
{
    const ANM_FILE *const file = Anm_GetFile(M_FRONT_SLOT);
    ANM_VM *vm = Anm_Find(m_GameOver.background);
    if (file == nullptr || child >= file->script_count) {
        return;
    }
    for (; vm != nullptr; vm = vm->next_child) {
        if (vm->script == &file->scripts[child]) {
            vm->pending_interrupt = interrupt;
            return;
        }
    }
}

// Shows or hides the background and its children.
static void M_ShowBackground(const bool visible)
{
    ANM_VM *vm = Anm_Find(m_GameOver.background);
    for (; vm != nullptr; vm = vm->next_child) {
        vm->visible = visible;
    }
}

// Shows the rows with the cursor on row.
static void M_ShowRows(const int32_t row)
{
    m_GameOver.row = row;
    Anm_Interrupt(m_GameOver.background, M_ROWS_INTERRUPT);
    Anm_Interrupt(
        m_GameOver.background, (int16_t)(M_FIRST_ROW_INTERRUPT + row));
    M_SetPhase(M_CHOOSING);
}

// Copies the play area into the capture sprite, which keeps it behind the
// menu.
static void M_StartCapture(void)
{
    m_GameOver.capture = Anm_Spawn(
        ANM_SPAWN_SECONDARY_BACK, ASCII_CAPTURE_SLOT, M_CAPTURE_SCRIPT,
        M_LAYER);
    const ANM_VM *const vm = Anm_Find(m_GameOver.capture);
    if (vm == nullptr || vm->sprite_data == nullptr) {
        return;
    }
    const ANM_SPRITE *const sprite = vm->sprite_data;
    const GFX_RECT source = { 32, 16, 384, 448 };
    const GFX_RECT dest = {
        (int32_t)sprite->x0,
        (int32_t)sprite->y0,
        (int32_t)sprite->width,
        (int32_t)sprite->height,
    };
    Anm_RequestScreenCopy(sprite->texture, source, dest);
}

// Shows the rows once the score entry has closed: with the cursor on
// continue when it entered the score, else on return to title.
static void M_UpdateEntering(void)
{
    if (Scene_IsOpen(SCENE_SCORE_ENTRY)) {
        return;
    }
    M_ShowBackground(true);
    M_ShowRows(g_ScoresBoard->entry >= 0 ? M_CONTINUE : M_TITLE);
}

static void M_SaveReplay(void)
{
    M_InterruptChild(M_FIRST_ROW_CHILD + M_SAVE_REPLAY, M_CHOSEN_INTERRUPT);
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_ShowBackground(false);
    M_SetPhase(M_SAVING);
    Scene_Notify(SCENE_EVENT_OPEN_REPLAY_SAVE);
}

static void M_UpdateChoosing(void)
{
    const int32_t previous = m_GameOver.row;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        m_GameOver.row = (m_GameOver.row + M_ROW_COUNT - 1) % M_ROW_COUNT;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        m_GameOver.row = (m_GameOver.row + 1) % M_ROW_COUNT;
    }
    if (m_GameOver.row != previous) {
        Anm_Interrupt(
            m_GameOver.background,
            (int16_t)(M_FIRST_ROW_INTERRUPT + m_GameOver.row));
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (m_GameOver.row == M_SAVE_REPLAY) {
            M_SaveReplay();
            return;
        }
        M_InterruptChild(
            M_FIRST_ROW_CHILD + m_GameOver.row, M_CHOSEN_INTERRUPT);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        if (m_GameOver.row == M_TITLE) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
        }
        M_SetPhase(M_LEAVING);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        if (m_GameOver.row != M_TITLE) {
            m_GameOver.row = M_TITLE;
            Anm_Interrupt(
                m_GameOver.background,
                (int16_t)(M_FIRST_ROW_INTERRUPT + M_TITLE));
        }
    }
}

// Shows the rows again once the replay save has closed, with the cursor
// still on save replay. They take input from the next calc on.
static void M_UpdateSaving(void)
{
    if (Scene_IsOpen(SCENE_REPLAY_SAVE)) {
        return;
    }
    M_ShowBackground(true);
    Anm_Interrupt(
        m_GameOver.background,
        (int16_t)(M_FIRST_ROW_INTERRUPT + M_SAVE_REPLAY));
    M_SetPhase(M_CHOOSING);
}

// Plays the stage again. A continue after the run's first stage counts,
// as the stage starts: the original counts it in the main mode that the
// menu sets.
static void M_Continue(void)
{
    SCENE_EVENT_START_ARGS start = g_Gameplay->start;
    m_GameOver.continues = g_Session->run.stage != start.stage;
    start.stage = g_Session->run.stage;
    Scene_NotifyWith(SCENE_EVENT_RETRY, &start, sizeof(start));
}

// Closes the rows as the original does (0x00423510): the background and
// the capture take their close interrupt and fade out over the scene that
// comes next, rather than going at once.
static void M_Close(void)
{
    Anm_Interrupt(m_GameOver.background, M_CLOSE_INTERRUPT);
    Anm_Interrupt(m_GameOver.capture, M_CLOSE_INTERRUPT);
    m_GameOver.background = 0;
    m_GameOver.capture = 0;
}

// Moves on to the chosen row's scene as the rows close. The original's
// menu sets the main mode then, and its main task, which runs first in a
// calc, switches to it as the next calc begins, as the scene switch does.
static void M_Leave(void)
{
    if (m_GameOver.row == M_CONTINUE) {
        M_Continue();
    } else {
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_GameOver, 0, sizeof(m_GameOver));
    M_StartCapture();
    m_GameOver.background = Anm_Spawn(
        ANM_SPAWN_SECONDARY_BACK, M_FRONT_SLOT, M_BACKGROUND_SCRIPT, M_LAYER);
    Sound_PlayMusic("bgm/th10_17.wav");
    Progress_MarkBgmHeard(M_RESULT_BGM);
    GameTime_Resume();
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    switch (m_GameOver.phase) {
    case M_WAITING:
        if (m_GameOver.frames >= M_WAIT_FRAMES
            && Buttons_IsPressed(BUTTONS_MASK_ok)) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
            Anm_Interrupt(m_GameOver.background, M_CONFIRM_INTERRUPT);
            M_SetPhase(M_SCORING);
            return CHAIN_CONTINUE;
        }
        break;
    case M_SCORING:
        if (m_GameOver.frames >= M_WAIT_FRAMES) {
            M_SetPhase(M_ENTERING);
            Scene_Notify(SCENE_EVENT_ENTER_SCORE);
            M_ShowBackground(g_ScoresBoard->entry < 0);
            return CHAIN_CONTINUE;
        }
        break;
    case M_ENTERING:
        M_UpdateEntering();
        break;
    case M_CHOOSING:
        M_UpdateChoosing();
        break;
    case M_SAVING:
        M_UpdateSaving();
        break;
    case M_LEAVING:
        if (m_GameOver.frames >= M_LEAVE_FRAMES) {
            M_Close();
            M_Leave();
        }
        break;
    }
    m_GameOver.frames++;
    return CHAIN_CONTINUE;
}

static void M_End(const SCENE to)
{
    Anm_Remove(&m_GameOver.background);
    Anm_Remove(&m_GameOver.capture);
    if (m_GameOver.continues) {
        Session_Continue();
    }
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
