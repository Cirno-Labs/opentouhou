#include "th06/player/player.h"

#include "th06/anm.h"
#include "th06/bomb.h"
#include "th06/bullet.h"
#include "th06/buttons.h"
#include "th06/effect.h"
#include "th06/enemy.h"
#include "th06/game_manager.h"
#include "th06/gui.h"
#include "th06/item.h"
#include "th06/player/shot_type.h"
#include "th06/scene.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <string.h>

#define M_CALC_PRIORITY 7
#define M_DRAW_PRIORITY 5
#define M_DRAW2_PRIORITY 7
#define M_ANM_SLOT 5
#define M_FIRST_SPRITE 0x400
#define M_SCRIPT_STILL 0x400
#define M_SCRIPT_TURN_LEFT 0x401
#define M_SCRIPT_FROM_LEFT 0x402
#define M_SCRIPT_TURN_RIGHT 0x403
#define M_SCRIPT_FROM_RIGHT 0x404
#define M_SCRIPT_OPTION 0x480
#define M_OPTIONS_MIN_POWER 8
#define M_OPTION_SLIDE_FRAMES 8
#define M_DEATH_FRAMES 30
#define M_RESPAWN_FRAMES 30
#define M_INVULNERABLE_FRAMES 240
#define M_START_BOMB_WINDOW 8
#define M_RESPAWN_BOMB_WINDOW 6
#define M_RESPAWN_CLEAR_FRAMES 90
#define M_GRAZE_MARGIN 20.0f
#define M_LASER_GRAZE_MARGIN 48.0f
#define M_EFFECT_DEATH ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)

PLAYER g_Player;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_Draw2Elem;

static void M_Box(
    const VEC3 pos, const VEC3 size, VEC3 *const min, VEC3 *const max)
{
    min->x = pos.x - size.x / 2.0f;
    min->y = pos.y - size.y / 2.0f;
    max->x = size.x / 2.0f + pos.x;
    max->y = size.y / 2.0f + pos.y;
}

static bool M_Overlap(
    const VEC3 a_min, const VEC3 a_max, const VEC3 b_min, const VEC3 b_max)
{
    return !(
        a_min.x > b_max.x || a_max.x < b_min.x || a_min.y > b_max.y
        || a_max.y < b_min.y);
}

static bool M_TouchesClearArea(const VEC3 min, const VEC3 max)
{
    for (int32_t i = 0; i < PLAYER_CLEAR_AREA_COUNT; i++) {
        const PLAYER_CLEAR_AREA *const area = &g_Player.bomb.clear_areas[i];
        if (area->width == 0.0f) {
            continue;
        }
        const VEC3 area_min = {
            area->x - area->width / 2.0f,
            area->y - area->height / 2.0f,
            0.0f,
        };
        const VEC3 area_max = {
            area->width / 2.0f + area->x,
            area->height / 2.0f + area->y,
            0.0f,
        };
        if (M_Overlap(area_min, area_max, min, max)) {
            return true;
        }
    }
    return false;
}

static bool M_IsDyingOrRespawning(void)
{
    return g_Player.state.value == PLAYER_DYING
        || g_Player.state.value == PLAYER_RESPAWNING;
}

static void M_Graze(const VEC3 pos)
{
    if (!g_Player.bomb.running) {
        if (g_GameManager.player.graze < 9999) {
            g_GameManager.player.graze++;
        }
        if (g_GameManager.player.graze_total < 999999) {
            g_GameManager.player.graze_total++;
        }
    }
    const VEC3 mid = Vec3_Scale(Vec3_Add(g_Player.pos, pos), 1.0f / 2.0f);
    Effect_Spawn(EFFECT_SMALL_PARTICLE, mid, 1, COLOR_WHITE);
    g_GameManager.score.value += 500;
    GameManager_AddRank(6);
    Sound_Queue(SOUND_GRAZE);
}

