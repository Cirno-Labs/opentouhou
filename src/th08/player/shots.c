#include "th08/player/shots.h"

#include "th08/anm.h"
#include "th08/bomb.h"
#include "th08/buttons.h"
#include "th08/effect_pool.h"
#include "th08/enemy.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player/character.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <math.h>
#include <string.h>

#define M_FIRE_FRAMES 20
#define M_FIRST_STAGE_FRAME 20
#define M_NO_TARGET -100.0f
#define M_FACING_CHASE 3 // a homing option's facing while it chases
#define M_NO_TRAIL -999.0f
#define M_TRAIL_SET -900.0f
#define M_HOMING_FRAMES 40
#define M_TRAIL_LASER_FRAMES 999
#define M_LASER_CUT_FRAMES 20
#define M_LASER_FADE_FRAMES 70
#define M_LASER_FAST_FRAMES 100
#define M_MAX_SHOT_DAMAGE_TAKEN 50
#define M_BOMB_TABLE_FRAME 60
#define M_SCRIPT_SHOT 10
#define M_SCRIPT_HIT 11
#define M_SPARK_HITS 8
#define M_BOX_SPARK_HITS 4
#define M_OPTION_SCRIPT_HOMING (PLAYER_FIRST_SCRIPT + 0x12)
#define M_OPTION_SCRIPT_SWIRL (PLAYER_FIRST_SCRIPT + 0x15)
#define M_OPTION_SCRIPT_CIRCLING (PLAYER_FIRST_SCRIPT + 0x18)
#define M_OPTION_SCRIPT_FRONT (PLAYER_FIRST_SCRIPT + 0x1d)
#define M_OPTION_LEAVE_FRAMES 16
#define M_OPTION_TURN_FRAMES 12 // before circling options turn
#define M_EFFECT_SHOT_HIT ((EFFECT_TYPE)(EFFECT_PARTICLE + 1))
#define M_EFFECT_OPTION_TRAIL ((EFFECT_TYPE)47)
#define M_COLOR_RED_SHOT 0xff4040u
#define M_COLOR_PLAIN 0xffffffu
#define M_COLOR_HIGH_LASER 0xffd0b0u
#define M_COLOR_TRAIL COLOR_ARGB(0x80, 0x40, 0x50, 0x80)
#define M_COLOR_SWIRL COLOR_ARGB(0x80, 0x60, 0x20, 0x50)
#define M_COLOR_TRAIL_FOCUSED COLOR_ARGB(0xff, 0xf0, 0x50, 0x80)
#define M_COLOR_FOCUSED_OPTION COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_COLOR_UNFOCUSED_OPTION COLOR_ARGB(0xff, 0x80, 0xff, 0xff)
#define M_GHOST_TEAM_UNFOCUSED 12 // the row of m_OptionKinds

// The options of each character, by index: rows 0 to 3 those of the teams
// focused, 4 to 11 those of the characters alone, 12 the Ghost Team's
// unfocused.
static const PLAYER_OPTION_KIND m_OptionKinds[13][PLAYER_OPTION_COUNT] = {
    { PLAYER_OPTION_HOMING },
    { PLAYER_OPTION_FRONT },
    {
        PLAYER_OPTION_CIRCLING,
        PLAYER_OPTION_CIRCLING,
        PLAYER_OPTION_CIRCLING,
        PLAYER_OPTION_CIRCLING,
    },
    { PLAYER_OPTION_SWIRL, PLAYER_OPTION_SWIRL },
    {},
    { PLAYER_OPTION_HOMING },
    {},
    { PLAYER_OPTION_FRONT },
    {},
    {
        PLAYER_OPTION_FOLLOWING_CIRCLING,
        PLAYER_OPTION_FOLLOWING_CIRCLING,
        PLAYER_OPTION_FOLLOWING_CIRCLING,
        PLAYER_OPTION_FOLLOWING_CIRCLING,
    },
    { PLAYER_OPTION_NONE, PLAYER_OPTION_NONE, PLAYER_OPTION_TINTED_TRAILING },
    { PLAYER_OPTION_SWIRL, PLAYER_OPTION_SWIRL },
    { PLAYER_OPTION_NONE, PLAYER_OPTION_NONE, PLAYER_OPTION_TRAILING },
};

// The points beside the player that circling options circle, by index, and
// the angles they start at and turn by.
static const VEC3 m_CircleOffsets[PLAYER_OPTION_COUNT] = {
    { -30.0f, -16.0f, 0.0f },
    { -10.0f, -32.0f, 0.0f },
    { 10.0f, -32.0f, 0.0f },
    { 30.0f, -16.0f, 0.0f },
};

static const float m_CircleStarts[PLAYER_OPTION_COUNT] = {
    0.0f,
    MATH_PI,
    0.0f,
    MATH_PI,
};

static const float m_CircleTurns[PLAYER_OPTION_COUNT] = {
    0.02617994f,
    -0.034906585f,
    0.034906585f,
    -0.02617994f,
};

// The angles that trailing options turn to by the direction of the player,
// from 1.
static const float m_DirectionAngles[8] = {
    MATH_HALF_PI,     -MATH_HALF_PI,        0.0f,
    MATH_PI,          MATH_QUARTER_PI,      MATH_PI_RATIO(3, 4),
    -MATH_QUARTER_PI, -MATH_PI_RATIO(3, 4),
};

static bool M_IsBombing(void)
{
    return g_Session->fight.bomb;
}

static void M_SetRgb(ANM_VM *const vm, const uint32_t rgb)
{
    vm->color = (vm->color & 0xff000000u) | rgb;
}

static void M_Box(
    const VEC3 pos, const VEC3 size, VEC3 *const min, VEC3 *const max)
{
    min->x = pos.x - size.x * 0.5f;
    min->y = pos.y - size.y * 0.5f;
    max->x = size.x * 0.5f + pos.x;
    max->y = size.y * 0.5f + pos.y;
}

