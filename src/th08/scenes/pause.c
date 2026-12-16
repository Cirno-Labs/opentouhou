#include "th08/scenes/pause.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/gui.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "stg/chain.h"

#include <string.h>

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0xff, 0x50, 0x50, 0x50)
#define M_PAUSE_HIGHLIGHT COLOR_WHITE
#define M_LAST_WORD_CARD 0xcd

static const VEC3 m_Raised = { -4.0f, -4.0f, 0.0f };

// The pause menu shows a title and the lines resume, quit and retry, then
// a question with yes and no, then the difficulty and the practice and
// unscored marks.
#define M_PAUSE_RESUME_LINE 1
#define M_PAUSE_QUIT_LINE 2
#define M_PAUSE_RETRY_LINE 3
#define M_PAUSE_LINE_END 4
#define M_PAUSE_YES_SPRITE 5
#define M_PAUSE_CONFIRM_END 7
#define M_PAUSE_DIFFICULTY_SPRITE 7
#define M_PAUSE_PRACTICE_SPRITE 8
#define M_PAUSE_UNSCORED_SPRITE 9
#define M_PAUSE_VM_COUNT 10
#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 20
// The original's game manager draws here and holds the draws after it.
#define M_HOLD_PRIORITY 5

typedef enum {
    M_PAUSE_OPEN = 0,
    M_PAUSE_ON_RESUME = 1,
    M_PAUSE_ON_QUIT = 2,
    M_PAUSE_ON_RETRY = 3,
    M_PAUSE_RESUMING = 4,
    M_PAUSE_QUIT_YES = 5,
    M_PAUSE_QUIT_NO = 6,
    M_PAUSE_RETRY_YES = 7,
    M_PAUSE_RETRY_NO = 8,
    M_PAUSE_QUITTING = 9,
    M_PAUSE_RETRYING = 10,
} M_PAUSE_STATE;

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[M_PAUSE_VM_COUNT];
    ANM_VM background;
    bool closed; // play goes on, and the scene pops as its update returns
    bool left; // a quit or a retry went out this calc
    bool open; // the scene has begun and not ended
} M_PAUSE_MENU;

static M_PAUSE_MENU m_Pause;
static CHAIN_ELEM m_HoldElem;

static void M_Interrupt(
    ANM_VM *const sprites, const int32_t first, const int32_t end,
    const int16_t interrupt)
{
    for (int32_t i = first; i < end; i++) {
        sprites[i].pending_interrupt = interrupt;
    }
}

static void M_InterruptShown(ANM_VM *const sprites, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (sprites[i].shown) {
            sprites[i].pending_interrupt = 2;
        }
    }
}

static void M_Hide(ANM_VM *const sprites, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        sprites[i].shown = false;
    }
}

// Returns false when a copy is already pending.
static bool M_StartBackground(ANM_VM *const background)
{
    Anm_StartScript(background, ASCII_CAPTURE_SPRITE);
    const ANM_SPRITE *const sprite = background->sprite_data;
    GFX_RECT dest = {};
    if (sprite != nullptr) {
        // Retail passes the sprite's height as the width and its width as
        // the height.
        dest = (GFX_RECT) {
            (int32_t)sprite->x0,
            (int32_t)sprite->y0,
            (int32_t)sprite->height,
            (int32_t)sprite->width,
        };
    }
    if (Gfx_IsStarted()
        && !Anm_RequestScreenCopy(
            ANM_SLOT_TEXTURE(ASCII_CAPTURE_SLOT, 0),
            (GFX_RECT) { 32, 16, 384, 448 }, dest)) {
        return false;
    }
    background->pos = (VEC3) { 32.0f, 16.0f, 0.0f };
    return true;
}

static void M_ClosePause(M_PAUSE_MENU *const menu)
{
    menu->state = 0;
    menu->closed = true;
    M_Hide(menu->sprites, M_PAUSE_VM_COUNT);
}

static void M_HighlightPauseLine(M_PAUSE_MENU *const menu, const int32_t line)
{
    for (int32_t i = 1; i < 4; i++) {
        menu->sprites[i].color = i == line ? M_PAUSE_HIGHLIGHT : M_DIM;
        menu->sprites[i].pos_offset = i == line ? m_Raised : (VEC3) {};
    }
}

