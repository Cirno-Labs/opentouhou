#include "th06/player/character.h"

#include "th06/anm.h"
#include "th06/bomb.h"
#include "th06/buttons.h"
#include "th06/effect_pool.h"
#include "th06/enemy.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/player/shot_type.h"
#include "th06/playfield.h"
#include "th06/session.h"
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

static PLAYER m_Player;
const PLAYER *const g_Player = &m_Player;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_Draw2Elem;

static const char *const m_SpritePaths[] = {
    "data/player00.anm",
    "data/player01.anm",
};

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
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[i];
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
    return m_Player.state.value == PLAYER_DYING
        || m_Player.state.value == PLAYER_RESPAWNING;
}

static void M_Graze(const VEC3 pos)
{
    if (!g_Bomb->running) {
        Session_AddGraze();
    }
    const VEC3 mid = Vec3_Scale(Vec3_Add(m_Player.pos, pos), 1.0f / 2.0f);
    EffectPool_Spawn(EFFECT_SMALL_PARTICLE, mid, 1, COLOR_WHITE);
    Session_AddScore(500);
    Session_AddRank(6);
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
}

static void M_Die(void)
{
    EnemyPool_FailSpellCard();
    EffectPool_Spawn(EFFECT_SHOCKWAVE, m_Player.pos, 1, M_COLOR_SHOCKWAVE);
    EffectPool_Spawn(M_EFFECT_DEATH, m_Player.pos, 16, COLOR_WHITE);
    m_Player.state.value = PLAYER_DYING;
    Timer_Set(&m_Player.state.timer, 0);
    Sound_PlayEffect(SOUND_EFFECT_PLAYER_DEATH);
    Session_AddDeaths(1);
    for (int32_t i = 0; i < PLAYER_LASER_COUNT; i++) {
        Timer_Set(&m_Player.shots.laser_timers[i], 2);
    }
}

// Moves a slide in one frame on, setting the options' offset.
static void M_SlideIn(float *const side_x, float *const side_y)
{
    TIMER *const timer = &m_Player.options.timer;
    Timer_Tick(timer);
    float t = (float)timer->current / (float)M_OPTION_SLIDE_FRAMES;
    *side_y = (1.0f - t) * 32.0f + -32.0f;
    t = t * t;
    *side_x = -16.0f * t + 24.0f;
    if (timer->current >= M_OPTION_SLIDE_FRAMES) {
        m_Player.options.state = PLAYER_OPTIONS_IN;
    }
}

// Moves a slide out one frame on, setting the options' offset.
static void M_SlideOut(float *const side_x, float *const side_y)
{
    TIMER *const timer = &m_Player.options.timer;
    Timer_Tick(timer);
    float t = (float)timer->current / (float)M_OPTION_SLIDE_FRAMES;
    *side_y = 32.0f * t + -32.0f;
    t = t * t;
    t = 1.0f - t;
    *side_x = -16.0f * t + 24.0f;
    if (timer->current >= M_OPTION_SLIDE_FRAMES) {
        m_Player.options.state = PLAYER_OPTIONS_OUT;
    }
}

// Turns a slide back to state, from where the other one was.
static void M_TurnSlide(const PLAYER_OPTIONS state)
{
    TIMER *const timer = &m_Player.options.timer;
    m_Player.options.state = state;
    Timer_Set(timer, M_OPTION_SLIDE_FRAMES - timer->current);
}

// Moves the options with the player, and slides them in while focused
// and out otherwise.
static void M_MoveOptions(void)
{
    TIMER *const timer = &m_Player.options.timer;
    const bool focused = m_Player.move.focused;
    float side_x = 0.0f;
    float side_y = 0.0f;
    m_Player.options.pos[0] = m_Player.pos;
    m_Player.options.pos[1] = m_Player.pos;
    if (g_Session->player.power < M_OPTIONS_MIN_POWER) {
        m_Player.options.state = PLAYER_OPTIONS_NONE;
    } else if (m_Player.options.state == PLAYER_OPTIONS_NONE) {
        m_Player.options.state = PLAYER_OPTIONS_OUT;
    }
    switch (m_Player.options.state) {
    case PLAYER_OPTIONS_NONE:
        Timer_Set(timer, 0);
        break;
    case PLAYER_OPTIONS_OUT:
        side_x = 24.0f;
        Timer_Set(timer, 0);
        if (!focused) {
            break;
        }
        m_Player.options.state = PLAYER_OPTIONS_SLIDING_IN;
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
        m_Player.options.state = PLAYER_OPTIONS_SLIDING_OUT;
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_OUT:
        M_SlideOut(&side_x, &side_y);
        if (focused) {
            M_TurnSlide(PLAYER_OPTIONS_SLIDING_IN);
            M_SlideIn(&side_x, &side_y);
        }
        break;
    }
    m_Player.options.pos[0].x -= side_x;
    m_Player.options.pos[1].x += side_x;
    m_Player.options.pos[0].y += side_y;
    m_Player.options.pos[1].y += side_y;
}