// Options

static void M_StartOption(
    PLAYER_OPTION *const option, const PLAYER_OPTION_KIND kind,
    const int32_t index)
{
    memset(option, 0, sizeof(*option));
    option->kind = kind;
    if (kind == PLAYER_OPTION_NONE) {
        return;
    }
    option->state = PLAYER_OPTION_STARTING;
    option->index = index;
}

static void M_StartOptions(PLAYER *const player, const int32_t row)
{
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        M_StartOption(&player->options[i], m_OptionKinds[row][i], i);
    }
}

static void M_LeaveOption(PLAYER_OPTION *const option)
{
    if (option->state != PLAYER_OPTION_OFF
        && option->state != PLAYER_OPTION_LEAVING) {
        option->state = PLAYER_OPTION_LEAVING;
        Timer_Set(&option->timer, 0);
    }
}

// Fades a leaving option out and turns it off after 16 frames.
static void M_RunLeaving(PLAYER_OPTION *const option)
{
    if (option->timer.current == 0) {
        option->vm.pending_interrupt = 5;
    }
    if (option->timer.current > M_OPTION_LEAVE_FRAMES) {
        option->state = PLAYER_OPTION_OFF;
        option->kind = PLAYER_OPTION_NONE;
    }
}

static VEC3 M_Polar(const float angle, const float radius)
{
    VEC3 out = {};
    X87_SinCosScale(angle, radius, &out.x, &out.y);
    return out;
}

static VEC3 M_Ease(const VEC3 from, const VEC3 to, const float rate)
{
    return Vec3_Add(Vec3_Scale(Vec3_Sub(to, from), rate), from);
}

static void M_Face(PLAYER_OPTION *const option, const int32_t facing)
{
    option->vm.pending_interrupt = facing == 0 ? 1 : 2;
    option->facing = facing;
    const bool flipped = option->vm.scale_x < 0.0f;
    if (flipped != (facing == 2)) {
        option->vm.scale_x = -option->vm.scale_x;
    }
}

// Eases a homing option's velocity to a sixteenth of the way to target.
static void M_EaseOption(PLAYER_OPTION *const option, const VEC3 target)
{
    VEC3 accel = Vec3_Sub(target, option->pos);
    accel = Vec3_Scale(accel, 1.0f / 16.0f);
    const VEC3 pull = Vec3_Scale(Vec3_Sub(accel, option->velocity), 0.2f);
    option->velocity = Vec3_Add(option->velocity, pull);
    option->pos = Vec3_Add(option->pos, option->velocity);
    if (fabsf(option->velocity.x) < 0.05f) {
        option->velocity.x = 0.0f;
    }
}

// Eases a homing option 96 above the player, at least at y 32, and turns
// its sprite the way it drifts. Once it has run 10 frames, it chases the
// homing enemy while the player fires; otherwise the homing enemy is
// forgotten.
static void M_RunHoming(PLAYER *const player, PLAYER_OPTION *const option)
{
    VEC3 target = player->pos;
    target.y -= 96.0f;
    if (target.y < 32.0f) {
        target.y = 32.0f;
    }
    M_EaseOption(option, target);
    const int32_t was = option->facing;
    if (player->shots.fire_timer.current >= 0 && player->homing_enemy != nullptr
        && option->timer.current >= 10) {
        option->vm.pending_interrupt = 3;
        option->facing = M_FACING_CHASE;
    } else {
        player->homing_enemy = nullptr;
    }
    const float vx = option->velocity.x;
    const int32_t facing = vx < 0.0f ? 1 : vx > 0.0f ? 2 : 0;
    if (facing != was) {
        M_Face(option, facing);
    }
}

// Eases a homing option to 32 below the homing enemy, at least at y 32,
// until the enemy goes or the player stops firing.
static void M_ChaseEnemy(PLAYER *const player, PLAYER_OPTION *const option)
{
    if (player->homing_enemy != nullptr) {
        VEC3 target = player->homing_enemy->move.abs_pos;
        target.y += 32.0f;
        if (target.y < 32.0f) {
            target.y = 32.0f;
        }
        M_EaseOption(option, target);
    }
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    if ((player->shots.fire_timer.current < 0 && !held.shoot)
        || player->homing_enemy == nullptr) {
        player->homing_enemy = nullptr;
        option->vm.pending_interrupt = 1;
        option->facing = 0;
    }
}

static void M_UpdateHoming(PLAYER *const player, PLAYER_OPTION *const option)
{
    switch (option->state) {
    case PLAYER_OPTION_STARTING:
        Anm_StartScript(&option->vm, M_OPTION_SCRIPT_HOMING);
        option->pos = player->pos;
        option->pos.y -= 96.0f;
        if (option->pos.y < 32.0f) {
            option->pos.y = 32.0f;
        }
        option->state = PLAYER_OPTION_RUNNING;
        player->homing_enemy = nullptr;
        break;
    case PLAYER_OPTION_RUNNING:
        if (option->facing == M_FACING_CHASE) {
            M_ChaseEnemy(player, option);
        } else {
            M_RunHoming(player, option);
        }
        break;
    default:
        M_RunLeaving(option);
        break;
    }
}

static void M_UpdateFront(PLAYER *const player, PLAYER_OPTION *const option)
{
    if (option->state == PLAYER_OPTION_STARTING) {
        Anm_StartScript(&option->vm, M_OPTION_SCRIPT_FRONT);
        option->state = PLAYER_OPTION_RUNNING;
    }
    if (option->state == PLAYER_OPTION_LEAVING || !M_IsBombing()) {
        option->pos = player->pos;
        option->pos.y -= 32.0f;
    }
    if (option->state == PLAYER_OPTION_LEAVING) {
        M_RunLeaving(option);
    }
}