static void M_HighlightConfirm(
    ANM_VM *const sprites, const int32_t yes, const bool on_yes)
{
    sprites[yes].color = on_yes ? M_HIGHLIGHT : M_DIM;
    sprites[yes + 1].color = on_yes ? M_DIM : M_HIGHLIGHT;
    sprites[yes].pos_offset = on_yes ? m_Raised : (VEC3) {};
    sprites[yes + 1].pos_offset = on_yes ? (VEC3) {} : m_Raised;
}

static bool M_Confirmed(void)
{
    return Buttons_IsPressed(BUTTONS_MASK_ok);
}

static void M_PlayMove(void)
{
    Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
}

static void M_StartClose(M_PAUSE_MENU *const menu, const M_PAUSE_STATE state)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    menu->state = state;
    M_InterruptShown(menu->sprites, M_PAUSE_VM_COUNT);
    menu->state_frames = 0;
}

// Returns false when the background copy has to wait for the next calc.
static bool M_OpenPause(M_PAUSE_MENU *const menu)
{
    for (int32_t i = 0; i < M_PAUSE_VM_COUNT; i++) {
        Anm_StartScript(&menu->sprites[i], i + 0xc);
    }
    M_Interrupt(menu->sprites, 0, M_PAUSE_LINE_END, 1);
    const bool last_word = g_Session->run.in_spell_card_practice
        && g_Session->run.practice_spell_card >= M_LAST_WORD_CARD;
    Anm_SetSprite(
        &menu->sprites[M_PAUSE_DIFFICULTY_SPRITE],
        last_word ? 0x120 : g_Session->run.difficulty + 0x11b);
    if (!g_Session->run.in_practice) {
        menu->sprites[M_PAUSE_PRACTICE_SPRITE].shown = false;
    }
    if (!g_Session->run.score_disabled) {
        menu->sprites[M_PAUSE_UNSCORED_SPRITE].shown = false;
    }
    if (g_Session->run.in_replay) {
        menu->sprites[M_PAUSE_RETRY_LINE].pc = -1;
    }
    menu->state++;
    menu->state_frames = 0;
    if (g_AsciiText->capture_background
        && !M_StartBackground(&menu->background)) {
        menu->state = M_PAUSE_OPEN;
        return false;
    }
    return true;
}

// Moves the cursor to up_state on up and to down_state on down.
static void M_MoveLine(
    M_PAUSE_MENU *const menu, const M_PAUSE_STATE up_state,
    const M_PAUSE_STATE down_state)
{
    if (Buttons_IsPressed(BUTTONS_MASK_up)) {
        menu->state = up_state;
        M_PlayMove();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_down)) {
        menu->state = down_state;
        M_PlayMove();
    }
}

static void M_OnResume(M_PAUSE_MENU *const menu)
{
    M_HighlightPauseLine(menu, M_PAUSE_RESUME_LINE);
    if (menu->state_frames < 4) {
        return;
    }
    const bool in_replay = g_Session->run.in_replay;
    M_MoveLine(
        menu, in_replay ? M_PAUSE_ON_QUIT : M_PAUSE_ON_RETRY, M_PAUSE_ON_QUIT);
    if (M_Confirmed()) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Interrupt(menu->sprites, 0, M_PAUSE_LINE_END, 2);
        menu->state = M_PAUSE_RESUMING;
        menu->state_frames = 0;
        menu->background.pending_interrupt = 1;
    }
}

// Opens the question of confirm_state from the line chosen.
static void M_Ask(M_PAUSE_MENU *const menu, const M_PAUSE_STATE confirm_state)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_Interrupt(menu->sprites, 0, M_PAUSE_LINE_END, 2);
    M_Interrupt(menu->sprites, M_PAUSE_LINE_END, M_PAUSE_CONFIRM_END, 1);
    menu->state = confirm_state;
    menu->state_frames = 0;
}

