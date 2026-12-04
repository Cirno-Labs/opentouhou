#include "th06/scenes/game_over.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/game_manager.h"

#include "core/base/color.h"

#include <string.h>

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0x80, 0x80, 0x80, 0x80)

// The menu shows two lines, yes and no, and then draws the number of
// continues left in sprite 4. The background draws as part 6.
#define M_SPRITE_COUNT 4
#define M_YES_SPRITE 2
#define M_COUNTER_SPRITE 4
#define M_BACKGROUND_PART 6

typedef enum {
    M_OPEN = 0,
    M_ON_YES = 1,
    M_ON_NO = 2,
    M_CONTINUING = 3,
    M_GIVING_UP = 4,
} M_STATE;

#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 15

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[M_COUNTER_SPRITE + 1];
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

// Highlights yes or no, and dims the other.
static void M_Highlight(ANM_VM *const sprites, const bool on_yes)
{
    ANM_VM *const on = &sprites[on_yes ? M_YES_SPRITE : M_YES_SPRITE + 1];
    ANM_VM *const off = &sprites[on_yes ? M_YES_SPRITE + 1 : M_YES_SPRITE];
    on->color = M_HIGHLIGHT;
    on->scale_y = 1.7f;
    on->scale_x = 1.7f;
    on->pos_offset = m_Raised;
    off->color = M_DIM;
    off->scale_y = 1.5f;
    off->scale_x = 1.5f;
    off->pos_offset = (VEC3) {};
}

static bool M_Moved(void)
{
    return Buttons_Pressed(BUTTONS_MASK_up)
        || Buttons_Pressed(BUTTONS_MASK_down);
}

// Starts the sprites on the first calc. Returns false once 8 calcs have
// passed; otherwise moves the cursor to no, which retail draws as yes on
// that calc.
static bool M_Open(M_MENU *const menu)
{
    if (menu->state_frames == 0) {
        for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
            Anm_StartScript(&menu->sprites[i], i < 2 ? i + 8 : i + 4);
        }
        M_Interrupt(menu->sprites, 1);
        if (g_AsciiText->capture_background) {
            Anm_SetPendingCopy(3, (GFX_RECT) { 32, 16, 384, 448 });
            Anm_StartScript(&menu->background, 0x718);
            menu->background.pos = (VEC3) { 32.0f, 16.0f, 0.0f };
        }
    }
    if (menu->state_frames > 8) {
        return false;
    }
    menu->state += 2;
    menu->state_frames = 0;
    return true;
}

static void M_OnYes(M_MENU *const menu)
{
    M_Highlight(menu->sprites, true);
    if (menu->state_frames < 4) {
        return;
    }
    if (M_Moved()) {
        menu->state = M_ON_NO;
    }
    if (Buttons_Pressed(BUTTONS_MASK_shoot)) {
        M_Interrupt(menu->sprites, 2);
        menu->state = M_CONTINUING;
        menu->background.pending_interrupt = 1;
        menu->state_frames = 0;
    }
}

static void M_OnNo(M_MENU *const menu)
{
    M_Highlight(menu->sprites, false);
    if (menu->state_frames < 30) {
        return;
    }
    if (M_Moved()) {
        menu->state = M_ON_YES;
    }
    if (Buttons_Pressed(BUTTONS_MASK_shoot)) {
        M_Interrupt(menu->sprites, 2);
        menu->state = M_GIVING_UP;
        menu->state_frames = 0;
    }
}

// Leaves the game over for request with the score shown in full.
static void M_Leave(const SCENE request)
{
    g_GameManager.mode.in_continue_menu = false;
    Scene_Request(request);
    g_GameManager.score.shown = g_GameManager.score.value;
    Scene_Pop();
}

static void M_Continue(void)
{
    g_GameManager.mode.in_continue_menu = false;
    g_GameManager.stats.continues_used++;
    g_GameManager.score.shown = g_GameManager.stats.continues_used;
    g_GameManager.score.step = 0;
    g_GameManager.score.value = g_GameManager.score.shown;
    g_GameManager.player.lives = (int8_t)g_GameManager.run.start_lives;
    g_GameManager.player.bombs = (int8_t)g_GameManager.run.start_bombs;
    g_GameManager.player.graze = 0;
    g_GameManager.player.point_items = 0;
    g_GameManager.player.power = 0;
    g_GameManager.score.next_extend = 0;
    Scene_Pop();
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    if (g_GameManager.mode.in_practice) {
        g_GameManager.mode.in_continue_menu = false;
        g_GameManager.score.shown = g_GameManager.score.value;
        Scene_Request(SCENE_SCORE_ENTRY);
        Scene_Pop();
        return CHAIN_CONTINUE;
    }
    if (g_GameManager.mode.in_replay) {
        M_Leave(SCENE_TITLE_REPLAYS);
        return CHAIN_CONTINUE;
    }
    if (g_GameManager.stats.continues_used >= 3
        || g_GameManager.run.difficulty >= DIFFICULTY_EXTRA) {
        M_Leave(SCENE_SCORE_ENTRY);
        return CHAIN_CONTINUE;
    }
    switch (menu->state) {
    case M_OPEN:
        if (M_Open(menu)) {
            M_OnYes(menu);
        }
        break;
    case M_ON_YES:
        M_OnYes(menu);
        break;
    case M_ON_NO:
        M_OnNo(menu);
        break;
    case M_GIVING_UP:
        if (menu->state_frames >= 20) {
            M_Leave(SCENE_SCORE_ENTRY);
            return CHAIN_CONTINUE;
        }
        break;
    case M_CONTINUING:
        if (menu->state_frames >= 30) {
            M_Continue();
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
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    draw.part = M_BACKGROUND_PART;
    draw.view = Anm_GetScreenView(*viewport, ANM_VIEW_PLAY_AREA);
    if (g_AsciiText->capture_background
        && (menu->state != M_OPEN || menu->state_frames > 2)) {
        Anm_DrawUnrotated(&menu->background, &draw);
    }
    if (menu->state == M_ON_YES || menu->state == M_ON_NO) {
        ANM_VM *const shown = &menu->sprites[M_COUNTER_SPRITE];
        *shown = menu->sprites[1];
        shown->pos.x += 8.0f * shown->scale_x;
        Anm_SetSprite(shown, 0x1e - g_GameManager.stats.continues_used);
        ANM_VM counter = *shown;
        counter.presentation_generation =
            menu->sprites[1].presentation_generation;
        draw.part = M_COUNTER_SPRITE;
        Anm_DrawUnrotated(&counter, &draw);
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