// Starts a circling option on its point beside the player.
static void M_StartCircling(PLAYER *const player, PLAYER_OPTION *const option)
{
    Anm_StartScript(&option->vm, M_OPTION_SCRIPT_CIRCLING);
    option->state = PLAYER_OPTION_RUNNING;
    option->center = Vec3_Add(player->pos, m_CircleOffsets[option->index]);
    option->orbit_angle = m_CircleStarts[option->index];
}

static void M_Circle(PLAYER_OPTION *const option)
{
    if (option->timer.current > M_OPTION_TURN_FRAMES) {
        option->orbit_angle = Angle_AddNormalize(
            option->orbit_angle, m_CircleTurns[option->index]);
    }
}

static void M_UpdateCircling(PLAYER *const player, PLAYER_OPTION *const option)
{
    if (option->state == PLAYER_OPTION_LEAVING) {
        M_RunLeaving(option);
        return;
    }
    if (option->state == PLAYER_OPTION_STARTING) {
        M_StartCircling(player, option);
    }
    M_Circle(option);
    option->pos = Vec3_Add(M_Polar(option->orbit_angle, 8.0f), option->center);
}

static void M_UpdateFollowingCircling(
    PLAYER *const player, PLAYER_OPTION *const option)
{
    if (option->state == PLAYER_OPTION_LEAVING) {
        M_RunLeaving(option);
        return;
    }
    if (option->state == PLAYER_OPTION_STARTING) {
        M_StartCircling(player, option);
    }
    M_Circle(option);
    option->vm.color = M_COLOR_FOCUSED_OPTION;
    option->pos = M_Polar(option->orbit_angle, 8.0f);
    if (!player->move.focused) {
        const VEC3 target =
            Vec3_Add(player->pos, m_CircleOffsets[option->index]);
        option->vm.color = M_COLOR_UNFOCUSED_OPTION;
        option->center = M_Ease(option->center, target, 0.2f);
    }
    option->pos = Vec3_Add(option->pos, option->center);
    option->pos.z = 0.0f;
    EffectPool_Spawn(M_EFFECT_OPTION_TRAIL, option->pos, 1, M_COLOR_SWIRL);
}

// Turns the angle of a trailing option towards the way the player moves:
// at once from more than a quarter turn away, else by 7% of the way.
static void M_TurnToMove(PLAYER *const player, PLAYER_OPTION *const option)
{
    const int32_t direction = player->move.direction;
    if (direction < 1 || direction > 8) {
        return;
    }
    float target = m_DirectionAngles[direction - 1];
    float distance = fabsf(option->angle - target);
    if (distance > MATH_PI) {
        target += option->angle > target ? MATH_TWO_PI : -MATH_TWO_PI;
        distance = fabsf(option->angle - target);
    }
    if (distance > MATH_HALF_PI) {
        option->angle = target;
    } else {
        option->angle =
            Angle_AddNormalize((target - option->angle) * 0.07f, option->angle);
    }
}

static void M_UpdateTrailing(
    PLAYER *const player, PLAYER_OPTION *const option, const bool tinted)
{
    const VEC3 oldest = player->history[PLAYER_HISTORY_COUNT - 1];
    if (option->state == PLAYER_OPTION_LEAVING) {
        M_RunLeaving(option);
        return;
    }
    if (option->state == PLAYER_OPTION_STARTING) {
        Anm_StartScript(&option->vm, M_OPTION_SCRIPT_SWIRL);
        option->state = PLAYER_OPTION_RUNNING;
        option->center = oldest;
        option->orbit_angle = 0.0f;
        option->angle = -MATH_HALF_PI;
    }
    option->orbit_angle = Angle_AddNormalize(option->orbit_angle, 0.05235988f);
    option->pos = M_Polar(option->orbit_angle, 8.0f);
    option->center = M_Ease(option->center, oldest, 0.05f);
    option->pos = Vec3_Add(option->pos, option->center);
    option->pos.z = 0.0f;
    if (!tinted) {
        EffectPool_Spawn(M_EFFECT_OPTION_TRAIL, option->pos, 1, M_COLOR_TRAIL);
        M_TurnToMove(player, option);
        return;
    }
    option->vm.color = M_COLOR_FOCUSED_OPTION;
    if (player->move.focused) {
        EffectPool_Spawn(
            M_EFFECT_OPTION_TRAIL, option->pos, 1, M_COLOR_TRAIL_FOCUSED);
        return;
    }
    option->vm.color = COLOR_WHITE;
    // Standing still keeps the angle, and spawns no trail.
    if (player->move.direction == 0) {
        return;
    }
    M_TurnToMove(player, option);
    EffectPool_Spawn(M_EFFECT_OPTION_TRAIL, option->pos, 1, M_COLOR_TRAIL);
}

static void M_UpdateSwirl(PLAYER *const player, PLAYER_OPTION *const option)
{
    VEC3 target = player->pos;
    if (option->state == PLAYER_OPTION_LEAVING) {
        M_RunLeaving(option);
        return;
    }
    if (option->state == PLAYER_OPTION_STARTING) {
        Anm_StartScript(&option->vm, M_OPTION_SCRIPT_SWIRL);
        option->state = PLAYER_OPTION_RUNNING;
        option->center = target;
        option->orbit_angle = option->index == 0 ? 0.0f : -MATH_PI;
    }
    const bool left = option->index == 0;
    target.x += left ? -32.0f : 32.0f;
    option->orbit_angle = Angle_AddNormalize(
        option->orbit_angle, left ? 0.05235988f : -0.05235988f);
    option->pos = M_Polar(option->orbit_angle, 6.0f);
    option->center = M_Ease(option->center, target, 0.09f);
    option->pos = Vec3_Add(option->pos, option->center);
    option->pos.z = 0.0f;
    EffectPool_Spawn(M_EFFECT_OPTION_TRAIL, option->pos, 1, M_COLOR_SWIRL);
}

