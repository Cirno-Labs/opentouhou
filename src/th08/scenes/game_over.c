#include "th08/scenes/game_over.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/gui.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0xff, 0x50, 0x50, 0x50)
// The menu shows a title, yes and no, and the step of the night in sprite
// 3, which a continue advances. The background draws as part 4.
#define M_YES_SPRITE 1
#define M_CLOCK_SPRITE 3
#define M_SPRITE_COUNT 4
#define M_BACKGROUND_PART 4
#define M_CLOCK_LIMIT 11 // the step from which a game over ends the game
#define M_CONTINUE_REDRAW_FRAMES 8
#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 20
#define M_HOLD_PRIORITY 5

typedef enum {
    M_OPEN = 0,
    M_ON_YES = 1,
    M_ON_NO = 2,
    M_CONTINUING = 3,
    M_GIVING_UP = 4,
} M_STATE;

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[M_SPRITE_COUNT];
    ANM_VM background;
    bool left; // the game went to another scene this calc
    bool open; // the scene has begun and not ended
} M_MENU;

static M_MENU m_Menu;
static CHAIN_ELEM m_HoldElem;

static const VEC3 m_Raised = { -4.0f, -4.0f, 0.0f };

static void M_Interrupt(ANM_VM *const sprites, const int16_t interrupt)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        sprites[i].pending_interrupt = interrupt;
    }
}

static void M_Hide(ANM_VM *const sprites)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        sprites[i].shown = false;
    }
}

// Returns whether the menu continues the game. In spell card practice and
// in Extra, yes plays the stage again and the menu hides the clock.
static bool M_Continues(void)
{
    return !g_Session->run.in_spell_card_practice
        && g_Session->run.difficulty < DIFFICULTY_EXTRA;
}

// Returns whether a card practice keeps its song through a retry.
static bool M_KeepsSong(void)
{
    const GUI_PRACTICE_SONG *const song = Gui_GetPracticeSong();
    return g_Session->run.in_spell_card_practice && song != nullptr
        && !song->restarts;
}

// Highlights yes or no, and dims the other.
static void M_Highlight(ANM_VM *const sprites, const bool on_yes)
{
    ANM_VM *const yes = &sprites[M_YES_SPRITE];
    ANM_VM *const no = &sprites[M_YES_SPRITE + 1];
    yes->color = on_yes ? M_HIGHLIGHT : M_DIM;
    no->color = on_yes ? M_DIM : M_HIGHLIGHT;
    yes->pos_offset = on_yes ? m_Raised : (VEC3) {};
    no->pos_offset = on_yes ? (VEC3) {} : m_Raised;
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
    const GFX_RECT source = { 32, 16, 384, 448 };
    const int32_t slot = ANM_SLOT_TEXTURE(ASCII_CAPTURE_SLOT, 0);
    if (Gfx_IsStarted() && !Anm_RequestScreenCopy(slot, source, dest)) {
        return false;
    }
    background->pos = (VEC3) { 32.0f, 16.0f, 0.0f };
    return true;
}

// Leaves the game over for event with the score shown in full.
static void M_Leave(const SCENE_EVENT event)
{
    m_Menu.left = true;
    Session_SetOutOfLives(false);
    Session_ShowScore();
    Scene_Notify(event);
    Scene_Notify(SCENE_EVENT_DONE);
}

// Closes the menu.
static void M_Close(M_MENU *const menu)
{
    menu->state = M_OPEN;
    menu->state_frames = 0;
    Session_SetOutOfLives(false);
    M_Hide(menu->sprites);
}

static void M_Continue(void)
{
    Session_Continue((float)X87_Ftol(g_Player->shot_type.bombs));
    Gui_RedrawHud(M_CONTINUE_REDRAW_FRAMES);
    Progress_CountContinue();
    Sound_ResumeMusic();
    Progress_StartPlayTime();
}

// Plays the stage again, keeping the song of a card practice that keeps
// it.
static void M_Retry(void)
{
    m_Menu.left = true;
    Session_SetOutOfLives(false);
    if (M_KeepsSong()) {
        Sound_ResumeMusic();
        Sound_FadeUpMusic(1.0f);
    } else {
        Sound_StopMusic();
    }
    Scene_Notify(SCENE_EVENT_RETRY);
    Gui_StartLoadingBar();
    Progress_StartPlayTime();
}

typedef enum {
    M_OPEN_LEFT,
    M_OPEN_WAIT,
    M_OPEN_SHOWN,
    M_OPEN_CHOOSE,
} M_OPENING;

// Starts the sprites on the first calc, or ends the game once the night
// is nearly over. Returns M_OPEN_WAIT when the background copy has to wait
// for the next calc, M_OPEN_SHOWN once 8 calcs have passed, and otherwise
// moves the cursor: to no, or to yes in a card practice that missed its
// card.
static M_OPENING M_Open(M_MENU *const menu)
{
    if (menu->state_frames == 0) {
        if (M_Continues()
            && (g_Session->night.clock >= M_CLOCK_LIMIT
                || g_Session->run.stage == STAGE_6B)) {
            M_Leave(SCENE_EVENT_GAME_CLEAR);
            return M_OPEN_LEFT;
        }
        if (M_KeepsSong()) {
            Sound_FadeDownMusic(1.0f);
        } else {
            Sound_PauseMusic();
        }
        for (int32_t i = 0; i < M_CLOCK_SPRITE; i++) {
            Anm_StartScript(&menu->sprites[i], i + 0x16);
            menu->sprites[i].pending_interrupt = 1;
        }
        ANM_VM *const clock = &menu->sprites[M_CLOCK_SPRITE];
        Anm_StartScript(clock, GUI_TIMES_SCRIPT + 1);
        Anm_SetSprite(clock, GUI_TIMES_SCRIPT + g_Session->night.clock);
        if (g_AsciiText->capture_background
            && !M_StartBackground(&menu->background)) {
            menu->state = M_OPEN;
            return M_OPEN_WAIT;
        }
        Progress_AddPlayTime();
    }
    if (menu->state_frames > 8) {
        return M_OPEN_SHOWN;
    }
    const bool missed =
        g_Session->run.in_spell_card_practice && !g_SpellCard->captured;
    menu->state = !M_Continues() && missed ? M_ON_YES : M_ON_NO;
    menu->state_frames = 0;
    return M_OPEN_CHOOSE;
}

