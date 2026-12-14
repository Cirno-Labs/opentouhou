#include "th07/player/character.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/bomb.h"
#include "th07/buttons.h"
#include "th07/effect_pool.h"
#include "th07/enemy.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/player/shots.h"
#include "th07/playfield.h"
#include "th07/replay.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 8
#define M_DRAW_PRIORITY 6
#define M_DRAW2_PRIORITY 8
#define M_ANM_SLOT 10
#define M_FIRST_SPRITE 0x400
#define M_SCRIPT_STILL 0x400
#define M_SCRIPT_TURN_LEFT 0x401
#define M_SCRIPT_FROM_LEFT 0x402
#define M_SCRIPT_TURN_RIGHT 0x403
#define M_SCRIPT_FROM_RIGHT 0x404
#define M_SCRIPT_OPTION 0x480
#define M_FAN_ANGLE 0.22439948f
#define M_AIM_MIN -MATH_PI_RATIO(7, 10)
#define M_AIM_MAX -MATH_PI_RATIO(3, 10)
#define M_AIM_SNAP 0.031415928f
#define M_AIM_RETURN 0.062831856f
#define M_OPTION_SLIDE_FRAMES 8
#define M_DEATH_FRAMES 30
#define M_RESPAWN_FRAMES 30
#define M_START_FRAMES 120
#define M_INVULNERABLE_FRAMES 240
#define M_RESPAWN_CLEAR_FRAMES 60
#define M_BORDER_FRAMES 540
#define M_BORDER_FADE_FRAMES 30
#define M_BORDER_PLUS 50000
#define M_AFTER_BORDER_FRAMES 40
#define M_BOMB_WINDOW_GAIN 6
#define M_GRAZE_MARGIN 20.0f
#define M_LASER_GRAZE_MARGIN 48.0f
#define M_SAKUYA 2
#define M_SHOT_TYPE_B 1
#define M_BREAK_SPARKS 0x20
#define M_BOSS_MARKERS 3 // of the four
#define M_SLOT_FOCUS 2
#define M_SLOT_SHOCKWAVE 3
#define M_SLOT_BORDER 4
#define M_AURA_SCALE 0.0625f
#define M_AURA_COLOR 0xff4040u
#define M_EFFECT_DEATH ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_EFFECT_GRAZE ((EFFECT_TYPE)(EFFECT_PARTICLE + 4))
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)
#define M_COLOR_GRAZE_BORDER COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_COLOR_BLINK COLOR_ARGB(0xff, 0x40, 0x40, 0x40)
#define M_COLOR_BORDER_BLINK COLOR_ARGB(0xff, 0xff, 0x00, 0x00)

static PLAYER m_Player;
const PLAYER *const g_Player = &m_Player;

// Holds the update element and the two draw elements of the player.
typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM draw2;
} PLAYER_ELEMS;

static PLAYER_ELEMS m_Elems;

static const char *const m_ShotPaths[] = {
    "data/ply00a.sht", "data/ply00b.sht", "data/ply01a.sht",
    "data/ply01b.sht", "data/ply02a.sht", "data/ply02b.sht",
};

static const char *const m_FocusedShotPaths[] = {
    "data/ply00as.sht", "data/ply00bs.sht", "data/ply01as.sht",
    "data/ply01bs.sht", "data/ply02as.sht", "data/ply02bs.sht",
};

static const char *const m_SpritePaths[] = {
    "data/player00.anm",
    "data/player01.anm",
    "data/player02.anm",
};

static bool M_KeepsSprites(void)
{
    return g_Session->run.stage_cleared;
}

static bool M_IsSakuyaB(void)
{
    return g_Session->run.character == M_SAKUYA
        && g_Session->run.shot_type == M_SHOT_TYPE_B;
}

static bool M_IsDyingOrRespawning(void)
{
    return m_Player.state.value == PLAYER_DYING
        || m_Player.state.value == PLAYER_RESPAWNING;
}

static int32_t M_Cherry(void)
{
    return g_Session->cherry.value - g_Session->cherry.offset;
}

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

static void M_EndEffect(EFFECT **const effect)
{
    if (*effect != nullptr) {
        (*effect)->active = false;
        *effect = nullptr;
    }
}

