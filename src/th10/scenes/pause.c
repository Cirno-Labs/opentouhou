#include "th10/scenes/pause.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/scenes/gameplay.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/utils.h"

#include <string.h>

// Is the original's menu task's (0x00422A90), which also runs the game
// over: after the scene element, so that what the menu asks for applies
// as the next calc begins.
#define M_CALC_PRIORITY 9
#define M_LAYER 15 // of the menu's sprites
#define M_BACKGROUND_SCRIPT 121 // the menu's background in front.anm
#define M_QUIT_CHILD 116 // the background's child that confirms a return
#define M_RETRY_CHILD 117 // the background's child that confirms a retry
#define M_YES_CHILD 119 // the background's child that confirms a yes
#define M_NO_CHILD 120 // the background's child that confirms a no
#define M_MENU_INTERRUPT 7 // highlights entry 0; entry n takes 7 + n
#define M_QUESTION_INTERRUPT 14 // shows the question
#define M_ANSWER_INTERRUPT 15 // highlights answer 0; answer n takes 15 + n
#define M_CHOSEN_INTERRUPT 6 // marks a child as chosen
#define M_CLOSE_INTERRUPT 1 // closes the background
#define M_OPEN_FRAMES 10 // until the menu takes input
#define M_QUESTION_FRAMES 20 // after a choice, until the question shows
#define M_ANSWER_FRAMES 30 // after a choice, until the answers take input
#define M_RESOLVE_FRAMES 20 // after an answer, until it applies
#define M_CLOSE_FRAMES 12 // after the close, until the menu ends

typedef enum {
    M_RESUME = 0,
    M_QUIT = 1,
    M_RETRY = 2,
} M_ENTRY;

typedef enum {
    M_YES = 0,
    M_NO = 1,
} M_ANSWER;

typedef enum {
    M_OPENING,
    M_MENU,
    M_CLOSING,
    M_ASKING,
    M_ANSWERED,
} M_PHASE;

typedef struct {
    M_PHASE phase;
    int32_t frames; // since the phase began
    int32_t entry; // an M_ENTRY
    int32_t answer; // an M_ANSWER
    int32_t entry_count;
    ANM_ID background;
    ANM_ID capture;
    float game_speed; // which the game takes again as it resumes
} M_PAUSE;

static M_PAUSE m_Pause;

static void M_SetPhase(const M_PHASE phase)
{
    m_Pause.phase = phase;
    m_Pause.frames = 0;
}

// Returns the background's child that runs script child, or nullptr.
static ANM_VM *M_FindChild(const int32_t child)
{
    const ANM_FILE *const file = Anm_GetFile(GUI_SLOT);
    ANM_VM *vm = Anm_Find(m_Pause.background);
    if (file == nullptr || child >= file->script_count) {
        return nullptr;
    }
    for (; vm != nullptr; vm = vm->next_child) {
        if (vm->script == &file->scripts[child]) {
            return vm;
        }
    }
    return nullptr;
}

static void M_InterruptChild(const int32_t child, const int16_t interrupt)
{
    ANM_VM *const vm = M_FindChild(child);
    if (vm != nullptr) {
        vm->pending_interrupt = interrupt;
    }
}

// Moves the cursor by the up and down buttons, wrapping, and shows it.
// Returns the new entry.
static int32_t M_MoveCursor(
    const int32_t entry, const int32_t count, const int16_t first_interrupt)
{
    int32_t moved = entry;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        moved = (moved + count - 1) % count;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        moved = (moved + 1) % count;
    }
    if (moved != entry) {
        Anm_Interrupt(m_Pause.background, (int16_t)(first_interrupt + moved));
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    return moved;
}

// Sends the background and the capture their close interrupt, as the
// original does (0x00409E50): they fade out on their own, over the scene
// that comes next, rather than going at once.
static void M_FadeOut(void)
{
    Anm_Interrupt(m_Pause.background, M_CLOSE_INTERRUPT);
    Anm_Interrupt(m_Pause.capture, M_CLOSE_INTERRUPT);
    m_Pause.background = 0;
    m_Pause.capture = 0;
}

static void M_Close(const int32_t entry)
{
    m_Pause.entry = entry;
    M_FadeOut();
    M_SetPhase(M_CLOSING);
}

// Resumes on the menu button, in the menu and the question.
static bool M_Escapes(void)
{
    if (!Buttons_IsPressed(BUTTONS_MASK_menu)) {
        return false;
    }
    M_Close(M_RESUME);
    return true;
}