static void M_OnQuit(M_PAUSE_MENU *const menu)
{
    M_HighlightPauseLine(menu, M_PAUSE_QUIT_LINE);
    if (menu->state_frames < 4) {
        return;
    }
    const bool in_replay = g_Session->run.in_replay;
    M_MoveLine(
        menu, M_PAUSE_ON_RESUME,
        in_replay ? M_PAUSE_ON_RESUME : M_PAUSE_ON_RETRY);
    if (M_Confirmed()) {
        M_Ask(menu, M_PAUSE_QUIT_NO);
    }
}

static void M_OnRetry(M_PAUSE_MENU *const menu)
{
    M_HighlightPauseLine(menu, M_PAUSE_RETRY_LINE);
    if (menu->state_frames < 4) {
        return;
    }
    M_MoveLine(menu, M_PAUSE_ON_QUIT, M_PAUSE_ON_RESUME);
    if (M_Confirmed()) {
        M_Ask(menu, M_PAUSE_RETRY_NO);
    }
}

// Runs yes of the question to quit, or to retry when retry is set.
static void M_OnYes(M_PAUSE_MENU *const menu, const bool retry)
{
    M_HighlightConfirm(menu->sprites, M_PAUSE_YES_SPRITE, true);
    if (menu->state_frames < 4) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_up)
        || Buttons_IsPressed(BUTTONS_MASK_down)) {
        menu->state = retry ? M_PAUSE_RETRY_NO : M_PAUSE_QUIT_NO;
        M_PlayMove();
    }
    if (M_Confirmed()) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Interrupt(menu->sprites, M_PAUSE_LINE_END, M_PAUSE_CONFIRM_END, 2);
        menu->state = retry ? M_PAUSE_RETRYING : M_PAUSE_QUITTING;
        menu->state_frames = 0;
    }
}

// Runs no of the question to quit, or to retry when retry is set.
static void M_OnNo(M_PAUSE_MENU *const menu, const bool retry)
{
    M_HighlightConfirm(menu->sprites, M_PAUSE_YES_SPRITE, false);
    if (menu->state_frames < 4) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_up)
        || Buttons_IsPressed(BUTTONS_MASK_down)) {
        menu->state = retry ? M_PAUSE_RETRY_YES : M_PAUSE_QUIT_YES;
        M_PlayMove();
    }
    if (M_Confirmed()) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Interrupt(menu->sprites, 0, M_PAUSE_LINE_END, 1);
        M_Interrupt(menu->sprites, M_PAUSE_LINE_END, M_PAUSE_CONFIRM_END, 2);
        menu->state = retry ? M_PAUSE_ON_RETRY : M_PAUSE_ON_QUIT;
        menu->state_frames = 0;
    }
}

static void M_Resume(M_PAUSE_MENU *const menu)
{
    if (menu->state_frames < 20) {
        return;
    }
    M_ClosePause(menu);
    Sound_ResumeMusic();
    Progress_StartPlayTime();
}

static void M_Quit(M_PAUSE_MENU *const menu)
{
    if (menu->state_frames < 20) {
        return;
    }
    M_ClosePause(menu);
    menu->left = true;
    Scene_Notify(SCENE_EVENT_ABORT_GAME);
    Progress_StartPlayTime();
    Progress_Save();
}

// Retries the game from stage 1, or a practice or Extra from its stage. A
// card practice whose song does not start again fades it back in.
static void M_Retry(M_PAUSE_MENU *const menu)
{
    if (menu->state_frames < 20) {
        return;
    }
    if (g_Session->run.in_practice
        || g_Session->run.difficulty == DIFFICULTY_EXTRA) {
        const GUI_PRACTICE_SONG *const song = Gui_GetPracticeSong();
        if (g_Session->run.in_spell_card_practice && song != nullptr
            && !song->restarts) {
            Sound_ResumeMusic();
            Sound_FadeInMusic(2.0f);
        } else {
            Sound_StopMusic();
        }
        Gui_StartLoadingBar();
    }
    M_ClosePause(menu);
    menu->left = true;
    Scene_Notify(SCENE_EVENT_RETRY);
    Progress_StartPlayTime();
}