// Breaks the Border: the player is invulnerable for 40 frames, and a
// circle around it clears the bullets.
static void M_BreakBorder(void)
{
    PLAYER *const player = &m_Player;
    M_EndEffect(&player->effects.border);
    EFFECT *effect = EffectPool_SpawnReserved(
        EFFECT_BORDER, player->pos, M_SLOT_BORDER, COLOR_WHITE);
    ANM_VM *const vm = &effect->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_SCALE], 0);
    vm->interp_length[ANM_INTERP_SCALE] = M_BORDER_FADE_FRAMES;
    vm->interp_ease[ANM_INTERP_SCALE] = ANM_EASE_LINEAR;
    vm->scale_from = (VEC2) { 0.0625f, 0.0625f };
    vm->scale_to = (VEC2) { 1.3f, 1.3f };
    Timer_Set(&vm->interp_time[ANM_INTERP_ALPHA], 0);
    vm->interp_length[ANM_INTERP_ALPHA] = M_BORDER_FADE_FRAMES;
    vm->interp_ease[ANM_INTERP_ALPHA] = ANM_EASE_IN2;
    vm->color_from = (vm->color_from & 0xffffffu) | (vm->color & 0xff000000u);
    vm->color_to &= 0xffffffu;
    vm->int_vars[0] = M_BORDER_FADE_FRAMES;
    player->effects.border = effect;
    EnemyPool_FailSpellCard();
    player->border_state = PLAYER_BORDER_NONE;
    player->state.value = PLAYER_INVULNERABLE;
    Timer_Set(&player->state.timer, M_AFTER_BORDER_FRAMES);
    player->state.bomb_cooldown = M_AFTER_BORDER_FRAMES;
    Session_SetBorder(0);
    Bomb_AddClearCircle(player->pos, 32.0f, 16.0f, 50, ITEM_BORDER_STAR);
    float angle = -MATH_PI;
    for (int32_t i = 0; i < M_BREAK_SPARKS; i++, angle += MATH_PI / 16.0f) {
        effect = EffectPool_Spawn(EFFECT_DIVERGE, player->pos, 1, COLOR_WHITE);
        effect->axis.x = X87_Cos(angle);
        effect->axis.y = X87_Sin(angle);
    }
    Sound_PlayEffect(SOUND_EFFECT_SHOT_0);
    Sound_PlayEffect(SOUND_EFFECT_BONUS);
    Replay_MarkEvent(REPLAY_EVENT_BORDER_BROKEN);
}

// Sets clear_item and returns true when the box touches a clear area. A
// circle tests only the center of the box.
static bool M_TouchesClearArea(const VEC3 pos, const VEC3 size)
{
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        const BOMB_CLEAR_AREA *const area = &g_Bomb->clear_areas[i];
        if (area->width != 0.0f) {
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
            if (!M_Overlap(area_min, area_max, min, max)) {
                continue;
            }
        } else if (area->radius != 0.0f) {
            const float x = pos.x - area->x;
            const float y = pos.y - area->y;
            if (!(x * x + y * y < area->radius * area->radius)) {
                continue;
            }
        } else {
            continue;
        }
        m_Player.clear_item = area->item;
        return true;
    }
    return false;
}

static void M_Graze(const VEC3 pos)
{
    const bool border = m_Player.border_state == PLAYER_BORDER_RUNNING;
    const bool focused = m_Player.move.focused;
    if (!g_Bomb->running) {
        Session_AddGraze();
    }
    const VEC3 mid = Vec3_Scale(Vec3_Add(m_Player.pos, pos), 1.0f / 2.0f);
    if (border && !focused) {
        EffectPool_Spawn(M_EFFECT_GRAZE, mid, 3, M_COLOR_GRAZE_BORDER);
    } else {
        EffectPool_Spawn(M_EFFECT_GRAZE, mid, 1, COLOR_WHITE);
    }
    Session_AddRank(6);
    Sound_PlayEffect(SOUND_EFFECT_GRAZE);
    EnemyPool_AddGrazeBonus(2500 + M_Cherry() / 1500 * 20);
    Session_AddScore(2000);
    if (border) {
        const int32_t gain = focused ? 30 : 80;
        Session_RaiseCherryMax(gain);
        Session_AddCherry(gain);
    }
}

static void M_Die(void)
{
    Session_DrawChecksumKeys();
    EffectPool_SpawnReserved(
        EFFECT_SHOCKWAVE, m_Player.pos, M_SLOT_SHOCKWAVE, M_COLOR_SHOCKWAVE);
    EffectPool_Spawn(M_EFFECT_DEATH, m_Player.pos, 16, COLOR_WHITE);
    m_Player.state.value = PLAYER_DYING;
    Timer_Set(&m_Player.state.timer, 0);
    Sound_PlayEffect(SOUND_EFFECT_PLAYER_DEATH);
}

// Marks the hit, then breaks a running Border or kills a live player.
// Returns whether the player was neither in the Border nor alive.
static bool M_Hit(void)
{
    Replay_MarkEvent(REPLAY_EVENT_HIT);
    if (m_Player.state.value == PLAYER_IN_BORDER) {
        M_BreakBorder();
        return false;
    }
    if (m_Player.state.value != PLAYER_ALIVE) {
        return true;
    }
    Session_DrawLifeChecksumKeys();
    M_Die();
    return false;
}

static float M_SlideT(const TIMER *const timer)
{
    return Timer_GetFloat(timer) / (float)M_OPTION_SLIDE_FRAMES;
}

static void M_StartFocusAura(void)
{
    m_Player.effects.focus = EffectPool_SpawnReserved(
        EFFECT_PLAYER_AURA, m_Player.pos, M_SLOT_FOCUS, COLOR_WHITE);
}

static void M_EndFocusAura(void)
{
    if (m_Player.effects.focus != nullptr) {
        m_Player.effects.focus->vm.pending_interrupt = 1;
    }
}

// Turns a slide or fan back to state, from where the other one was, and
// starts or ends the focus aura with it.
static void M_TurnOptions(const PLAYER_OPTIONS state)
{
    TIMER *const timer = &m_Player.options.timer;
    m_Player.options.state = state;
    Timer_Set(timer, M_OPTION_SLIDE_FRAMES - timer->current);
    if (state == PLAYER_OPTIONS_SLIDING_IN) {
        M_StartFocusAura();
    } else {
        M_EndFocusAura();
    }
}