static void M_UpdateMenu(void)
{
    m_Pause.entry =
        M_MoveCursor(m_Pause.entry, m_Pause.entry_count, M_MENU_INTERRUPT);
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        switch (m_Pause.entry) {
        case M_RETRY:
            M_InterruptChild(M_RETRY_CHILD, M_CHOSEN_INTERRUPT);
            M_SetPhase(M_ASKING);
            break;
        case M_QUIT:
            M_InterruptChild(M_QUIT_CHILD, M_CHOSEN_INTERRUPT);
            if (g_Session->run.in_replay) {
                M_SetPhase(M_CLOSING);
            } else {
                M_SetPhase(M_ASKING);
            }
            break;
        default:
            M_Close(M_RESUME);
            break;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_retry)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_InterruptChild(M_RETRY_CHILD, M_CHOSEN_INTERRUPT);
        // The original fades the capture out at once here, and the
        // background only as it leaves.
        Anm_Interrupt(m_Pause.capture, M_CLOSE_INTERRUPT);
        m_Pause.capture = 0;
        m_Pause.entry = M_RETRY;
        M_SetPhase(M_CLOSING);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_quit)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_InterruptChild(M_QUIT_CHILD, M_CHOSEN_INTERRUPT);
        m_Pause.entry = M_QUIT;
        M_SetPhase(M_CLOSING);
    }
    M_Escapes();
}

static void M_UpdateQuestion(void)
{
    if (m_Pause.frames < M_QUESTION_FRAMES) {
        return;
    }
    if (m_Pause.frames == M_QUESTION_FRAMES) {
        m_Pause.answer = M_NO;
        Anm_Interrupt(m_Pause.background, M_QUESTION_INTERRUPT);
    }
    if (m_Pause.frames < M_ANSWER_FRAMES) {
        return;
    }
    if (m_Pause.frames == M_ANSWER_FRAMES) {
        Anm_Interrupt(
            m_Pause.background, (int16_t)(M_ANSWER_INTERRUPT + m_Pause.answer));
    }
    m_Pause.answer = M_MoveCursor(m_Pause.answer, 2, M_ANSWER_INTERRUPT);
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_InterruptChild(
            m_Pause.answer == M_YES ? M_YES_CHILD : M_NO_CHILD,
            M_CHOSEN_INTERRUPT);
        M_SetPhase(M_ANSWERED);
        return;
    }
    M_Escapes();
}

static void M_UpdateAnswer(void)
{
    if (m_Pause.frames < M_RESOLVE_FRAMES) {
        return;
    }
    if (m_Pause.answer == M_NO) {
        Anm_Interrupt(
            m_Pause.background, (int16_t)(M_MENU_INTERRUPT + m_Pause.entry));
        M_SetPhase(M_MENU);
        return;
    }
    M_Close(m_Pause.entry);
}

// Leaves the menu for its entry.
static void M_Leave(void)
{
    M_FadeOut();
    switch (m_Pause.entry) {
    case M_RETRY:
        Scene_NotifyWith(
            SCENE_EVENT_RETRY, &g_Gameplay->start, sizeof(g_Gameplay->start));
        break;
    case M_QUIT:
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
        break;
    default:
        Sound_ResumeMusic();
        GameTime_SlowDown(m_Pause.game_speed);
        Scene_Notify(SCENE_EVENT_RESUME_GAME);
        break;
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
    // The original opens the menu in the calc of the press, one before
    // this, and counts that calc.
    m_Pause.frames = 1;
    m_Pause.entry_count = g_Session->run.in_replay ? 2 : 3;
    m_Pause.capture = Ascii_StartCapture(M_LAYER);
    m_Pause.background = Anm_Spawn(
        ANM_SPAWN_SECONDARY_BACK, GUI_SLOT, M_BACKGROUND_SCRIPT, M_LAYER);
    Anm_Interrupt(m_Pause.background, 3);
    const ANM_VM *const retry = M_FindChild(M_RETRY_CHILD);
    if (g_Session->run.in_replay && retry != nullptr) {
        ANM_ID id = retry->id;
        Anm_Remove(&id);
    }
    Sound_PauseMusic();
    Sound_PlayEffect(SOUND_EFFECT_PAUSE);
    m_Pause.game_speed = GameTime_GetSpeed();
    GameTime_Resume();
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    switch (m_Pause.phase) {
    case M_OPENING:
        if (m_Pause.frames >= M_OPEN_FRAMES) {
            M_SetPhase(M_MENU);
            Anm_Interrupt(m_Pause.background, M_MENU_INTERRUPT);
            return CHAIN_CONTINUE;
        }
        break;
    case M_MENU:
        M_UpdateMenu();
        break;
    case M_ASKING:
        M_UpdateQuestion();
        break;
    case M_ANSWERED:
        M_UpdateAnswer();
        break;
    case M_CLOSING:
        if (m_Pause.frames >= M_CLOSE_FRAMES) {
            M_Leave();
            return CHAIN_CONTINUE;
        }
        break;
    }
    m_Pause.frames++;
    return CHAIN_CONTINUE;
}

static void M_End(const SCENE to)
{
    Anm_Remove(&m_Pause.background);
    Anm_Remove(&m_Pause.capture);
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