static void M_UpdatePause(M_PAUSE_MENU *const menu)
{
    if (Buttons_IsPressed(BUTTONS_MASK_menu)
        && menu->state != M_PAUSE_RESUMING) {
        M_StartClose(menu, M_PAUSE_RESUMING);
        menu->background.pending_interrupt = 1;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_quit)
        && menu->state != M_PAUSE_QUITTING) {
        M_StartClose(menu, M_PAUSE_QUITTING);
    }
    // Retail tests for quitting here, so a new press restarts the wait of
    // retrying.
    if (!g_Session->run.in_replay && Buttons_IsPressed(BUTTONS_MASK_retry)
        && menu->state != M_PAUSE_QUITTING) {
        M_StartClose(menu, M_PAUSE_RETRYING);
    }
    switch (menu->state) {
    case M_PAUSE_OPEN:
        if (!M_OpenPause(menu)) {
            return;
        }
        M_OnResume(menu);
        break;
    case M_PAUSE_ON_RESUME:
        M_OnResume(menu);
        break;
    case M_PAUSE_ON_QUIT:
        M_OnQuit(menu);
        break;
    case M_PAUSE_ON_RETRY:
        M_OnRetry(menu);
        break;
    case M_PAUSE_RESUMING:
        M_Resume(menu);
        break;
    case M_PAUSE_QUIT_YES:
    case M_PAUSE_RETRY_YES:
        M_OnYes(menu, menu->state == M_PAUSE_RETRY_YES);
        break;
    case M_PAUSE_QUIT_NO:
    case M_PAUSE_RETRY_NO:
        M_OnNo(menu, menu->state == M_PAUSE_RETRY_NO);
        break;
    case M_PAUSE_QUITTING:
        M_Quit(menu);
        break;
    case M_PAUSE_RETRYING:
        M_Retry(menu);
        break;
    }
    for (int32_t i = 0; i < M_PAUSE_VM_COUNT; i++) {
        Anm_Step(&menu->sprites[i]);
    }
    if (g_AsciiText->capture_background) {
        Anm_Step(&menu->background);
    }
    menu->state_frames++;
}

static void M_DrawPause(M_PAUSE_MENU *const menu)
{
    Playfield_SetViewport(false);
    ANM_DRAW draw = Playfield_GetDraw();
    draw.part = M_PAUSE_VM_COUNT;
    if (g_AsciiText->capture_background && menu->state != M_PAUSE_OPEN) {
        ANM_VM background = menu->background;
        background.z_write_off = true;
        Anm_DrawUnrotated(&background, &draw);
    }
    for (int32_t i = 0; i < M_PAUSE_VM_COUNT; i++) {
        if (menu->sprites[i].shown) {
            draw.part = (uint32_t)i;
            Anm_DrawUnrotated(&menu->sprites[i], &draw);
        }
    }
}

// The original's game manager stops drawing the stage from the calc that
// leaves it, so the screen keeps the last frame of the menu, which a
// practice retry's loading bar copies. The scene pops in that calc, so
// the hold outlives it until its draw. A pause that opens again in the
// calc that closed it finds the hold not drawn yet, still in the chain.
static CHAIN_STATUS M_HoldDraw(void *const arg)
{
    if (m_Pause.left) {
        m_Pause.left = false;
        return CHAIN_STOP;
    }
    return m_Pause.open ? CHAIN_CONTINUE : CHAIN_REMOVE;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
    m_Pause.closed = false;
    m_Pause.open = true;
    Chain_Remove(&m_HoldElem);
    Chain_InitElem(&m_HoldElem, M_HoldDraw, nullptr);
    return Chain_AddDraw(&m_HoldElem, M_HOLD_PRIORITY);
}

// Runs the pause menu and pops the scene once it is closed.
static CHAIN_STATUS M_Update(void)
{
    M_UpdatePause(&m_Pause);
    if (m_Pause.closed) {
        Scene_Notify(SCENE_EVENT_RESUME_GAME);
    }
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    M_DrawPause(&m_Pause);
}

static void M_End(const SCENE to)
{
    m_Pause.open = false;
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