// Moves a slide in one frame on, setting the options' offset.
static void M_SlideIn(float *const side_x, float *const side_y)
{
    TIMER *const timer = &m_Player.options.timer;
    Timer_TickAt(timer, GameTime_GetSpeed());
    float t = M_SlideT(timer);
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
    Timer_TickAt(timer, GameTime_GetSpeed());
    float t = M_SlideT(timer);
    *side_y = 32.0f * t + -32.0f;
    t = t * t;
    t = 1.0f - t;
    *side_x = -16.0f * t + 24.0f;
    if (timer->current >= M_OPTION_SLIDE_FRAMES) {
        m_Player.options.state = PLAYER_OPTIONS_OUT;
    }
}

// Slides the options in beside the player while focused, and out while
// not.
static void M_SlideOptions(void)
{
    TIMER *const timer = &m_Player.options.timer;
    const bool focused = m_Player.move.focused;
    float side_x = 0.0f;
    float side_y = 0.0f;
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
        M_StartFocusAura();
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_IN:
        M_SlideIn(&side_x, &side_y);
        if (!focused) {
            M_TurnOptions(PLAYER_OPTIONS_SLIDING_OUT);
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
        M_EndFocusAura();
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_OUT:
        M_SlideOut(&side_x, &side_y);
        if (focused) {
            M_TurnOptions(PLAYER_OPTIONS_SLIDING_IN);
            M_SlideIn(&side_x, &side_y);
        }
        break;
    }
    m_Player.options.pos[0].x -= side_x;
    m_Player.options.pos[1].x += side_x;
    m_Player.options.pos[0].y += side_y;
    m_Player.options.pos[1].y += side_y;
}

// Returns 24 pixels along the aim angle turned by offset.
static VEC3 M_Along(const float offset)
{
    VEC3 along = {};
    X87_SinCosScale(
        m_Player.shots.aim_angle + offset, 24.0f, &along.x, &along.y);
    return along;
}

// Places the options of a fan at t, from beside the player (0) to the
// spread either side of the aim angle (1).
static void M_FanAt(const float t)
{
    const VEC3 side = M_Along(MATH_HALF_PI);
    VEC3 spread = M_Along(M_FAN_ANGLE);
    spread.x = (spread.x - side.x) * t + side.x;
    spread.y = (spread.y - side.y) * t + side.y;
    m_Player.options.pos[1].x += spread.x;
    m_Player.options.pos[1].y += spread.y;
    spread = M_Along(-M_FAN_ANGLE);
    spread.x = (spread.x + side.x) * t - side.x;
    spread.y = (spread.y + side.y) * t - side.y;
    m_Player.options.pos[0].x += spread.x;
    m_Player.options.pos[0].y += spread.y;
}

// Moves a fan one frame on, out while spreading and back otherwise.
static void M_Fan(const bool spreading)
{
    TIMER *const timer = &m_Player.options.timer;
    Timer_TickAt(timer, GameTime_GetSpeed());
    const float t = M_SlideT(timer);
    M_FanAt(spreading ? t : 1.0f - t);
    if (timer->current >= M_OPTION_SLIDE_FRAMES) {
        m_Player.options.state =
            spreading ? PLAYER_OPTIONS_IN : PLAYER_OPTIONS_OUT;
    }
}

// Fans Sakuya B's options out along the aim angle while focused, and back
// beside the player while not.
static void M_FanOptions(void)
{
    TIMER *const timer = &m_Player.options.timer;
    const bool focused = m_Player.move.focused;
    VEC3 offset;
    switch (m_Player.options.state) {
    case PLAYER_OPTIONS_NONE:
        Timer_Set(timer, 0);
        break;
    case PLAYER_OPTIONS_OUT:
        offset = M_Along(MATH_HALF_PI);
        Timer_Set(timer, 0);
        if (!focused) {
            m_Player.options.pos[0].x -= offset.x;
            m_Player.options.pos[1].x += offset.x;
            m_Player.options.pos[0].y -= offset.y;
            m_Player.options.pos[1].y += offset.y;
            break;
        }
        m_Player.options.state = PLAYER_OPTIONS_SLIDING_IN;
        M_StartFocusAura();
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_IN:
        if (!focused) {
            M_TurnOptions(PLAYER_OPTIONS_SLIDING_OUT);
        }
        M_Fan(focused);
        break;
    case PLAYER_OPTIONS_IN:
        Timer_Set(timer, 0);
        if (focused) {
            offset = M_Along(M_FAN_ANGLE);
            m_Player.options.pos[1].x += offset.x;
            m_Player.options.pos[1].y += offset.y;
            offset = M_Along(-M_FAN_ANGLE);
            m_Player.options.pos[0].x += offset.x;
            m_Player.options.pos[0].y += offset.y;
            break;
        }
        m_Player.options.state = PLAYER_OPTIONS_SLIDING_OUT;
        M_EndFocusAura();
        [[fallthrough]];
    case PLAYER_OPTIONS_SLIDING_OUT:
        if (focused) {
            M_TurnOptions(PLAYER_OPTIONS_SLIDING_IN);
        }
        M_Fan(focused);
        break;
    }
}