static void M_Die(void)
{
    Enemy_FailSpellCard();
    Effect_Spawn(EFFECT_SHOCKWAVE, g_Player.pos, 1, M_COLOR_SHOCKWAVE);
    Effect_Spawn(M_EFFECT_DEATH, g_Player.pos, 16, COLOR_WHITE);
    g_Player.state.value = PLAYER_DYING;
    Timer_Set(&g_Player.state.timer, 0);
    Sound_Queue(SOUND_PLAYER_DEATH);
    g_GameManager.stats.deaths++;
    for (int32_t i = 0; i < PLAYER_LASER_COUNT; i++) {
        Timer_Set(&g_Player.shots.laser_timers[i], 2);
    }
}

// Moves a slide in one frame on, setting the options' offset.
static void M_SlideIn(float *const side_x, float *const side_y)
{
    TIMER *const timer = &g_Player.options.timer;
    Timer_Tick(timer);
    float t = (float)timer->current / (float)M_OPTION_SLIDE_FRAMES;
    *side_y = (1.0f - t) * 32.0f + -32.0f;
    t = t * t;
    *side_x = -16.0f * t + 24.0f;
    if (timer->current >= M_OPTION_SLIDE_FRAMES) {
        g_Player.options.state = PLAYER_OPTIONS_IN;
    }
}

// Moves a slide out one frame on, setting the options' offset.
static void M_SlideOut(float *const side_x, float *const side_y)
{
    TIMER *const timer = &g_Player.options.timer;
    Timer_Tick(timer);
    float t = (float)timer->current / (float)M_OPTION_SLIDE_FRAMES;
    *side_y = 32.0f * t + -32.0f;
    t = t * t;
    t = 1.0f - t;
    *side_x = -16.0f * t + 24.0f;
    if (timer->current >= M_OPTION_SLIDE_FRAMES) {
        g_Player.options.state = PLAYER_OPTIONS_OUT;
    }
}

// Turns a slide back to state, from where the other one was.
static void M_TurnSlide(const PLAYER_OPTIONS state)
{
    TIMER *const timer = &g_Player.options.timer;
    g_Player.options.state = state;
    Timer_Set(timer, M_OPTION_SLIDE_FRAMES - timer->current);
}

// Moves the options with the player, and slides them in while focused
// and out otherwise.
static void M_MoveOptions(void)
{
    TIMER *const timer = &g_Player.options.timer;
    const bool focused = g_Player.move.focused;
    float side_x = 0.0f;
    float side_y = 0.0f;
    g_Player.options.pos[0] = g_Player.pos;
    g_Player.options.pos[1] = g_Player.pos;
    if (g_GameManager.player.power < M_OPTIONS_MIN_POWER) {
        g_Player.options.state = PLAYER_OPTIONS_NONE;
    } else if (g_Player.options.state == PLAYER_OPTIONS_NONE) {
        g_Player.options.state = PLAYER_OPTIONS_OUT;
    }
    switch (g_Player.options.state) {
    case PLAYER_OPTIONS_NONE:
        Timer_Set(timer, 0);
        break;
    case PLAYER_OPTIONS_OUT:
        side_x = 24.0f;
        Timer_Set(timer, 0);
        if (!focused) {
            break;
        }
        g_Player.options.state = PLAYER_OPTIONS_SLIDING_IN;
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_IN:
        M_SlideIn(&side_x, &side_y);
        if (!focused) {
            M_TurnSlide(PLAYER_OPTIONS_SLIDING_OUT);
            M_SlideOut(&side_x, &side_y);
        }
        break;
    case PLAYER_OPTIONS_IN:
        side_x = 8.0f;
        side_y = -32.0f;
        Timer_Set(timer, 0);
        if (focused) {
            break;
        }
        g_Player.options.state = PLAYER_OPTIONS_SLIDING_OUT;
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_OUT:
        M_SlideOut(&side_x, &side_y);
        if (focused) {
            M_TurnSlide(PLAYER_OPTIONS_SLIDING_IN);
            M_SlideIn(&side_x, &side_y);
        }
        break;
    }
    g_Player.options.pos[0].x -= side_x;
    g_Player.options.pos[1].x += side_x;
    g_Player.options.pos[0].y += side_y;
    g_Player.options.pos[1].y += side_y;
}