static void M_UpdateOption(PLAYER *const player, PLAYER_OPTION *const option)
{
    switch (option->kind) {
    case PLAYER_OPTION_HOMING:
        M_UpdateHoming(player, option);
        break;
    case PLAYER_OPTION_FRONT:
        M_UpdateFront(player, option);
        break;
    case PLAYER_OPTION_CIRCLING:
        M_UpdateCircling(player, option);
        break;
    case PLAYER_OPTION_FOLLOWING_CIRCLING:
        M_UpdateFollowingCircling(player, option);
        break;
    case PLAYER_OPTION_TRAILING:
        M_UpdateTrailing(player, option, false);
        break;
    case PLAYER_OPTION_TINTED_TRAILING:
        M_UpdateTrailing(player, option, true);
        break;
    case PLAYER_OPTION_SWIRL:
        M_UpdateSwirl(player, option);
        break;
    default:
        break;
    }
}

void Player_ResetShots(PLAYER *const player)
{
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        player->shots.bullets[i].state = PLAYER_BULLET_FREE;
    }
    Timer_Set(&player->shots.fire_timer, -1);
    player->shots.aim_angle = -MATH_HALF_PI;
    const uint8_t character = g_Session->run.character;
    if (character >= SHOT_TYPE_REIMU && character < SHOT_TYPE_COUNT) {
        M_StartOptions(player, character);
    }
}

void Player_SwitchOptions(PLAYER *const player, const bool focused)
{
    const uint8_t character = g_Session->run.character;
    if (character > SHOT_TYPE_GHOST_TEAM) {
        return;
    }
    if (focused) {
        M_StartOptions(player, character);
        return;
    }
    const int32_t leaving = character == SHOT_TYPE_GHOST_TEAM ? 2 : 4;
    for (int32_t i = 0; i < leaving; i++) {
        M_LeaveOption(&player->options[i]);
    }
    if (character != SHOT_TYPE_GHOST_TEAM) {
        return;
    }
    M_StartOption(
        &player->options[2], m_OptionKinds[M_GHOST_TEAM_UNFOCUSED][2], 2);
    for (int32_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        player->history[i] = player->pos;
    }
}

void Player_UpdateOptions(PLAYER *const player)
{
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        if (option->kind == PLAYER_OPTION_NONE) {
            continue;
        }
        M_UpdateOption(player, option);
        Anm_Step(&option->vm);
        Timer_TickAt(&option->timer, GameTime_GetSpeed());
    }
}

void Player_DrawOptions(PLAYER *const player, const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        if (option->kind == PLAYER_OPTION_NONE) {
            continue;
        }
        option->vm.pos = (VEC3) {
            g_Playfield->area.x + option->pos.x,
            g_Playfield->area.y + option->pos.y,
            0.49f,
        };
        Anm_Draw(&option->vm, draw);
    }
}

// Firing

static void M_FireShot(
    PLAYER *const player, PLAYER_BULLET *const bullet, const SHOT *const shot)
{
    bullet->pos =
        shot->option == 0 ? player->pos : player->options[shot->option - 1].pos;
    bullet->pos.x += shot->offset_x;
    bullet->pos.y += shot->offset_y;
    bullet->pos.z = 0.495f;
    bullet->size = (VEC3) { shot->size_x, shot->size_y, 1.0f };
    bullet->angle = shot->angle;
    bullet->speed = shot->speed;
    X87_SinCosScale(
        shot->angle, shot->speed, &bullet->velocity.x, &bullet->velocity.y);
    Timer_Set(&bullet->timer, 0);
    bullet->kind = shot->kind;
    bullet->damage = shot->damage;
    if (shot->sound >= 0) {
        Sound_PlayEffectAt(shot->sound, player->pos.x);
    }
    Anm_StartScript(
        &bullet->vm, PLAYER_FIRST_SCRIPT + shot->script + M_SCRIPT_SHOT);
    bullet->red = Session_IsGaugeAt(SESSION_GAUGE_HIGH1) && shot->side > 0;
}

static bool M_IsDue(const int32_t frame, const SHOT *const shot)
{
    return frame % shot->interval == shot->phase;
}

static void M_Turn(
    PLAYER_BULLET *const bullet, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &bullet->velocity.x, &bullet->velocity.y);
    bullet->angle = angle;
}

// Fires the laser of shot's entry while it is free, unless the player
// bombs or the shots hit the boss anywhere. A laser of another shot
// in the entry is interrupted, and the entry freed for the next frame.
static bool M_FireLaser(
    PLAYER *const player, PLAYER_BULLET *const bullet, const SHOT *const shot)
{
    if (M_IsBombing() || g_Session->fight.boss_hit_anywhere) {
        return false;
    }
    PLAYER_LASER *const laser = &player->shots.lasers[shot->phase];
    if (laser->bullet != nullptr) {
        if (laser->shot != shot) {
            laser->bullet->vm.pending_interrupt = 1;
            laser->bullet = nullptr;
        }
        return false;
    }
    Timer_Set(&laser->timer, M_TRAIL_LASER_FRAMES);
    laser->bullet = bullet;
    bullet->laser = shot->phase;
    bullet->option = shot->option;
    bullet->velocity.z = shot->offset_x;
    bullet->trail_length = shot->interval;
    M_FireShot(player, bullet, shot);
    for (int32_t i = PLAYER_TRAIL_COUNT - 1; i >= 0; i--) {
        bullet->trail[i].x = M_NO_TRAIL;
    }
    bullet->pos.x = M_NO_TRAIL;
    laser->shot = shot;
    return true;
}