// Turns the aim angle against the horizontal move, within 54 degrees of
// straight up, and back up while still.
static void M_Aim(void)
{
    float *const angle = &m_Player.shots.aim_angle;
    if (m_Player.move.delta_x != 0.0f) {
        const float step =
            -(m_Player.move.delta_x / 4.0f) * MATH_PI / 5.0f / 10.0f;
        *angle -= step;
        if (*angle < M_AIM_MIN) {
            *angle = M_AIM_MIN;
        } else if (*angle > M_AIM_MAX) {
            *angle = M_AIM_MAX;
        }
    } else if (fabsf(*angle - -MATH_HALF_PI) > M_AIM_SNAP) {
        *angle += *angle < -MATH_HALF_PI //
            ? M_AIM_RETURN * GameTime_GetSpeed()
            : -M_AIM_RETURN * GameTime_GetSpeed();
    } else {
        *angle = -MATH_HALF_PI;
    }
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

// Moves the player by the direction held, at the game speed, then the
// options, and fires and aims while the shot button is held. Up wins over
// down, and right over left.
static void M_HandleInput(void)
{
    PLAYER *const player = &m_Player;
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    const bool focused = held.focus;
    player->move.focused = focused;
    const SHOT_TYPE *const shot_type = &player->shot_type;
    const float straight =
        focused ? shot_type->speed_focused : shot_type->speed;
    const float diagonal =
        focused ? shot_type->speed_diagonal_focused : shot_type->speed_diagonal;
    const float step = (held.up || held.down) && (held.left || held.right)
        ? diagonal
        : straight;
    float dx = 0.0f;
    float dy = 0.0f;
    if (held.right) {
        dx = step;
    } else if (held.left) {
        dx = -step;
    }
    if (held.up) {
        dy = -step;
    } else if (held.down) {
        dy = step;
    }
    M_Turn(dx);
    player->move.last_x = dx;
    player->move.delta_x =
        dx * player->move.speed_scale_x * GameTime_GetSpeed();
    const float delta_y = dy * player->move.speed_scale_y * GameTime_GetSpeed();
    player->pos.x += player->move.delta_x;
    player->pos.y += delta_y;

    const PLAY_RECT *const area = &g_Playfield->player_area;
    if (player->pos.x < area->x) {
        player->pos.x = area->x;
    } else if (area->x + area->width < player->pos.x) {
        player->pos.x = area->x + area->width;
    }
    if (player->pos.y < area->y) {
        player->pos.y = area->y;
    } else if (area->y + area->height < player->pos.y) {
        player->pos.y = area->y + area->height;
    }
    player->box.hitbox_min = Vec3_Sub(player->pos, player->box.hitbox_size);
    player->box.hitbox_max = Vec3_Add(player->pos, player->box.hitbox_size);
    player->box.graze_min = Vec3_Sub(player->pos, player->box.graze_size);
    player->box.graze_max = Vec3_Add(player->pos, player->box.graze_size);
    player->box.collect_min = Vec3_Sub(player->pos, player->box.collect_size);
    player->box.collect_max = Vec3_Add(player->pos, player->box.collect_size);

    player->options.pos[0] = player->pos;
    player->options.pos[1] = player->pos;
    if (M_IsSakuyaB()) {
        M_FanOptions();
    } else {
        M_SlideOptions();
    }

    if (held.shoot && !Gui_IsMsgRunning()) {
        Player_StartFiring(player);
        if (!focused) {
            M_Aim();
        }
    }
}

static void M_UpdateAreas(void)
{
    Bomb_ClearAreas();
    for (int32_t i = 0; i < PLAYER_LASER_BOX_COUNT; i++) {
        m_Player.laser_boxes[i].size.x = 0.0f;
    }
}

// Replaces the bomb aura with a spell circle that shrinks over the
// invulnerable frames, turning the other way. The old aura stops but keeps
// its slot.
static void M_StartBombAura(void)
{
    PLAYER *const player = &m_Player;
    if (player->effects.bomb_aura != nullptr) {
        player->effects.bomb_aura->active = false;
    }
    EFFECT *const effect = EffectPool_SpawnReserved(
        EFFECT_SPELL_CIRCLE, player->pos, 0, COLOR_WHITE);
    ANM_VM *const vm = &effect->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_SCALE], 0);
    vm->interp_length[ANM_INTERP_SCALE] = player->state.timer.current;
    vm->interp_ease[ANM_INTERP_SCALE] = ANM_EASE_LINEAR;
    vm->scale_from = (VEC2) { vm->scale_x, vm->scale_y };
    vm->scale_to = (VEC2) { M_AURA_SCALE, M_AURA_SCALE };
    vm->int_vars[0] = player->state.timer.current;
    vm->rotation_speed.z *= -1.0f;
    vm->color = (vm->color & 0xff000000u) | M_AURA_COLOR;
    player->effects.bomb_aura = effect;
}