// Starts the turning script on a change of the horizontal move.
static void M_Turn(const float dx)
{
    const float last_x = g_Player.move.last_x;
    if (dx < 0.0f && last_x >= 0.0f) {
        Anm_StartScript(&g_Player.vm, M_SCRIPT_TURN_LEFT);
    } else if (dx == 0.0f && last_x < 0.0f) {
        Anm_StartScript(&g_Player.vm, M_SCRIPT_FROM_LEFT);
    }
    if (dx > 0.0f && last_x <= 0.0f) {
        Anm_StartScript(&g_Player.vm, M_SCRIPT_TURN_RIGHT);
    } else if (dx == 0.0f && last_x > 0.0f) {
        Anm_StartScript(&g_Player.vm, M_SCRIPT_FROM_RIGHT);
    }
}

// Moves the player by the direction held. Up wins over down, and right
// over left.
static void M_Move(void)
{
    const BUTTONS_SAMPLE *const held = &g_Buttons.held;
    const bool focused = held->focus;
    g_Player.move.focused = focused;
    const float straight =
        focused ? g_Player.move.speed_focused : g_Player.move.speed;
    const float diagonal = focused //
        ? g_Player.move.speed_diagonal_focused
        : g_Player.move.speed_diagonal;
    const float step = (held->up || held->down) && (held->left || held->right)
        ? diagonal
        : straight;
    float dx = 0.0f;
    float dy = 0.0f;
    if (held->right) {
        dx = step;
    } else if (held->left) {
        dx = -step;
    }
    if (held->up) {
        dy = -step;
    } else if (held->down) {
        dy = step;
    }
    M_Turn(dx);
    g_Player.move.last_x = dx;
    g_Player.pos.x += dx * g_Player.move.speed_scale_x;
    g_Player.pos.y += dy * g_Player.move.speed_scale_y;

    const PLAY_RECT *const area = &g_GameManager.player_area;
    if (g_Player.pos.x < area->x) {
        g_Player.pos.x = area->x;
    } else if (area->x + area->width < g_Player.pos.x) {
        g_Player.pos.x = area->x + area->width;
    }
    if (g_Player.pos.y < area->y) {
        g_Player.pos.y = area->y;
    } else if (area->y + area->height < g_Player.pos.y) {
        g_Player.pos.y = area->y + area->height;
    }
    g_Player.box.hitbox_min = Vec3_Sub(g_Player.pos, g_Player.box.hitbox_size);
    g_Player.box.hitbox_max = Vec3_Add(g_Player.pos, g_Player.box.hitbox_size);
    g_Player.box.graze_min = Vec3_Sub(g_Player.pos, g_Player.box.graze_size);
    g_Player.box.graze_max = Vec3_Add(g_Player.pos, g_Player.box.graze_size);
    M_MoveOptions();

    if (held->shoot && !Gui_IsMsgRunning()) {
        Player_StartFiring();
    }
}

static void M_StartBomb(void)
{
    g_GameManager.stats.bombs_used++;
    g_GameManager.player.bombs--;
    g_Player.bomb.running = true;
    Timer_Set(&g_Player.bomb.timer, 0);
    g_Player.bomb.duration = 999;
    Bomb_Update();
    Enemy_BombSpellCard();
    GameManager_SubRank(200);
}

static void M_DropItems(void)
{
    const VEC3 pos = g_Player.pos;
    g_GameManager.player.power_item_combo = 0;
    if (g_GameManager.player.lives > 0) {
        Item_Spawn(pos, ITEM_BIG_POWER, ITEM_THROWN);
        for (int32_t i = 0; i < 5; i++) {
            Item_Spawn(pos, ITEM_POWER, ITEM_THROWN);
        }
        if (g_GameManager.player.power <= 16) {
            g_GameManager.player.power = 0;
        } else {
            g_GameManager.player.power -= 16;
        }
    } else {
        for (int32_t i = 0; i < 5; i++) {
            Item_Spawn(pos, ITEM_FULL_POWER, ITEM_THROWN);
        }
        g_GameManager.player.power = 0;
        g_GameManager.score.next_extend = -1;
    }
    GameManager_SubRank(1600);
}