static bool M_Fire(
    PLAYER *const player, PLAYER_BULLET *const bullet, const int32_t frame,
    const SHOT *const shot)
{
    if (shot->fire == SHOT_FIRE_LASER) {
        return M_FireLaser(player, bullet, shot);
    }
    const bool skips_bombs = shot->fire == SHOT_FIRE_PLAIN_NO_BOMB
        || shot->fire == SHOT_FIRE_OPTION_AIMED;
    if ((skips_bombs && M_IsBombing()) || !M_IsDue(frame, shot)) {
        return false;
    }
    M_FireShot(player, bullet, shot);
    switch (shot->fire) {
    case SHOT_FIRE_HOMING: {
        const VEC3 target = player->aim_target;
        if (target.x > M_NO_TARGET) {
            const float dx = target.x - bullet->pos.x;
            const float dy = target.y - bullet->pos.y;
            const float angle = Angle_AddNormalize(
                X87_Atan2(dy, dx), shot->angle + MATH_HALF_PI);
            M_Turn(bullet, angle, shot->speed * 1.5f);
        }
        break;
    }
    case SHOT_FIRE_ENEMY_HOMING: {
        const ENEMY *const enemy = player->homing_enemy;
        if (enemy != nullptr) {
            const float dx = enemy->move.pos.x - bullet->pos.x;
            const float dy = enemy->move.pos.y - bullet->pos.y;
            const float angle = Angle_AddNormalize(
                X87_Atan2(dy, dx), shot->angle + MATH_HALF_PI);
            M_Turn(bullet, angle, shot->speed * 1.5f);
        }
        break;
    }
    case SHOT_FIRE_AIMED:
        M_Turn(
            bullet,
            Angle_AddNormalize(
                player->shots.aim_angle, shot->angle + MATH_HALF_PI),
            shot->speed);
        break;
    case SHOT_FIRE_OPTION_AIMED:
        M_Turn(
            bullet, Angle_AddNormalize(player->options[2].angle, shot->angle),
            shot->speed);
        break;
    case SHOT_FIRE_RANDOM: {
        const float spread = Random_F32Signed();
        bullet->angle = spread * MATH_PI / 48.0f - MATH_HALF_PI;
        X87_SinCosScale(
            bullet->angle, shot->speed, &bullet->velocity.x,
            &bullet->velocity.y);
        break;
    }
    default:
        break;
    }
    return true;
}

// Fires the table of the power into free bullets. A shot that does not
// fire leaves its bullet for the next shot.
// Returns whether Remilia's bomb runs past its frame 60, when it fires
// the shot type's seventh table, or its eighth for her Last Word.
static bool M_FiresBombTable(void)
{
    const uint8_t character = g_Session->run.character;
    const bool remilia = character == SHOT_TYPE_REMILIA
        || (character == SHOT_TYPE_SCARLET_TEAM && g_Bomb->youkai);
    return g_Bomb->running && remilia
        && g_Bomb->timer.current >= M_BOMB_TABLE_FRAME;
}

// Returns the table of shot_type to fire: the bomb's, else the first whose
// maximum power is above the player's.
static int32_t M_TableLevel(const SHOT_TYPE *const shot_type)
{
    if (M_FiresBombTable()) {
        const int32_t level = g_Bomb->last_word ? 7 : 6;
        ASSERT(level < shot_type->table_count);
        return level;
    }
    // Player_ReadShotType makes sure that a table goes past full power.
    const int32_t power = X87_Ftol(g_Session->player.power);
    int32_t level = 0;
    while (level < shot_type->table_count - 1
           && power >= shot_type->tables[level].max_power) {
        level++;
    }
    return level;
}

static void M_FireShots(PLAYER *const player, const int32_t frame)
{
    const SHOT_TYPE *const shot_type =
        player->move.focused ? &player->shot_type_focused : &player->shot_type;
    const SHOT_TABLE *const table = &shot_type->tables[M_TableLevel(shot_type)];
    int32_t index = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->shots.bullets[i];
        if (bullet->state != PLAYER_BULLET_FREE) {
            continue;
        }
        while (true) {
            const SHOT *const shot = &table->shots[index];
            const bool fired = M_Fire(player, bullet, frame, shot);
            if (fired) {
                bullet->vm.z_write_off = true;
                bullet->state = PLAYER_BULLET_FLYING;
                bullet->shot = shot;
                bullet->move = shot->move;
            }
            index++;
            if (index >= table->count) {
                return;
            }
            if (fired) {
                break;
            }
        }
    }
}

void Player_StartFiring(PLAYER *const player)
{
    if (player->shots.fire_timer.current < 0) {
        Timer_Set(&player->shots.fire_timer, 0);
    }
}

static bool M_HoldsFireInBombs(void)
{
    const uint8_t character = g_Session->run.character;
    return character == SHOT_TYPE_MAGIC_TEAM || character == SHOT_TYPE_MARISA
        || character == SHOT_TYPE_ALICE;
}

void Player_UpdateFiring(PLAYER *const player)
{
    TIMER *const timer = &player->shots.fire_timer;
    if (g_Session->run.stage_frames < M_FIRST_STAGE_FRAME
        || timer->current < 0) {
        return;
    }
    if (g_Bomb->running && g_Bomb->dissolve) {
        return;
    }
    if (Timer_HasTicked(timer) && !(M_IsBombing() && M_HoldsFireInBombs())) {
        M_FireShots(player, timer->current);
    }
    Timer_TickAt(timer, GameTime_GetSpeed());
    if (timer->current >= M_FIRE_FRAMES) {
        Timer_Set(timer, -1);
    }
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    if (held.shoot && timer->current < 0 && !Gui_IsMsgRunning()) {
        Timer_Set(timer, 0);
    }
    if (player->state.value == PLAYER_DYING
        || player->state.value == PLAYER_RESPAWNING) {
        Timer_Set(timer, -1);
    }
}