// Applies what the bomb asks of the player in the current frame.
static void M_ApplyBomb(const BOMB_RESULT result)
{
    PLAYER *const player = &m_Player;
    player->state.bomb_started = result.flat_star_score;
    player->move.speed_scale_y = result.speed_scale;
    player->move.speed_scale_x = result.speed_scale;
    if (result.invulnerable) {
        player->state.value = PLAYER_INVULNERABLE;
    }
}

static void M_StartBomb(void)
{
    PLAYER *const player = &m_Player;
    Replay_MarkEvent(REPLAY_EVENT_BOMB);
    Session_AddBombsUsed(1);
    Session_AddBombs(-1);
    const BOMB_RESULT result =
        Bomb_Start(player->move.focused, player->pos, player->homing_target);
    Timer_Set(&player->state.timer, result.invulnerable_frames);
    M_StartBombAura();
    M_ApplyBomb(result);
    EnemyPool_BombSpellCard();
    Session_SubRank(200);
    player->state.bomb_window += M_BOMB_WINDOW_GAIN;
    if (player->state.bomb_window > player->shot_type.bomb_window) {
        player->state.bomb_window = player->shot_type.bomb_window;
    }
}

// Ends the Border on the bomb button, starts a pending one, and runs or
// starts a bomb.
static void M_UpdateBomb(PLAYER_RESULT *const result)
{
    PLAYER *const player = &m_Player;
    const bool bomb_held = Buttons_DecodeWord(g_Buttons->play_word).bomb;
    if (player->border_state != PLAYER_BORDER_NONE && !g_Bomb->running
        && bomb_held) {
        M_BreakBorder();
        player->state.bomb_started = false;
        result->collect_items = true;
        return;
    }
    if (player->border_state == PLAYER_BORDER_PENDING) {
        Player_StartBorder();
    }
    if (player->state.bomb_cooldown != 0) {
        player->state.bomb_cooldown--;
    }
    if (g_Bomb->running) {
        M_ApplyBomb(Bomb_Update(player->pos, player->homing_target));
        return;
    }
    if (!Gui_IsMsgRunning() && player->state.bomb_window != 0
        && X87_Ftol(g_Session->player.bombs) > 0
        && player->state.bomb_cooldown == 0 && bomb_held) {
        M_StartBomb();
    } else {
        player->state.bomb_started = false;
    }
}

static void M_DropItems(PLAYER_RESULT *const result)
{
    PLAYER *const player = &m_Player;
    result->drop_items = true;
    result->drop_pos = player->pos;
    result->last_life = X87_Ftol(g_Session->player.lives) <= 0;
    if (X87_Ftol(g_Session->player.lives) > 0) {
        if (X87_Ftol(g_Session->player.power) <= 16) {
            Session_SetPower(0.0f);
            Session_DrawChecksumKeys();
        } else {
            Session_AddPower(-16);
        }
        int32_t loss =
            X87_Ftol((float)M_Cherry() * player->shot_type.death_cherry_share);
        const int32_t cap =
            g_Session->run.character != M_SAKUYA ? 100000 : 60000;
        if (loss > cap) {
            loss = cap;
        }
        loss -= loss % 10;
        Session_LoseCherry(loss);
    } else {
        Session_SetPower(0.0f);
        Session_DrawChecksumKeys();
    }
}

static void M_UpdateRespawning(void)
{
    PLAYER *const player = &m_Player;
    const int32_t frames = player->state.timer.current;
    player->state.respawn_clear_frames = M_RESPAWN_CLEAR_FRAMES;
    const float progress =
        1.0f - Timer_GetFloat(&player->state.timer) / (float)M_RESPAWN_FRAMES;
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
        player->state.bomb_window = player->shot_type.bomb_window;
    }
}

// Waits out the bomb window, which breaks a running Border, and takes the
// life when it closes, then shrinks the player away. Returns whether the
// respawn starts in the same frame: false when no life is left, which
// opens the continue menu.
static bool M_UpdateDying(PLAYER_RESULT *const result)
{
    PLAYER *const player = &m_Player;
    if (player->state.bomb_window != 0) {
        if (player->border_state == PLAYER_BORDER_RUNNING) {
            M_BreakBorder();
            return false;
        }
        player->state.bomb_window--;
        if (player->state.bomb_window == 0) {
            Replay_MarkEvent(REPLAY_EVENT_DEATH);
            Session_SetPowerItemCombo(0);
            EnemyPool_FailSpellCard();
            Session_AddDeaths(1);
            M_DropItems(result);
            Session_SubRank(1600);
        }
        return false;
    }
    const float frames = Timer_GetFloat(&player->state.timer);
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
        return false;
    }
    player->state.value = PLAYER_RESPAWNING;
    player->pos.x = g_Playfield->area.width / 2.0f;
    player->pos.y = g_Playfield->area.height - 64.0f;
    player->pos.z = 0.2f;
    Timer_Set(&player->state.timer, 0);
    player->vm.scale_x = 3.0f;
    player->vm.scale_y = 3.0f;
    Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    if (X87_Ftol(g_Session->player.lives) <= 0) {
        result->out_of_lives = true;
        return false;
    }
    Session_AddLives(-1);
    Session_SetBombs((float)X87_Ftol(player->shot_type.bombs));
    return true;
}