static void M_UpdateRespawning(void)
{
    PLAYER *const player = &g_Player;
    const int32_t frames = player->state.timer.current;
    player->state.respawn_clear_frames = M_RESPAWN_CLEAR_FRAMES;
    const float progress = 1.0f - (float)frames / (float)M_RESPAWN_FRAMES;
    player->vm.scale_y = 2.0f * progress + 1.0f;
    player->vm.scale_x = 1.0f - 1.0f * progress;
    player->vm.blend_add = true;
    player->move.speed_scale_y = 1.0f;
    player->move.speed_scale_x = 1.0f;
    player->vm.color =
        (uint32_t)(frames * 255 / M_RESPAWN_FRAMES) << 24 | 0xffffffu;
    player->state.bomb_window = 0;
    if (frames >= M_RESPAWN_FRAMES) {
        player->state.value = PLAYER_INVULNERABLE;
        player->vm.scale_x = 1.0f;
        player->vm.scale_y = 1.0f;
        player->vm.color = COLOR_WHITE;
        player->vm.blend_add = false;
        Timer_Set(&player->state.timer, M_INVULNERABLE_FRAMES);
        player->state.bomb_window = M_RESPAWN_BOMB_WINDOW;
    }
}

// Waits out the bomb window, which drops the items when it closes, then
// shrinks the player away. At the end, it starts the respawn at once, or
// opens the continue menu without starting it when no life is left.
static void M_UpdateDying(void)
{
    PLAYER *const player = &g_Player;
    if (player->state.bomb_window != 0) {
        player->state.bomb_window--;
        if (player->state.bomb_window == 0) {
            M_DropItems();
        }
        return;
    }
    const float frames = (float)player->state.timer.current;
    const float progress = frames / (float)M_DEATH_FRAMES;
    player->vm.scale_y = 3.0f * progress + 1.0f;
    player->vm.scale_x = 1.0f - 1.0f * progress;
    player->vm.color =
        (uint32_t)X87_Ftol(255.0f - frames * 255.0f / (float)M_DEATH_FRAMES)
            << 24
        | 0xffffffu;
    player->vm.blend_add = true;
    player->move.last_x = 0.0f;
    if (player->state.timer.current < M_DEATH_FRAMES) {
        return;
    }
    player->state.value = PLAYER_RESPAWNING;
    player->pos.x = g_GameManager.play_area.width / 2.0f;
    player->pos.y = g_GameManager.play_area.height - 64.0f;
    player->pos.z = 0.2f;
    Timer_Set(&player->state.timer, 0);
    player->vm.scale_x = 3.0f;
    player->vm.scale_y = 3.0f;
    Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    if (g_GameManager.player.lives <= 0) {
        g_GameManager.mode.in_continue_menu = true;
        Scene_Push(SCENE_GAME_OVER);
        return;
    }
    g_GameManager.player.lives--;
    if (g_GameManager.run.difficulty < DIFFICULTY_EXTRA
        && !g_GameManager.mode.in_practice) {
        g_GameManager.player.bombs = (int8_t)g_GameManager.run.start_bombs;
    } else {
        g_GameManager.player.bombs = 3;
    }
    M_UpdateRespawning();
}