// Moving

// Steers to the homing target for 40 frames at up to 10, or speeds up to
// 10 without one.
static void M_Steer(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    const VEC3 target = player->homing_target;
    float x = 0.0f;
    float y = 0.0f;
    float len = 0.0f;
    if (target.x > M_NO_TARGET && bullet->timer.current < M_HOMING_FRAMES
        && Timer_HasTicked(&bullet->timer)) {
        x = target.x - bullet->pos.x;
        y = target.y - bullet->pos.y;
        len = X87_Sqrt(x * x + y * y) / (bullet->speed / 4.0f);
        if (len < 1.0f) {
            len = 1.0f;
        }
        x = x / len + bullet->velocity.x;
        y = y / len + bullet->velocity.y;
        len = X87_Sqrt(x * x + y * y);
        bullet->speed = len > 10.0f ? 10.0f : len;
        if (bullet->speed < 1.0f) {
            bullet->speed = 1.0f;
        }
        bullet->velocity.x = x * bullet->speed / len;
        bullet->velocity.y = y * bullet->speed / len;
    } else if (bullet->speed < 10.0f) {
        bullet->speed += 0.33333334f;
        x = bullet->velocity.x;
        y = bullet->velocity.y;
        len = X87_Sqrt(x * x + y * y);
        bullet->velocity.x = x * bullet->speed / len;
        bullet->velocity.y = y * bullet->speed / len;
    }
}

static void M_TintLaser(PLAYER_BULLET *const bullet)
{
    const bool high = Session_IsGaugeAt(SESSION_GAUGE_HIGH1);
    M_SetRgb(&bullet->vm, high ? M_COLOR_HIGH_LASER : M_COLOR_PLAIN);
}

static bool M_CutsLasers(void)
{
    return Gui_IsMsgRunning() || M_IsBombing()
        || g_Session->fight.boss_hit_anywhere;
}

// Runs a laser down, cut to 20 frames in a dialogue, a bomb or while the
// shots hit the boss anywhere, and twice as fast below 100. Returns
// whether it ran out, which frees the bullet and the entry. The laser
// keeps to its x offset and stretches to the top unless the player is
// dying.
static bool M_HoldLaser(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    PLAYER_LASER *const laser = &player->shots.lasers[bullet->laser];
    if (laser->bullet != bullet && bullet->vm.stopped) {
        bullet->vm.pending_interrupt = 1;
    }
    if (M_CutsLasers() && laser->timer.current > M_LASER_CUT_FRAMES) {
        Timer_Set(&laser->timer, M_LASER_CUT_FRAMES);
    }
    // The entry is freed even when another bullet holds it.
    if (laser->timer.current <= 0) {
        Timer_Set(&laser->timer, 0);
        laser->bullet = nullptr;
        bullet->state = PLAYER_BULLET_FREE;
        return true;
    }
    if (laser->timer.current <= M_LASER_FADE_FRAMES && bullet->vm.stopped) {
        bullet->vm.pending_interrupt = 1;
    }
    bullet->pos.x += bullet->velocity.z;
    bullet->pos.z = 0.44f;
    if (player->state.value == PLAYER_DYING) {
        return true;
    }
    bullet->vm.scale_y = bullet->pos.y / 14.0f;
    bullet->size.y = bullet->pos.y;
    bullet->pos.y /= 2.0f;
    if (laser->timer.current < M_LASER_FAST_FRAMES) {
        Timer_SubAt(&laser->timer, 1, GameTime_GetSpeed());
    }
    M_TintLaser(bullet);
    return false;
}

// Keeps a trail laser on the first option, reaching to the top of the play
// area, with a bomb hitbox at every other point of its trail. A trail laser
// whose entry went to another shot, or cut by the fire timer, a dialogue,
// a death, a bomb or the boss hit anywhere, lets go of its entry and flies
// on. It goes with its option.
static bool M_HoldTrailLaser(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    PLAYER_LASER *const laser = &player->shots.lasers[bullet->laser];
    if (laser->bullet != bullet || M_CutsLasers()
        || player->shots.fire_timer.current < 0
        || player->state.value == PLAYER_DYING) {
        bullet->vm.pending_interrupt = 1;
        laser->bullet = nullptr;
        bullet->move = SHOT_MOVE_NONE;
    }
    if (player->options[0].state == PLAYER_OPTION_OFF) {
        laser->bullet = nullptr;
        return true;
    }
    for (int32_t i = 0; i < bullet->trail_length; i++) {
        if (bullet->trail[i * 2].x >= M_TRAIL_SET) {
            PLAYER_AREA *const area =
                Player_AddBombHitbox(bullet->trail[i * 2], 16.0f, 448.0f, 1, 0);
            area->laser = true;
        }
    }
    for (int32_t i = PLAYER_TRAIL_COUNT - 1; i > 0; i--) {
        bullet->trail[i] = bullet->trail[i - 1];
        bullet->trail[i].y -= 1.0f;
    }
    bullet->trail[0] = bullet->pos;
    bullet->pos = player->options[0].pos;
    bullet->pos.z = 0.44f;
    bullet->size.y = 448.0f;
    bullet->pos.y -= 208.0f;
    M_TintLaser(bullet);
    return false;
}

// Returns whether the bullet is freed.
static bool M_Move(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    switch (bullet->move) {
    case SHOT_MOVE_HOMING:
        if (bullet->state == PLAYER_BULLET_FLYING) {
            M_Steer(player, bullet);
        }
        bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        return false;
    case SHOT_MOVE_RISING:
        if (bullet->state == PLAYER_BULLET_FLYING) {
            bullet->velocity.y -= Random_F32InRange(0.1f) + 0.27f;
        }
        return false;
    case SHOT_MOVE_LASER:
        return M_HoldLaser(player, bullet);
    case SHOT_MOVE_TRAIL_LASER:
        return M_HoldTrailLaser(player, bullet);
    default:
        return false;
    }
}