// Blinks the player red and tints the stage through the Border, fading
// the tint in over its first 30 frames and out over its last 30.
static void M_ShowBorder(void)
{
    const int32_t frames = m_Player.state.timer.current;
    m_Player.vm.color = frames % 4 < 2 ? M_COLOR_BORDER_BLINK : COLOR_WHITE;
    uint8_t shade;
    if (frames >= M_BORDER_FRAMES - M_BORDER_FADE_FRAMES) {
        const int32_t fade =
            (M_BORDER_FRAMES - frames) * 80 / M_BORDER_FADE_FRAMES;
        shade = (uint8_t)(0x80 - fade);
    } else if (frames < M_BORDER_FADE_FRAMES) {
        shade = (uint8_t)(0x80 - frames * 80 / M_BORDER_FADE_FRAMES);
    } else {
        shade = 0x30;
    }
    Stage_SetTint(
        0x80000000u | (uint32_t)shade << 16 | (uint32_t)shade << 8 | shade);
}

static void M_UpdateInvulnerable(void)
{
    PLAYER *const player = &m_Player;
    if (player->effects.bomb_aura != nullptr) {
        player->effects.bomb_aura->pos = player->pos;
    }
    Timer_SubAt(&player->state.timer, 1, GameTime_GetSpeed());
    if (player->state.timer.current <= 0) {
        M_EndEffect(&player->effects.bomb_aura);
        player->state.value = PLAYER_ALIVE;
        Timer_Set(&player->state.timer, 0);
        player->vm.color = COLOR_WHITE;
    } else if (player->state.timer.current % 8 < 2) {
        player->vm.color = M_COLOR_BLINK;
    } else {
        player->vm.color = COLOR_WHITE;
    }
}

// Runs the plus down with the Border's frames left, and ends the Border
// when they run out.
static void M_UpdateInBorder(void)
{
    PLAYER *const player = &m_Player;
    if (player->effects.border != nullptr) {
        player->effects.border->pos = player->pos;
    }
    int32_t plus = player->state.timer.current * M_BORDER_PLUS
        / player->state.border_length.current;
    if (plus < 0) {
        plus = 0;
    }
    Session_SetBorder(plus);
    Timer_SubAt(&player->state.timer, 1, GameTime_GetSpeed());
    if (player->state.timer.current <= 0) {
        player->vm.color = COLOR_WHITE;
        Player_EndBorder();
    } else {
        M_ShowBorder();
    }
}

static void M_UpdateState(PLAYER_RESULT *const result)
{
    PLAYER *const player = &m_Player;
    if (player->state.respawn_clear_frames != 0) {
        player->state.respawn_clear_frames--;
        result->clear_bullets = true;
    }
    if (player->state.value == PLAYER_INVULNERABLE) {
        M_UpdateInvulnerable();
    } else if (player->state.value == PLAYER_IN_BORDER) {
        M_UpdateInBorder();
    } else {
        Timer_TickAt(&player->state.timer, GameTime_GetSpeed());
    }
}

// Clears the targets for the enemy update, and hides the cherry summary
// while the player is under it, in the bottom left corner.
static void M_ResetTargets(void)
{
    PLAYER *const player = &m_Player;
    player->homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    player->aim_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    player->target_found = false;
    const int16_t interrupt = g_AsciiText->summary_interrupt;
    if (player->pos.y >= 400.0f) {
        if (interrupt != 2 && player->pos.x < 160.0f) {
            Ascii_SetSummaryInterrupt(2);
        } else if (interrupt == 2 && player->pos.x > 160.0f) {
            Ascii_SetSummaryInterrupt(3);
        }
    } else if (interrupt == 2) {
        Ascii_SetSummaryInterrupt(3);
    }
}

PLAYER_RESULT Player_UpdateState(void)
{
    PLAYER *const player = &m_Player;
    PLAYER_RESULT result = {};
    M_UpdateAreas();
    M_UpdateBomb(&result);
    if (player->state.value == PLAYER_DYING) {
        if (M_UpdateDying(&result)) {
            M_UpdateRespawning();
        }
    } else if (player->state.value == PLAYER_RESPAWNING) {
        M_UpdateRespawning();
    }
    M_UpdateState(&result);
    return result;
}