static void M_UpdateInvulnerable(void)
{
    PLAYER *const player = &g_Player;
    player->state.timer.current -= 1;
    if (player->state.timer.current <= 0) {
        player->state.value = PLAYER_ALIVE;
        Timer_Set(&player->state.timer, 0);
        player->vm.color_op = false;
        player->vm.color = COLOR_WHITE;
    } else if (player->state.timer.current % 8 < 2) {
        player->vm.color_op = true;
        player->vm.color = COLOR_ARGB(0xff, 0x40, 0x40, 0x40);
    } else {
        player->vm.color_op = false;
        player->vm.color = COLOR_WHITE;
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    PLAYER *const player = &g_Player;
    if (g_GameManager.mode.frozen) {
        return CHAIN_CONTINUE;
    }
    // Clears only the sizes: a bomb that sets the size of a clear area
    // without its place reuses the place of the frame before.
    for (int32_t i = 0; i < PLAYER_BOMB_HIT_COUNT; i++) {
        player->bomb.hits[i].size.x = 0.0f;
    }
    for (int32_t i = 0; i < PLAYER_CLEAR_AREA_COUNT; i++) {
        player->bomb.clear_areas[i].width = 0.0f;
    }
    if (player->bomb.running) {
        Bomb_Update();
    } else if (
        !Gui_IsMsgRunning() && player->state.bomb_window != 0
        && g_GameManager.player.bombs > 0 && g_Buttons.pressed.bomb) {
        M_StartBomb();
    }
    if (player->state.value == PLAYER_DYING) {
        M_UpdateDying();
    } else if (player->state.value == PLAYER_RESPAWNING) {
        M_UpdateRespawning();
    }
    if (player->state.respawn_clear_frames != 0) {
        player->state.respawn_clear_frames--;
        Bullet_ClearAll();
    }
    if (player->state.value == PLAYER_INVULNERABLE) {
        M_UpdateInvulnerable();
    } else {
        Timer_Tick(&player->state.timer);
    }
    if (!M_IsDyingOrRespawning()) {
        M_Move();
    }
    Anm_Step(&player->vm);
    Player_UpdateShots();
    if (player->options.state != PLAYER_OPTIONS_NONE) {
        Anm_Step(&player->option_vms[0]);
        Anm_Step(&player->option_vms[1]);
    }
    player->homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    Player_UpdateFiring();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    Player_DrawShots(PLAYER_BULLET_FLYING);
    Bomb_Draw();
    PLAYER *const player = &g_Player;
    ANM_DRAW draw = GameManager_GetScreenDrawContext();
    draw.interpolate = true;
    player->vm.pos =
        (VEC3) { g_GameManager.play_area.x + player->pos.x,
                 g_GameManager.play_area.y + player->pos.y, 0.49f };
    if (!g_GameManager.mode.in_continue_menu) {
        Anm_DrawUnrotated(&player->vm, &draw);
        if (player->options.state != PLAYER_OPTIONS_NONE
            && (player->state.value == PLAYER_ALIVE
                || player->state.value == PLAYER_INVULNERABLE)) {
            for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
                player->option_vms[i].pos = player->options.pos[i];
                player->option_vms[i].pos.x += g_GameManager.play_area.x;
                player->option_vms[i].pos.y += g_GameManager.play_area.y;
                player->option_vms[i].pos.z = 0.491f;
                Anm_Draw(&player->option_vms[i], &draw);
            }
        }
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    Player_DrawShots(PLAYER_BULLET_HIT);
    return CHAIN_CONTINUE;
}

// Starts the player respawning with its timer past the end, so the first
// update makes it invulnerable at once and clears the bullets for 90
// frames.
static RESULT M_Added(void *const arg)
{
    static const char *const paths[] = {
        "data/player00.anm",
        "data/player01.anm",
    };
    PLAYER *const player = &g_Player;
    const uint8_t character = g_GameManager.run.character;
    if (character < ARRAY_SIZE(paths)) {
        if (!g_GameManager.mode.next_stage) {
            MUST(Anm_Load(M_ANM_SLOT, paths[character], M_FIRST_SPRITE));
        }
        Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    }
    player->pos.x = g_GameManager.play_area.width / 2.0f;
    player->pos.y = g_GameManager.play_area.height - 64.0f;
    player->pos.z = 0.49f;
    player->options.pos[0].z = 0.49f;
    player->options.pos[1].z = 0.49f;
    for (int32_t i = 0; i < PLAYER_BOMB_HIT_COUNT; i++) {
        player->bomb.hits[i].size.x = 0.0f;
    }
    player->box.hitbox_size = (VEC3) { 1.25f, 1.25f, 5.0f };
    player->box.graze_size = (VEC3) { 12.0f, 12.0f, 5.0f };
    const SHOT_TYPE *const shot_type = Player_GetShotType();
    player->move.speed = shot_type->speed;
    player->move.speed_focused = shot_type->speed_focused;
    player->move.speed_diagonal = shot_type->speed / X87_Sqrt(2.0f);
    player->move.speed_diagonal_focused =
        shot_type->speed_focused / X87_Sqrt(2.0f);
    player->state.value = PLAYER_RESPAWNING;
    Timer_Set(&player->state.timer, 120);
    player->options.state = PLAYER_OPTIONS_NONE;
    Anm_StartScript(&player->option_vms[0], M_SCRIPT_OPTION);
    Anm_StartScript(&player->option_vms[1], M_SCRIPT_OPTION + 1);
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        player->shots.bullets[i].state = PLAYER_BULLET_FREE;
    }
    Timer_Set(&player->shots.fire_timer, -1);
    player->bomb.running = false;
    for (int32_t i = 0; i < PLAYER_LASER_COUNT; i++) {
        Timer_Set(&player->shots.laser_timers[i], 0);
    }
    player->move.speed_scale_y = 1.0f;
    player->move.speed_scale_x = 1.0f;
    player->state.bomb_window = M_START_BOMB_WINDOW;
    return OK;
}