static bool M_IsLaser(const SHOT_KIND kind)
{
    return kind == SHOT_KIND_LASER || kind == SHOT_KIND_TRAIL_LASER;
}

void Player_UpdateShots(PLAYER *const player)
{
    if (g_Session->fight.deathbomb_freeze) {
        return;
    }
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->shots.bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE) {
            continue;
        }
        if (M_Move(player, bullet)) {
            bullet->state = PLAYER_BULLET_FREE;
            continue;
        }
        bullet->pos.x += GameTime_GetSpeed() * bullet->velocity.x;
        bullet->pos.y += GameTime_GetSpeed() * bullet->velocity.y;
        // A shot freed here still runs its script and timer this frame.
        if (!M_IsLaser(bullet->kind)
            && !Playfield_IsInArea(
                bullet->pos.x, bullet->pos.y, bullet->vm.sprite_data->width,
                bullet->vm.sprite_data->height)) {
            bullet->state = PLAYER_BULLET_FREE;
        }
        if (Anm_Step(&bullet->vm)) {
            bullet->state = PLAYER_BULLET_FREE;
        }
        Timer_TickAt(&bullet->timer, GameTime_GetSpeed());
    }
}

// Drawing

// Draws every other point of a trail laser's trail, the first at the
// bullet's alpha and the others from three quarters of it fading by half
// along the trail.
static void M_DrawTrail(PLAYER_BULLET *const bullet, const ANM_DRAW *const draw)
{
    const uint8_t saved = (uint8_t)(bullet->vm.color >> 24);
    const int32_t alpha = saved * 3 / 4;
    ANM_DRAW part = *draw;
    for (int32_t i = 0; i < bullet->trail_length * 2; i += 2) {
        if (bullet->trail[i].x == M_NO_TRAIL) {
            break;
        }
        bullet->vm.pos = bullet->trail[i];
        if (i != 0) {
            const int32_t faded = alpha - alpha / 2 * i / bullet->trail_length;
            Anm_SetAlpha(&bullet->vm, (uint8_t)faded);
        }
        bullet->vm.pos.x += g_Playfield->area.x;
        bullet->vm.pos.y += g_Playfield->area.y;
        if (Session_IsGaugeAt(SESSION_GAUGE_HIGH1)) {
            M_SetRgb(&bullet->vm, M_COLOR_RED_SHOT);
        }
        part.part = (uint32_t)i / 2 + 1;
        Anm_Draw(&bullet->vm, &part);
    }
    Anm_SetAlpha(&bullet->vm, saved);
}

void Player_DrawShots(
    PLAYER *const player, const PLAYER_BULLET_STATE state,
    const ANM_DRAW *const draw)
{
    const bool flying = state == PLAYER_BULLET_FLYING;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->shots.bullets[i];
        if (bullet->state != state) {
            continue;
        }
        if (bullet->vm.auto_rotate != 0) {
            bullet->vm.rotation.z = bullet->angle;
            bullet->vm.rotation_changed = true;
        }
        bullet->vm.pos = (VEC3) {
            g_Playfield->area.x + bullet->pos.x,
            g_Playfield->area.y + bullet->pos.y,
            flying ? 0.4f : 0.2f,
        };
        if (bullet->red) {
            M_SetRgb(&bullet->vm, M_COLOR_RED_SHOT);
        }
        if (!flying) {
            Anm_DrawSprite(&bullet->vm, draw);
            continue;
        }
        Anm_Draw(&bullet->vm, draw);
        if (bullet->shot->draw == SHOT_DRAW_TRAIL) {
            M_DrawTrail(bullet, draw);
        }
    }
}

// Hitting

// Grows a lingering shot on its first hit and sends it upwards at angle.
// Its angle stays the one it was fired at.
static void M_Linger(PLAYER_BULLET *const bullet, const float angle)
{
    float size = 0.0f;
    switch (bullet->vm.script_index - PLAYER_FIRST_SCRIPT) {
    case 0xc:
        size = 48.0f;
        break;
    case 0xe:
        size = 64.0f;
        break;
    case 0x10:
        size = 80.0f;
        break;
    case 0x12:
        size = 96.0f;
        break;
    case 0x14:
        size = 128.0f;
        break;
    default:
        return;
    }
    bullet->size.x = size;
    bullet->size.y = size;
    X87_SinCosScale(angle, 6.0f, &bullet->velocity.x, &bullet->velocity.y);
}

static void M_Spark(PLAYER *const player, const int32_t hits, const VEC3 pos)
{
    player->shots.hit_counter++;
    if (player->shots.hit_counter % hits == 0) {
        EffectPool_Spawn(M_EFFECT_SHOT_HIT, pos, 1, COLOR_WHITE);
    }
}

// Returns whether the hit is skipped.
static bool M_Hit(
    PLAYER *const player, PLAYER_BULLET *const bullet, const VEC3 pos)
{
    switch (bullet->shot->hit) {
    case SHOT_HIT_LINGER:
        if (bullet->state == PLAYER_BULLET_HIT) {
            if (bullet->timer.current % 2 != 0) {
                return true;
            }
            if (g_SpellCard->active && bullet->timer.current % 4 != 0) {
                return true;
            }
            bullet->damage = (int16_t)(bullet->damage / 3);
            if (bullet->damage == 0) {
                bullet->damage = 1;
            }
            bullet->velocity.x *= 0.88f;
            bullet->velocity.y *= 0.88f;
        } else {
            M_Linger(
                bullet, Random_F32InRange(MATH_HALF_PI) - MATH_PI_RATIO(3, 4));
        }
        if (bullet->timer.current % 6 == 0) {
            EffectPool_Spawn(M_EFFECT_SHOT_HIT, pos, 1, COLOR_WHITE);
        }
        return false;
    case SHOT_HIT_SPARK: {
        VEC3 at = pos;
        at.x = bullet->pos.x;
        M_Spark(player, M_SPARK_HITS, at);
        return false;
    }
    default:
        return false;
    }
}