void Player_UpdateMove(void)
{
    PLAYER *const player = &m_Player;
    if (!M_IsDyingOrRespawning()) {
        M_HandleInput();
    }
    Anm_Step(&player->vm);
    if (player->options.state != PLAYER_OPTIONS_NONE) {
        Anm_Step(&player->option_vms[0]);
        Anm_Step(&player->option_vms[1]);
    }
    Player_UpdateShots(player);
    Player_UpdateFiring(player);
    M_ResetTargets();
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    PLAYER *const player = &m_Player;
    const ANM_DRAW draw = Playfield_GetDraw();
    Player_DrawShots(player, PLAYER_BULLET_FLYING, &draw);
    if (g_Bomb->running) {
        Bomb_Draw(player->pos, &draw);
    }
    if (!g_Session->run.out_of_lives) {
        player->vm.pos = (VEC3) {
            g_Playfield->area.x + player->pos.x,
            g_Playfield->area.y + player->pos.y,
            0.0f,
        };
        Anm_DrawUnrotated(&player->vm, &draw);
        if (player->options.state != PLAYER_OPTIONS_NONE
            && (player->state.value == PLAYER_ALIVE
                || player->state.value == PLAYER_IN_BORDER
                || player->state.value == PLAYER_INVULNERABLE)) {
            for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
                player->option_vms[i].pos = (VEC3) {
                    g_Playfield->area.x + player->options.pos[i].x,
                    g_Playfield->area.y + player->options.pos[i].y,
                    0.0f,
                };
            }
            for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
                Anm_Draw(&player->option_vms[i], &draw);
            }
        }
    }
    // The draw blinks and tints too, as the original does.
    if (player->state.value == PLAYER_IN_BORDER
        && player->state.timer.current > 0) {
        M_ShowBorder();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    const ANM_DRAW draw = Playfield_GetDraw();
    Player_DrawShots(&m_Player, PLAYER_BULLET_HIT, &draw);
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    PLAYER *const player = &m_Player;
    const uint8_t shot = g_Session->run.shot_index;
    if (shot >= ARRAY_SIZE(m_ShotPaths)) {
        return FAIL("no shot type %d", shot);
    }
    MUST(Player_LoadShotType(m_ShotPaths[shot], &player->shot_type));
    MUST(Player_LoadShotType(
        m_FocusedShotPaths[shot], &player->shot_type_focused));
    const uint8_t character = g_Session->run.character;
    if (!M_KeepsSprites() && character < ARRAY_SIZE(m_SpritePaths)) {
        MUST(Anm_Load(M_ANM_SLOT, m_SpritePaths[character], M_FIRST_SPRITE));
    }
    Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    player->pos.x = g_Playfield->area.width / 2.0f;
    player->pos.y = g_Playfield->area.height - 64.0f;
    player->pos.z = 0.49f;
    player->options.pos[0].z = 0.49f;
    player->options.pos[1].z = 0.49f;
    for (int32_t i = 0; i < PLAYER_LASER_BOX_COUNT; i++) {
        player->laser_boxes[i].size.x = 0.0f;
    }
    const float hitbox = player->shot_type.hitbox_size / 2.0f;
    player->box.hitbox_size = (VEC3) { hitbox, hitbox, 5.0f };
    const float graze = player->shot_type.graze_size / 2.0f;
    player->box.graze_size = (VEC3) { graze, graze, 5.0f };
    player->box.collect_size = (VEC3) { 12.0f, 12.0f, 5.0f };
    player->state.value = PLAYER_RESPAWNING;
    Timer_Set(&player->state.timer, M_START_FRAMES);
    player->options.state = PLAYER_OPTIONS_OUT;
    Anm_StartScript(&player->option_vms[0], M_SCRIPT_OPTION);
    Anm_StartScript(&player->option_vms[1], M_SCRIPT_OPTION + 1);
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        player->shots.bullets[i].state = PLAYER_BULLET_FREE;
    }
    Timer_Set(&player->shots.fire_timer, -1);
    player->shots.aim_angle = -MATH_HALF_PI;
    player->move.speed_scale_y = 1.0f;
    player->move.speed_scale_x = 1.0f;
    player->state.bomb_window = player->shot_type.bomb_window;
    if (!M_KeepsSprites()) {
        Ascii_SetSummaryInterrupt(1);
    }
    for (int32_t i = 0; i < M_BOSS_MARKERS; i++) {
        Ascii_InterruptBossMarker(i, 2);
    }
    if (Session_FillBorder(0)) {
        Player_StartBorder();
    }
    return OK;
}

static void M_Deleted(void *const arg)
{
    if (!M_KeepsSprites()) {
        Anm_Free(M_ANM_SLOT);
        Ascii_SetSummaryInterrupt(99);
        for (int32_t i = 0; i < M_BOSS_MARKERS; i++) {
            Ascii_InterruptBossMarker(i, 99);
        }
    }
    Player_FreeShotType(&m_Player.shot_type);
    Player_FreeShotType(&m_Player.shot_type_focused);
}

static void M_ShowFull(const int32_t previous)
{
    if (g_Session->cherry.value >= g_Session->cherry.max
        && previous != g_Session->cherry.value) {
        Gui_ShowCherryFullPopup(
            g_Session->cherry.value - g_Session->cherry.offset);
    }
}

RESULT Player_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    memset(&m_Player, 0, sizeof(m_Player));
    Bomb_Reset();
    Timer_Set(&m_Player.state.timer, 0);
    Chain_InitElem(&m_Elems.calc, calc, nullptr);
    m_Elems.calc.added = M_Added;
    m_Elems.calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_Elems.calc, M_CALC_PRIORITY));
    Chain_InitElem(&m_Elems.draw, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_Elems.draw, M_DRAW_PRIORITY));
    Chain_InitElem(&m_Elems.draw2, M_Draw2, nullptr);
    return Chain_AddDraw(&m_Elems.draw2, M_DRAW2_PRIORITY);
}