static void M_Deleted(void *const arg)
{
    if (!g_GameManager.mode.next_stage) {
        Anm_Free(M_ANM_SLOT);
    }
}

RESULT Player_Register(void)
{
    memset(&g_Player, 0, sizeof(g_Player));
    Timer_Set(&g_Player.state.timer, 0);
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_Draw2Elem, M_Draw2, nullptr);
    return Chain_AddDraw(&m_Draw2Elem, M_DRAW2_PRIORITY);
}

void Player_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Chain_Remove(&m_Draw2Elem);
}

float Player_AngleFrom(const VEC3 pos)
{
    const float x = g_Player.pos.x - pos.x;
    const float y = g_Player.pos.y - pos.y;
    if (y == 0.0f && x == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(y, x);
}

float Player_AngleTo(const VEC3 pos)
{
    const float x = pos.x - g_Player.pos.x;
    const float y = pos.y - g_Player.pos.y;
    if (y == 0.0f && x == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(y, x);
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (M_TouchesClearArea(min, max)) {
        return PLAYER_CONTACT_CLEARED;
    }
    if (!M_Overlap(
            g_Player.box.hitbox_min, g_Player.box.hitbox_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    if (g_Player.state.value == PLAYER_ALIVE) {
        M_Die();
    }
    return PLAYER_CONTACT_BOX;
}

PLAYER_CONTACT Player_CheckGraze(const VEC3 pos, const VEC3 size)
{
    const VEC3 min = {
        pos.x - size.x / 2.0f - M_GRAZE_MARGIN,
        pos.y - size.y / 2.0f - M_GRAZE_MARGIN,
        0.0f,
    };
    const VEC3 max = {
        size.x / 2.0f + pos.x + M_GRAZE_MARGIN,
        size.y / 2.0f + pos.y + M_GRAZE_MARGIN,
        0.0f,
    };
    if (M_TouchesClearArea(min, max)) {
        return PLAYER_CONTACT_CLEARED;
    }
    if (M_IsDyingOrRespawning()
        || !M_Overlap(
            g_Player.box.hitbox_min, g_Player.box.hitbox_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    M_Graze(pos);
    return PLAYER_CONTACT_BOX;
}

void Player_CheckLaserHit(
    const VEC3 pos, const VEC3 size, const VEC3 origin, const float angle,
    const bool can_graze)
{
    const VEC3 offset = Vec3_Sub(g_Player.pos, origin);
    VEC3 turned = {};
    Angle_Rotate2D(&turned, &offset, angle);
    const VEC3 center = Vec3_Add(turned, origin);
    const VEC3 hit_min = Vec3_Sub(center, g_Player.box.hitbox_size);
    const VEC3 hit_max = Vec3_Add(center, g_Player.box.hitbox_size);
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (M_Overlap(hit_min, hit_max, min, max)) {
        if (g_Player.state.value == PLAYER_ALIVE) {
            M_Die();
        }
        return;
    }
    if (!can_graze) {
        return;
    }
    min.x -= M_LASER_GRAZE_MARGIN;
    min.y -= M_LASER_GRAZE_MARGIN;
    max.x += M_LASER_GRAZE_MARGIN;
    max.y += M_LASER_GRAZE_MARGIN;
    if (!M_Overlap(hit_min, hit_max, min, max) || M_IsDyingOrRespawning()) {
        return;
    }
    M_Graze(g_Player.pos);
}

bool Player_TouchesGrazeBox(const VEC3 pos, const VEC3 size)
{
    if (g_Player.state.value != PLAYER_ALIVE
        && g_Player.state.value != PLAYER_INVULNERABLE) {
        return false;
    }
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    return M_Overlap(g_Player.box.graze_min, g_Player.box.graze_max, min, max);
}