// Runs yes, which continues or retries, or no when on_yes is false.
// Returns false when the menu left the game.
static bool M_OnChoice(M_MENU *const menu, const bool on_yes)
{
    M_Highlight(menu->sprites, on_yes);
    if (menu->state_frames < (on_yes ? 4 : 30)) {
        return true;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_up)
        || Buttons_IsPressed(BUTTONS_MASK_down)) {
        menu->state = on_yes ? M_ON_NO : M_ON_YES;
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
    }
    if (!Buttons_IsPressed(BUTTONS_MASK_ok)) {
        return true;
    }
    Sound_PlayEffect(SOUND_EFFECT_OK);
    menu->state_frames = 0;
    if (!on_yes) {
        M_Interrupt(menu->sprites, 2);
        menu->state = M_GIVING_UP;
        return true;
    }
    if (!M_Continues()) {
        M_Retry();
        return false;
    }
    menu->sprites[M_CLOCK_SPRITE].pending_interrupt = 1;
    menu->state = M_CONTINUING;
    return true;
}

// Runs the continue: the night moves on a step, then the menu closes.
// Returns false once it closed.
static bool M_RunContinue(M_MENU *const menu)
{
    if (menu->state_frames == 15) {
        Session_AddClock(1);
        Anm_SetSprite(
            &menu->sprites[M_CLOCK_SPRITE],
            GUI_TIMES_SCRIPT + g_Session->night.clock);
    }
    if (menu->state_frames == 60) {
        menu->background.pending_interrupt = 1;
        M_Interrupt(menu->sprites, 3);
    }
    if (menu->state_frames < 90) {
        return true;
    }
    M_Close(menu);
    M_Continue();
    Scene_Notify(SCENE_EVENT_DONE);
    return false;
}

// Stops the draws after it in the calc that left the game, as the
// original's game manager does once the scene changes. The play area
// keeps the last frame.
static CHAIN_STATUS M_HoldDraw(void *const arg)
{
    if (m_Menu.left) {
        m_Menu.left = false;
        return CHAIN_STOP;
    }
    return m_Menu.open ? CHAIN_CONTINUE : CHAIN_REMOVE;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    m_Menu.open = true;
    Chain_Remove(&m_HoldElem);
    Chain_InitElem(&m_HoldElem, M_HoldDraw, nullptr);
    return Chain_AddDraw(&m_HoldElem, M_HOLD_PRIORITY);
}

static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    if (g_Session->run.in_practice && !g_Session->run.in_spell_card_practice) {
        M_Leave(SCENE_EVENT_ENTER_SCORE);
        return CHAIN_CONTINUE;
    }
    if (g_Session->run.in_replay) {
        M_Leave(SCENE_EVENT_REPLAY_END);
        return CHAIN_CONTINUE;
    }
    bool open = true;
    switch (menu->state) {
    case M_OPEN: {
        const M_OPENING opening = M_Open(menu);
        if (opening == M_OPEN_LEFT || opening == M_OPEN_WAIT) {
            return CHAIN_CONTINUE;
        }
        if (opening == M_OPEN_CHOOSE) {
            open = M_OnChoice(menu, menu->state == M_ON_YES);
        }
        break;
    }
    case M_ON_YES:
        open = M_OnChoice(menu, true);
        break;
    case M_ON_NO:
        open = M_OnChoice(menu, false);
        break;
    case M_GIVING_UP:
        if (menu->state_frames >= 20) {
            M_Close(menu);
            menu->left = true;
            Session_ShowScore();
            Progress_StartPlayTime();
            Scene_Notify(SCENE_EVENT_ENTER_SCORE);
            Scene_Notify(SCENE_EVENT_DONE);
            return CHAIN_CONTINUE;
        }
        break;
    case M_CONTINUING:
        open = M_RunContinue(menu);
        break;
    }
    if (!open) {
        return CHAIN_CONTINUE;
    }
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        Anm_Step(&menu->sprites[i]);
    }
    if (g_AsciiText->capture_background) {
        Anm_Step(&menu->background);
    }
    menu->state_frames++;
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    M_MENU *const menu = &m_Menu;
    Playfield_SetViewport(false);
    ANM_DRAW draw = Playfield_GetDraw();
    draw.part = M_BACKGROUND_PART;
    if (g_AsciiText->capture_background
        && (menu->state != M_OPEN || menu->state_frames > 2)) {
        Anm_DrawUnrotated(&menu->background, &draw);
    }
    const int32_t count = M_Continues() ? M_SPRITE_COUNT : M_CLOCK_SPRITE;
    for (int32_t i = 0; i < count; i++) {
        if (menu->sprites[i].shown) {
            draw.part = (uint32_t)i;
            Anm_DrawUnrotated(&menu->sprites[i], &draw);
        }
    }
}

static void M_End(const SCENE to)
{
    m_Menu.open = false;
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