void Player_Remove(void)
{
    Chain_Remove(&m_Elems.calc);
    Chain_Remove(&m_Elems.draw);
    Chain_Remove(&m_Elems.draw2);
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

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    m_Player.clear_item = ITEM_STAR;
    if (M_TouchesClearArea(pos, size)) {
        return PLAYER_CONTACT_CLEARED;
    }
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (!M_Overlap(
            m_Player.box.hitbox_min, m_Player.box.hitbox_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    M_Hit();
    return PLAYER_CONTACT_BOX;
}

PLAYER_CONTACT Player_CheckGraze(const VEC3 pos, const VEC3 size)
{
    m_Player.clear_item = ITEM_STAR;
    if (M_TouchesClearArea(pos, size)) {
        return PLAYER_CONTACT_CLEARED;
    }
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
    if (M_IsDyingOrRespawning()
        || !M_Overlap(
            m_Player.box.graze_min, m_Player.box.graze_max, min, max)) {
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
    turned.z = 0.0f;
    const VEC3 center = Vec3_Add(turned, origin);
    const VEC3 hit_min = Vec3_Sub(center, m_Player.box.hitbox_size);
    const VEC3 hit_max = Vec3_Add(center, m_Player.box.hitbox_size);
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (M_Overlap(hit_min, hit_max, min, max)) {
        M_Hit();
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

bool Player_TouchesCollectBox(const VEC3 pos, const VEC3 size)
{
    const PLAYER_STATE state = m_Player.state.value;
    if (state != PLAYER_ALIVE && state != PLAYER_INVULNERABLE
        && state != PLAYER_IN_BORDER) {
        return false;
    }
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    return M_Overlap(
        m_Player.box.collect_min, m_Player.box.collect_max, min, max);
}

void Player_StartBorder(void)
{
    PLAYER *const player = &m_Player;
    if (g_Bomb->running || Gui_IsMsgRunning()) {
        player->border_state = PLAYER_BORDER_PENDING;
        return;
    }
    switch (player->state.value) {
    case PLAYER_RESPAWNING:
    case PLAYER_INVULNERABLE:
        player->border_state = PLAYER_BORDER_PENDING;
        return;
    case PLAYER_DYING:
        if (player->state.bomb_window != 0) {
            M_BreakBorder();
        } else {
            player->border_state = PLAYER_BORDER_PENDING;
        }
        return;
    default:
        break;
    }
    Timer_Set(&player->state.timer, M_BORDER_FRAMES);
    player->state.border_length = player->state.timer;
    player->border_state = PLAYER_BORDER_RUNNING;
    player->state.value = PLAYER_IN_BORDER;
    if (player->effects.border != nullptr) {
        player->effects.border->active = false;
    }
    M_EndEffect(&player->effects.bomb_aura);
    EFFECT *const effect = EffectPool_SpawnReserved(
        EFFECT_BORDER, player->pos, M_SLOT_BORDER, COLOR_WHITE);
    ANM_VM *const vm = &effect->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_SCALE], 0);
    vm->interp_length[ANM_INTERP_SCALE] = player->state.timer.current;
    vm->interp_ease[ANM_INTERP_SCALE] = ANM_EASE_LINEAR;
    vm->scale_from = (VEC2) { 1.0f, 1.0f };
    vm->scale_to = (VEC2) { 0.25f, 0.25f };
    vm->int_vars[0] = player->state.timer.current;
    vm->rotation_speed.z *= -1.0f;
    player->effects.border = effect;
    Gui_ShowBorderStartPopup();
    Sound_PlayEffect(SOUND_EFFECT_BORDER);
    Sound_PlayEffect(SOUND_EFFECT_BONUS_2);
    Replay_MarkEvent(REPLAY_EVENT_BORDER);
}

void Player_EndBorder(void)
{
    PLAYER *const player = &m_Player;
    Session_RaiseCherryMax(10000);
    Session_AddCherry(10000);
    const int32_t bonus = M_Cherry() * 10;
    Session_AddScore(bonus);
    Gui_ShowBorderBonusPopup(bonus);
    Session_SetBorder(0);
    Sound_PlayEffect(SOUND_EFFECT_BONUS);
    if (player->state.value == PLAYER_RESPAWNING) {
        player->vm.scale_x = 1.0f;
        player->vm.scale_y = 1.0f;
        player->vm.color = COLOR_WHITE;
        player->vm.blend_add = false;
        player->state.bomb_window = player->shot_type.bomb_window;
    }
    player->state.value = PLAYER_INVULNERABLE;
    Timer_Set(&player->state.timer, M_AFTER_BORDER_FRAMES);
    player->state.bomb_cooldown = M_AFTER_BORDER_FRAMES;
    player->border_state = PLAYER_BORDER_NONE;
    M_EndEffect(&player->effects.border);
}

void Player_AddCherry(const int32_t amount)
{
    const int32_t previous = Session_AddCherry(amount);
    if (amount > 0 && m_Player.border_state == PLAYER_BORDER_NONE
        && Session_FillBorder(amount)) {
        Player_StartBorder();
    }
    M_ShowFull(previous);
}

void Player_AddCherryNoPlus(const int32_t amount)
{
    M_ShowFull(Session_AddCherry(amount));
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

void Player_SetAimTarget(const VEC3 pos)
{
    m_Player.aim_target = pos;
}

void Player_MarkTargetFound(void)
{
    m_Player.target_found = true;
}
