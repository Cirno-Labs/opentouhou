#include "th07/scenes/game_over.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/game_manager.h"
#include "th07/play_time.h"
#include "th07/player.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "core/math/x87.h"

#include <string.h>

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0x80, 0x80, 0x80, 0x80)

// The menu shows two lines, yes and no, and the number of continues left
// in sprite 4. The background draws as part 6 and the counter's first draw
// as part 7.
#define M_YES_SPRITE 2
#define M_COUNTER_SPRITE 4
#define M_SPRITE_COUNT 5
#define M_BACKGROUND_PART 6
#define M_COUNTER_PART 7
#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 16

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
} M_MENU;

static M_MENU m_Menu;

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
    Anm_StartScript(background, 0x724);
    const ANM_SPRITE *const sprite = background->sprite_data;
    GFX_RECT dest = {};
    if (sprite != nullptr) {
        // Retail passes the sprite's height as the width and its width as
        // the height.
        dest = (GFX_RECT) { (int32_t)sprite->x0, (int32_t)sprite->y0,
                            (int32_t)sprite->height, (int32_t)sprite->width };
    }
    if (Gfx_IsStarted()
        && !Anm_SetPendingCopy(4, (GFX_RECT) { 32, 16, 384, 448 }, dest)) {
        return false;
    }
    background->pos = (VEC3) { 32.0f, 16.0f, 0.0f };
    return true;
}

// Leaves the game over for scene with the score shown in full.
static void M_Leave(const SCENE scene)
{
    g_GameManager.mode.in_continue_menu = false;
    Scene_Request(scene);
    g_GameManager.score.shown = g_GameManager.score.value;
    Scene_Pop();
}

static void M_CountUp(int32_t *const count)
{
    if (*count < 999999) {
        *count = *count + 1;
    }
}

static void M_Continue(void)
{
    GAME_MANAGER *const gm = &g_GameManager;
    gm->stats.continues_used++;
    gm->score.shown = gm->stats.continues_used;
    gm->score.step = 0;
    gm->score.value = gm->score.shown;
    gm->player.lives = (float)gm->run.start_lives;
    GameManager_DrawChecksumKeys();
    gm->player.bombs = (float)X87_Ftol(g_Player.shot_type.bombs);
    gm->player.graze = 0;
    gm->player.point_items = 0;
    gm->player.point_items_total = 0;
    gm->player.power = 0.0f;
    GameManager_DrawChecksumKeys();
    gm->player.extends = 0;
    gm->player.next_extend_items = 50;
    gm->cherry.value = gm->cherry.offset;
    const int32_t shot = gm->run.shot_index + 1;
    M_CountUp(&gm->records.play_stats.counts[gm->run.difficulty].plays[0]);
    M_CountUp(&gm->records.play_stats.counts[6].plays[0]);
    M_CountUp(&gm->records.play_stats.counts[gm->run.difficulty].plays[shot]);
    M_CountUp(&gm->records.play_stats.counts[6].plays[shot]);
    M_CountUp(&gm->records.play_stats.counts[gm->run.difficulty].continues);
    M_CountUp(&gm->records.play_stats.counts[6].continues);
    Sound_ResumeMusic();
    PlayTime_Restart();
}

typedef enum {
    M_OPEN_WAIT,
    M_OPEN_SHOWN,
    M_OPEN_CHOOSE,
} M_OPENING;

// Starts the sprites on the first calc. Returns M_OPEN_WAIT when the
// background copy has to wait for the next calc, M_OPEN_SHOWN once 8 calcs
// have passed, and otherwise moves the cursor to no, which retail runs as
// yes on that calc.
static M_OPENING M_Open(M_MENU *const menu)
{
    if (menu->state_frames == 0) {
        Sound_PauseMusic();
        for (int32_t i = 0; i < M_COUNTER_SPRITE; i++) {
            Anm_StartScript(&menu->sprites[i], i + 0x108);
            menu->sprites[i].pending_interrupt = 1;
        }
        ANM_VM *const counter = &menu->sprites[M_COUNTER_SPRITE];
        Anm_StartScript(counter, 0x10c);
        Anm_SetSprite(
            counter,
            g_GameManager.run.max_continues + 0x106
                - g_GameManager.stats.continues_used);
        counter->pending_interrupt = 1;
        if (g_AsciiText->capture_background
            && !M_StartBackground(&menu->background)) {
            menu->state = M_OPEN;
            return M_OPEN_WAIT;
        }
        PlayTime_Add();
    }
    if (menu->state_frames > 8) {
        return M_OPEN_SHOWN;
    }
    menu->state += 2;
    menu->state_frames = 0;
    return M_OPEN_CHOOSE;
}