// Starts the turning script on a change of the horizontal move.
static void M_Turn(const float dx)
{
    const float last_x = m_Player.move.last_x;
    if (dx < 0.0f && last_x >= 0.0f) {
        Anm_StartScript(&m_Player.vm, M_SCRIPT_TURN_LEFT);
    } else if (dx == 0.0f && last_x < 0.0f) {
        Anm_StartScript(&m_Player.vm, M_SCRIPT_FROM_LEFT);
    }
    if (dx > 0.0f && last_x <= 0.0f) {
        Anm_StartScript(&m_Player.vm, M_SCRIPT_TURN_RIGHT);
    } else if (dx == 0.0f && last_x > 0.0f) {
        Anm_StartScript(&m_Player.vm, M_SCRIPT_FROM_RIGHT);
    }
}

// Moves the player by the direction held. Up wins over down, and right
// over left.
static void M_Move(void)
{
    const BUTTONS_SAMPLE *const held = &g_Buttons->held;
    const bool focused = held->focus;
    m_Player.move.focused = focused;
    const float straight =
        focused ? m_Player.move.speed_focused : m_Player.move.speed;
    const float diagonal = focused //
        ? m_Player.move.speed_diagonal_focused
        : m_Player.move.speed_diagonal;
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
    m_Player.move.last_x = dx;
    m_Player.pos.x += dx * m_Player.move.speed_scale_x;
    m_Player.pos.y += dy * m_Player.move.speed_scale_y;

    const PLAY_RECT *const area = &g_Playfield->player_area;
    if (m_Player.pos.x < area->x) {
        m_Player.pos.x = area->x;
    } else if (area->x + area->width < m_Player.pos.x) {
        m_Player.pos.x = area->x + area->width;
    }
    if (m_Player.pos.y < area->y) {
        m_Player.pos.y = area->y;
    } else if (area->y + area->height < m_Player.pos.y) {
        m_Player.pos.y = area->y + area->height;
    }
    m_Player.box.hitbox_min = Vec3_Sub(m_Player.pos, m_Player.box.hitbox_size);
    m_Player.box.hitbox_max = Vec3_Add(m_Player.pos, m_Player.box.hitbox_size);
    m_Player.box.graze_min = Vec3_Sub(m_Player.pos, m_Player.box.graze_size);
    m_Player.box.graze_max = Vec3_Add(m_Player.pos, m_Player.box.graze_size);
    M_MoveOptions();

    if (held->shoot && !Gui_IsMsgRunning()) {
        Player_StartFiring(&m_Player);
    }
}

// Applies what the bomb asks of the player in the current frame.
static void M_ApplyBomb(const BOMB_RESULT result)
{
    PLAYER *const player = &m_Player;
    player->move.speed_scale_y = result.speed_scale;
    player->move.speed_scale_x = result.speed_scale;
    if (result.invulnerable) {
        player->state.value = PLAYER_INVULNERABLE;
    }
}

static void M_StartBomb(void)
{
    Session_AddBombsUsed(1);
    const BOMB_RESULT result = Bomb_Start(m_Player.pos, m_Player.homing_target);
    Timer_Set(&m_Player.state.timer, result.invulnerable_frames);
    M_ApplyBomb(result);
    EnemyPool_BombSpellCard();
    Session_SubRank(200);
}

static void M_DropItems(PLAYER_RESULT *const result)
{
    Session_SetPowerItemCombo(0);
    result->drop_items = true;
    result->drop_pos = m_Player.pos;
    result->last_life = g_Session->player.lives <= 0;
    if (g_Session->player.lives > 0) {
        if (g_Session->player.power <= 16) {
            Session_SetPower(0);
        } else {
            Session_SetPower((uint16_t)(g_Session->player.power - 16));
        }
    } else {
        Session_SetPower(0);
        Session_EndExtends();
    }
    Gui_RedrawHudValue(GUI_HUD_POWER);
    Session_SubRank(1600);
}