// Stops a shot that hit, unless it is a laser or passes.
static void M_StopShot(PLAYER_BULLET *const bullet)
{
    if (M_IsLaser(bullet->kind) || bullet->kind == SHOT_KIND_PASSING) {
        return;
    }
    if (bullet->state == PLAYER_BULLET_FLYING) {
        const float rotation = bullet->vm.rotation.z;
        Anm_StartScript(
            &bullet->vm,
            PLAYER_FIRST_SCRIPT + bullet->shot->script + M_SCRIPT_HIT);
        bullet->vm.rotation.z = rotation;
        EffectPool_Spawn(M_EFFECT_SHOT_HIT, bullet->pos, 1, COLOR_WHITE);
        bullet->pos.z = 0.1f;
    }
    bullet->state = PLAYER_BULLET_HIT;
    if (bullet->kind != SHOT_KIND_PIERCING) {
        bullet->velocity.x /= 8.0f;
        bullet->velocity.y /= 8.0f;
    }
}

static int32_t M_ShotDamage(
    PLAYER *const player, const VEC3 pos, const VEC3 size,
    int32_t *const damage_taken)
{
    VEC3 enemy_min = {};
    VEC3 enemy_max = {};
    M_Box(pos, size, &enemy_min, &enemy_max);
    int32_t damage = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->shots.bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE
            || (bullet->state != PLAYER_BULLET_FLYING
                && bullet->kind != SHOT_KIND_PIERCING)) {
            continue;
        }
        VEC3 min = {};
        VEC3 max = {};
        M_Box(bullet->pos, bullet->size, &min, &max);
        if (min.y > enemy_max.y || min.x > enemy_max.x || max.y < enemy_min.y
            || max.x < enemy_min.x) {
            continue;
        }
        if (M_IsLaser(bullet->kind) && bullet->timer.current % 2 != 0) {
            continue;
        }
        if (M_Hit(player, bullet, pos)) {
            continue;
        }
        if (!M_IsBombing()) {
            damage += bullet->damage;
        } else {
            damage += bullet->damage / 5 != 0 ? bullet->damage / 5 : 1;
        }
        while (*damage_taken >= player->damage_per_time_orb) {
            if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)
                && bullet->shot->side < 0) {
                ItemPool_Spawn(bullet->pos, ITEM_TIME_ORB, ITEM_RISING);
            }
            *damage_taken -= player->damage_per_time_orb;
        }
        M_StopShot(bullet);
    }
    return damage;
}

static bool M_HitboxTouches(
    const PLAYER_AREA *const box, const VEC3 pos, const VEC3 size)
{
    if (box->radius != 0.0f) {
        const float dx = box->x - pos.x;
        const float dy = box->y - pos.y;
        return box->radius * box->radius >= dx * dx + dy * dy;
    }
    const float half_w = box->width / 2.0f;
    const float half_h = box->height / 2.0f;
    if (box->angle == 0.0f) {
        VEC3 min = {};
        VEC3 max = {};
        M_Box(pos, size, &min, &max);
        return box->x - half_w <= max.x && half_w + box->x >= min.x
            && box->y - half_h <= max.y && half_h + box->y >= min.y;
    }
    const VEC3 offset = { pos.x - box->x, pos.y - box->y, 0.0f };
    VEC3 turned = {};
    Angle_Rotate2D(&turned, &offset, box->angle);
    return -half_w <= size.x / 2.0f + turned.x
        && half_w >= turned.x - size.x / 2.0f
        && -half_h <= size.y / 2.0f + turned.y
        && half_h >= turned.y - size.y / 2.0f;
}

static int32_t M_HitboxDamage(
    PLAYER *const player, const VEC3 pos, const VEC3 size,
    bool *const hit_by_bomb)
{
    int32_t damage = 0;
    for (int32_t i = 0; i < PLAYER_AREA_COUNT; i++) {
        PLAYER_AREA *const box = &player->bomb_hitboxes[i];
        if (!box->active || box->frames_left % box->damage_interval != 0
            || !M_HitboxTouches(box, pos, size)) {
            continue;
        }
        damage += box->damage;
        box->hits += box->damage;
        if (box->max_damage > 0 && box->max_damage <= box->hits) {
            box->damage = 0;
            damage -= box->hits - box->max_damage;
        }
        if (!box->laser) {
            player->shots.hit_counter++;
            if (player->shots.hit_counter % M_BOX_SPARK_HITS == 0) {
                EffectPool_Spawn(EFFECT_BOMB_SPARK, pos, 1, COLOR_WHITE);
            }
        }
        if (M_IsBombing()) {
            *hit_by_bomb = true;
        }
    }
    return damage;
}

int32_t Player_CalcShotDamage(
    PLAYER *const player, const VEC3 pos, const VEC3 size,
    int32_t *const damage_taken, bool *const hit_by_bomb)
{
    if (!Timer_HasTicked(&player->state.timer)) {
        return 0;
    }
    *hit_by_bomb = false;
    int32_t damage = M_ShotDamage(player, pos, size, damage_taken);
    *damage_taken +=
        damage > M_MAX_SHOT_DAMAGE_TAKEN ? M_MAX_SHOT_DAMAGE_TAKEN : damage;
    damage += M_HitboxDamage(player, pos, size, hit_by_bomb);
    if (Session_IsGaugeAt(SESSION_GAUGE_HIGH1) && damage != 0) {
        damage = damage * 106 / 100;
    }
    return damage;
}