// Runs yes, which continues, or no when on_yes is false.
static void M_OnChoice(M_MENU *const menu, const bool on_yes)
{
    M_Highlight(menu->sprites, on_yes);
    if (menu->state_frames < (on_yes ? 4 : 30)) {
        return;
    }
    if (Buttons_Pressed(BUTTONS_MASK_up)
        || Buttons_Pressed(BUTTONS_MASK_down)) {
        menu->state = on_yes ? M_ON_NO : M_ON_YES;
        Sound_Queue(SOUND_PLAYER_SHOT);
    }
    if (Buttons_Pressed(BUTTONS_MASK_ok)) {
        Sound_Queue(SOUND_OK);
        M_Interrupt(menu->sprites, 2);
        menu->state = on_yes ? M_CONTINUING : M_GIVING_UP;
        if (on_yes) {
            menu->background.pending_interrupt = 1;
        }
        menu->state_frames = 0;
    }
}

// Closes the menu, keeping its sprites for the next opening.
static void M_Close(M_MENU *const menu)
{
    menu->state = M_OPEN;
    menu->state_frames = 0;
    g_GameManager.mode.in_continue_menu = false;
    M_Hide(menu->sprites);
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    if (g_GameManager.mode.in_practice) {
        M_Leave(SCENE_SCORE_ENTRY);
        return CHAIN_CONTINUE;
    }
    if (g_GameManager.mode.in_replay) {
        M_Leave(SCENE_TITLE_REPLAYS);
        return CHAIN_CONTINUE;
    }
    if (g_GameManager.stats.continues_used >= g_GameManager.run.max_continues
        || g_GameManager.run.difficulty >= DIFFICULTY_EXTRA) {
        M_Leave(SCENE_SCORE_ENTRY);
        return CHAIN_CONTINUE;
    }
    switch (menu->state) {
    case M_OPEN: {
        const M_OPENING open = M_Open(menu);
        if (open == M_OPEN_WAIT) {
            return CHAIN_CONTINUE;
        }
        if (open == M_OPEN_CHOOSE) {
            M_OnChoice(menu, true);
        }
        break;
    }
    case M_ON_YES:
        M_OnChoice(menu, true);
        break;
    case M_ON_NO:
        M_OnChoice(menu, false);
        break;
    case M_GIVING_UP:
        if (menu->state_frames >= 20) {
            M_Close(menu);
            Scene_Request(SCENE_SCORE_ENTRY);
            g_GameManager.score.shown = g_GameManager.score.value;
            PlayTime_Restart();
            Scene_Pop();
            return CHAIN_CONTINUE;
        }
        break;
    case M_CONTINUING:
        if (menu->state_frames >= 30) {
            M_Close(menu);
            M_Continue();
            Scene_Pop();
            return CHAIN_CONTINUE;
        }
        break;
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
    VIEWPORT *const viewport = &g_GameManager.camera.viewport;
    viewport->x = (float)(uint32_t)g_GameManager.play_area.x;
    viewport->y = (float)(uint32_t)g_GameManager.play_area.y;
    viewport->width = (float)(uint32_t)g_GameManager.play_area.width;
    viewport->height = (float)(uint32_t)g_GameManager.play_area.height;
    ANM_DRAW draw = GameManager_GetDrawContext();
    draw.part = M_BACKGROUND_PART;
    if (g_AsciiText->capture_background
        && (menu->state != M_OPEN || menu->state_frames > 2)) {
        Anm_DrawUnrotated(&menu->background, &draw);
    }
    // Retail draws the counter here and again in the loop below.
    if (menu->state == M_ON_YES || menu->state == M_ON_NO) {
        draw.part = M_COUNTER_PART;
        Anm_DrawUnrotated(&menu->sprites[M_COUNTER_SPRITE], &draw);
    }
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        if (menu->sprites[i].shown) {
            draw.part = (uint32_t)i;
            Anm_DrawUnrotated(&menu->sprites[i], &draw);
        }
    }
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

void GameOver_Reset(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
}