static void M_UpdateRespawning(void)
{
    PLAYER *const player = &m_Player;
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
static void M_UpdateDying(PLAYER_RESULT *const result)
{
    PLAYER *const player = &m_Player;
    if (player->state.bomb_window != 0) {
        player->state.bomb_window--;
        if (player->state.bomb_window == 0) {
            M_DropItems(result);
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
    player->pos.x = g_Playfield->area.width / 2.0f;
    player->pos.y = g_Playfield->area.height - 64.0f;
    player->pos.z = 0.2f;
    Timer_Set(&player->state.timer, 0);
    player->vm.scale_x = 3.0f;
    player->vm.scale_y = 3.0f;
    Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    if (g_Session->player.lives <= 0) {
        result->out_of_lives = true;
        return;
    }
    Session_LoseLife();
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA
        && !g_Session->run.in_practice) {
        Session_SetBombs((int8_t)g_Session->run.start_bombs);
    } else {
        Session_SetBombs(3);
    }
    M_UpdateRespawning();
}

static void M_UpdateInvulnerable(void)
{
    PLAYER *const player = &m_Player;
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

PLAYER_RESULT Player_UpdateState(void)
{
    PLAYER *const player = &m_Player;
    PLAYER_RESULT result = {};
    if (GameTime_IsFrozen()) {
        return result;
    }
    Bomb_ClearAreas();
    if (g_Bomb->running) {
        M_ApplyBomb(Bomb_Update(player->pos, player->homing_target));
    } else if (
        !Gui_IsMsgRunning() && player->state.bomb_window != 0
        && g_Session->player.bombs > 0 && g_Buttons->pressed.bomb) {
        M_StartBomb();
    }
    if (player->state.value == PLAYER_DYING) {
        M_UpdateDying(&result);
    } else if (player->state.value == PLAYER_RESPAWNING) {
        M_UpdateRespawning();
    }
    if (player->state.respawn_clear_frames != 0) {
        player->state.respawn_clear_frames--;
        result.clear_bullets = true;
    }
    if (player->state.value == PLAYER_INVULNERABLE) {
        M_UpdateInvulnerable();
    } else {
        Timer_Tick(&player->state.timer);
    }
    return result;
}

void Player_UpdateMove(void)
{
    PLAYER *const player = &m_Player;
    if (GameTime_IsFrozen()) {
        return;
    }
    if (!M_IsDyingOrRespawning()) {
        M_Move();
    }
    Anm_Step(&player->vm);
    Player_UpdateShots(player);
    if (player->options.state != PLAYER_OPTIONS_NONE) {
        Anm_Step(&player->option_vms[0]);
        Anm_Step(&player->option_vms[1]);
    }
    player->homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    Player_UpdateFiring(player);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    Player_DrawShots(&m_Player, PLAYER_BULLET_FLYING);
    Bomb_Draw(m_Player.pos);
    PLAYER *const player = &m_Player;
    ANM_DRAW draw = Playfield_GetScreenDraw();
    draw.interpolate = true;
    player->vm.pos = (VEC3) {
        g_Playfield->area.x + player->pos.x,
        g_Playfield->area.y + player->pos.y,
        0.49f,
    };
    if (!g_Session->run.out_of_lives) {
        Anm_DrawUnrotated(&player->vm, &draw);
        if (player->options.state != PLAYER_OPTIONS_NONE
            && (player->state.value == PLAYER_ALIVE
                || player->state.value == PLAYER_INVULNERABLE)) {
            for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
                player->option_vms[i].pos = player->options.pos[i];
                player->option_vms[i].pos.x += g_Playfield->area.x;
                player->option_vms[i].pos.y += g_Playfield->area.y;
                player->option_vms[i].pos.z = 0.491f;
                Anm_Draw(&player->option_vms[i], &draw);
            }
        }
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    Player_DrawShots(&m_Player, PLAYER_BULLET_HIT);
    return CHAIN_CONTINUE;
}

// Starts the player respawning with its timer past the end, so the first
// update makes it invulnerable at once and clears the bullets for 90
// frames.
static RESULT M_Added(void *const arg)
{
    PLAYER *const player = &m_Player;
    const uint8_t character = g_Session->run.character;
    if (character < ARRAY_SIZE(m_SpritePaths)) {
        if (!g_Session->run.stage_cleared) {
            MUST(
                Anm_Load(M_ANM_SLOT, m_SpritePaths[character], M_FIRST_SPRITE));
        }
        Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    }
    player->pos.x = g_Playfield->area.width / 2.0f;
    player->pos.y = g_Playfield->area.height - 64.0f;
    player->pos.z = 0.49f;
    player->options.pos[0].z = 0.49f;
    player->options.pos[1].z = 0.49f;
    player->box.hitbox_size = (VEC3) { 1.25f, 1.25f, 5.0f };
    player->box.graze_size = (VEC3) { 12.0f, 12.0f, 5.0f };
    player->shot_type =
        &g_ShotTypes[g_Session->run.character * 2 + g_Session->run.shot_type];
    player->move.speed = player->shot_type->speed;
    player->move.speed_focused = player->shot_type->speed_focused;
    player->move.speed_diagonal = player->shot_type->speed / X87_Sqrt(2.0f);
    player->move.speed_diagonal_focused =
        player->shot_type->speed_focused / X87_Sqrt(2.0f);
    player->state.value = PLAYER_RESPAWNING;
    Timer_Set(&player->state.timer, 120);
    player->options.state = PLAYER_OPTIONS_NONE;
    Anm_StartScript(&player->option_vms[0], M_SCRIPT_OPTION);
    Anm_StartScript(&player->option_vms[1], M_SCRIPT_OPTION + 1);
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        player->shots.bullets[i].state = PLAYER_BULLET_FREE;
    }
    Timer_Set(&player->shots.fire_timer, -1);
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
    if (!g_Session->run.stage_cleared) {
        Anm_Free(M_ANM_SLOT);
    }
}

RESULT Player_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    memset(&m_Player, 0, sizeof(m_Player));
    Bomb_Reset();
    Timer_Set(&m_Player.state.timer, 0);
    Chain_InitElem(&m_CalcElem, calc, nullptr);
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

float Player_GetAngleFrom(const VEC3 pos)
{
    const float x = m_Player.pos.x - pos.x;
    const float y = m_Player.pos.y - pos.y;
    if (y == 0.0f && x == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(y, x);
}

float Player_GetAngleTo(const VEC3 pos)
{
    const float x = pos.x - m_Player.pos.x;
    const float y = pos.y - m_Player.pos.y;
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
            m_Player.box.hitbox_min, m_Player.box.hitbox_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    if (m_Player.state.value == PLAYER_ALIVE) {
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
            m_Player.box.hitbox_min, m_Player.box.hitbox_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    M_Graze(pos);
    return PLAYER_CONTACT_BOX;
}

void Player_CheckLaserHit(
    const VEC3 pos, const VEC3 size, const VEC3 origin, const float angle,
    const bool can_graze)
{
    const VEC3 offset = Vec3_Sub(m_Player.pos, origin);
    VEC3 turned = {};
    Angle_Rotate2D(&turned, &offset, angle);
    const VEC3 center = Vec3_Add(turned, origin);
    const VEC3 hit_min = Vec3_Sub(center, m_Player.box.hitbox_size);
    const VEC3 hit_max = Vec3_Add(center, m_Player.box.hitbox_size);
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (M_Overlap(hit_min, hit_max, min, max)) {
        if (m_Player.state.value == PLAYER_ALIVE) {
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
    M_Graze(m_Player.pos);
}

bool Player_TouchesGrazeBox(const VEC3 pos, const VEC3 size)
{
    if (m_Player.state.value != PLAYER_ALIVE
        && m_Player.state.value != PLAYER_INVULNERABLE) {
        return false;
    }
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    return M_Overlap(m_Player.box.graze_min, m_Player.box.graze_max, min, max);
}

bool Player_IsBombing(void)
{
    return g_Bomb->running;
}

void Player_SetHomingTarget(const VEC3 pos)
{
    m_Player.homing_target = pos;
}

int32_t Player_CalcDamage(
    const VEC3 pos, const VEC3 size, bool *const hit_by_bomb)
{
    return Player_CalcShotDamage(&m_Player, pos, size, hit_by_bomb);
}
