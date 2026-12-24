#include "th10/bullet_pool.h"

#include "th10/anm.h"
#include "th10/game_time.h"
#include "th10/item_pool.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/render.h"
#include "th10/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 20
#define M_DRAW_PRIORITY 29
#define M_FIRE_OUTSIDE_FRAMES 10
#define M_START_FAST_FRAMES 16
#define M_GRAZE_SCRIPT 434
#define M_GRAZE_SOUND 28
#define M_CLEAR_SCRIPT 371
#define M_CANCEL_ITEM_SPEED 0.6f
#define M_SPRITE_FLY 2
#define M_SPRITE_CANCEL 1
#define M_SPRITE_SPAWN_1 7
#define M_OWN_ANGLE -990.0f
#define M_PLAYER_ANGLE 990.0f
#define M_OWN_SPEED -999.0f
#define M_BOUNCES                                                              \
    (BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_SIDES | BULLET_FLAG_BOUNCE_ALL)
#define M_PLAY_LEFT -192.0f
#define M_PLAY_RIGHT 192.0f
#define M_PLAY_TOP 0.0f
#define M_PLAY_BOTTOM 448.0f
#define M_PLAY_WIDTH 384.0f
#define M_PLAY_HEIGHT 448.0f
// The play area test's top edge, above the area's own.
#define M_LEAVE_TOP -64.0f

// The bullet.anm scripts of each type, the first of its colors.
static const int32_t m_FirstScript[BULLET_TYPE_COUNT] = {
    0,   64,  80,  96,  112, 128, 144, 160, 176, 192, 208, 224, 275, 283,
    291, 299, 307, 347, 373, 315, 323, 331, 339, 240, 48,  374, 243,
};

// The sides of each type's hitbox.
static const float m_HitboxSize[BULLET_TYPE_COUNT] = {
    4.0f, 6.0f,  6.0f, 4.0f,  4.0f, 4.0f, 4.0f, 4.0f, 4.0f,
    0.0f, 4.0f,  6.0f, 10.0f, 8.0f, 8.0f, 8.0f, 8.0f, 28.0f,
    6.0f, 10.0f, 8.0f, 8.0f,  8.0f, 6.0f, 4.0f, 6.0f, 4.0f,
};

// The draw pass of each type.
static const int32_t m_Layer[BULLET_TYPE_COUNT] = {
    5, 3, 3, 4, 4, 4, 3, 4, 4, 4, 4, 3, 1, 2,
    2, 2, 2, 0, 2, 2, 2, 1, 2, 3, 5, 2, 4,
};

// Picks each type's cancel script: by color from 17 on (0), from
// m_CancelByColor (1), none (2), or 29 (3) or 19 (4).
static const int32_t m_CancelKind[BULLET_TYPE_COUNT] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
    1, 1, 1, 2, 3, 1, 1, 1, 1, 0, 0, 4, 0,
};

static const int32_t m_CancelByColor[8] = { 17, 21, 25, 29, 33, 37, 41, 47 };

static BULLET_POOL m_Pool;
const BULLET_POOL *const g_BulletPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static void M_SetPolar(VEC3 *const out, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &out->x, &out->y);
}

static float M_AngleTo(const VEC3 from, const VEC3 to)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_PI / 2.0f;
    }
    return X87_Atan2(dy, dx);
}

static void M_DropItem(const VEC3 pos)
{
    ItemPool_Spawn(
        pos, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI, M_CANCEL_ITEM_SPEED);
}

static float M_AngleDifference(const float first, const float second)
{
    if (first - second > MATH_PI) {
        return first - (MATH_TWO_PI + second);
    }
    if (second - first > MATH_PI) {
        return first - (second - MATH_TWO_PI);
    }
    return first - second;
}

static void M_PlaySound(const int32_t sound)
{
    if (sound >= 0) {
        Sound_PlayEffect(sound);
    }
}

static void M_SpawnEffect(const int32_t script, const VEC3 pos)
{
    Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, 0,
        Playfield_ToScreen(pos));
}

// Returns whether a box of width and height at pos is outside the play
// area, whose top lies at top.
static bool M_IsOutside(
    const VEC3 pos, const float width, const float height, const float top)
{
    const float half_width = width * 0.5f;
    if (half_width + pos.x <= M_PLAY_LEFT
        || pos.x - half_width >= M_PLAY_RIGHT) {
        return true;
    }
    const float half_height = height * 0.5f;
    return half_height + pos.y <= top || pos.y - half_height >= M_PLAY_BOTTOM;
}

static bool M_IsOutsideMargin(const VEC3 pos, const float margin)
{
    return pos.x + margin <= M_PLAY_LEFT || pos.x - margin >= M_PLAY_RIGHT
        || pos.y + margin <= M_PLAY_TOP || pos.y - margin >= M_PLAY_BOTTOM;
}

static float M_CommandAngle(const BULLET *const bullet, const float value)
{
    if (value <= M_OWN_ANGLE) {
        return bullet->angle;
    }
    if (value >= M_PLAYER_ANGLE) {
        return M_AngleTo(bullet->pos, g_Player->pos);
    }
    return value;
}

static void M_StartSprite(BULLET *const bullet, const int32_t script)
{
    Anm_StartScript(&bullet->sprite, BULLET_ANM_SLOT, script);
}

static void M_FireChild(BULLET *const bullet, const BULLET_COMMAND *command)
{
    BULLET_SHOOTER shooter = {};
    shooter.pos = bullet->pos;
    shooter.aim = BULLET_AIM_FAN_AT_PLAYER;
    shooter.type = 0;
    shooter.color = (int8_t)((uint32_t)command->frames >> 8);
    shooter.speed1 = command->args[0];
    shooter.speed2 = command->args[1];
    shooter.first_command = command->frames & 0xff;
    shooter.columns = (int16_t)command->count;
    const BULLET_COMMAND *const next = command + 1;
    shooter.rows = (int16_t)next->frames;
    shooter.flags = (uint32_t)next->count;
    shooter.angle1 = next->args[0];
    shooter.angle2 = next->args[1];
    shooter.bullet_sound = -1;
    memcpy(shooter.commands, bullet->commands, sizeof(shooter.commands));
    BulletPool_FirePattern(&shooter);
}

// Returns whether bullet is flying or spawning, which the clears act on.
static bool M_IsCancellable(const BULLET *const bullet)
{
    return bullet->state == BULLET_FLYING || bullet->state == BULLET_SPAWNING;
}

// Cancels bullet, unless it is not flying or spawning: in the play area
// it plays its cancel script and fades, outside it is freed.
static void M_Cancel(BULLET *const bullet)
{
    if (!M_IsCancellable(bullet)) {
        return;
    }
    bullet->state = BULLET_CANCELLED;
    bullet->sprite.pending_interrupt = M_SPRITE_CANCEL;
    if (M_IsOutsideMargin(bullet->pos, 8.0f)) {
        bullet->removed = true;
        return;
    }
    if (bullet->cancel_script >= 0) {
        M_SpawnEffect(bullet->cancel_script, bullet->pos);
    }
    FrameTimer_Reset(&bullet->timer);
}

// Starts the commands of bullet from next_command, as far as they go.
static void M_RunCommands(BULLET *const bullet)
{
    while (bullet->next_command < BULLET_COMMAND_COUNT) {
        const int32_t index = bullet->next_command;
        const BULLET_COMMAND *const command = &bullet->commands[index];
        const uint32_t flag = command->flag;
        if (flag == 0) {
            return;
        }
        if (!command->concurrent && bullet->running != 0) {
            return;
        }
        switch (flag) {
        case BULLET_FLAG_NOP:
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_START_FAST:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->start_fast.timer, 0);
            break;
        case BULLET_FLAG_ACCELERATE:
            bullet->running |= flag;
            bullet->accelerate.speed = command->args[0];
            bullet->accelerate.angle = M_CommandAngle(bullet, command->args[1]);
            FrameTimer_Set(&bullet->accelerate.timer, 0);
            bullet->accelerate.frames = command->frames;
            M_SetPolar(
                &bullet->accelerate.accel, bullet->accelerate.angle,
                bullet->accelerate.speed);
            if (index != 0) {
                M_PlaySound(bullet->sound);
            }
            break;
        case BULLET_FLAG_CURVE:
            bullet->running |= flag;
            bullet->curve.speed = command->args[0];
            bullet->curve.angle = command->args[1];
            FrameTimer_Set(&bullet->curve.timer, 0);
            bullet->curve.frames = command->frames;
            if (index != 0) {
                M_PlaySound(bullet->sound);
            }
            break;
        case BULLET_FLAG_TURN:
        case BULLET_FLAG_TURN_AT_PLAYER:
        case BULLET_FLAG_TURN_TO:
            bullet->running |= flag;
            bullet->turn.angle = M_CommandAngle(bullet, command->args[0]);
            bullet->turn.speed = command->args[1] > M_OWN_SPEED
                ? command->args[1]
                : bullet->speed;
            FrameTimer_Reset(&bullet->turn.timer);
            bullet->turn.frames = command->frames;
            bullet->turn.max = command->count;
            bullet->turn.count = 0;
            break;
        case BULLET_FLAG_BOUNCE:
        case BULLET_FLAG_BOUNCE_SIDES:
        case BULLET_FLAG_BOUNCE_ALL:
            bullet->running |= flag;
            bullet->bounce.speed = command->args[0];
            bullet->bounce.max = command->frames;
            bullet->bounce.count = 0;
            break;
        case BULLET_FLAG_COUNTDOWN:
            bullet->countdown = command->frames;
            break;
        case BULLET_FLAG_STAY_OUTSIDE:
            bullet->keep_outside_frames = command->frames;
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_CHANGE_TYPE:
            M_StartSprite(
                bullet, m_FirstScript[command->frames] + command->count);
            break;
        case BULLET_FLAG_WAIT:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wait.timer, command->frames);
            break;
        case BULLET_FLAG_CANCEL:
            M_Cancel(bullet);
            break;
        case BULLET_FLAG_PLAY_SOUND:
            Sound_PlayEffectAt(command->frames, bullet->pos.x);
            break;
        case BULLET_FLAG_WRAP_X:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wrap.x, command->frames);
            break;
        case BULLET_FLAG_WRAP_Y:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wrap.y, command->frames);
            break;
        case BULLET_FLAG_FIRE: {
            M_FireChild(bullet, command);
            bullet->next_command = index + 2;
            if (((uint32_t)command->frames & 0x80000000u) == 0) {
                continue;
            }
            // Skips the command after the two, as the original does.
            M_Cancel(bullet);
            break;
        }
        case BULLET_FLAG_SET_TURNS:
            bullet->turn.count = command->frames;
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_JUMP:
            bullet->next_command = command->frames;
            continue;
        case BULLET_FLAG_HOME:
            bullet->running |= flag;
            bullet->home.rate = command->args[0];
            bullet->home.angle = command->args[1];
            FrameTimer_Reset(&bullet->home.timer);
            bullet->home.frames = command->frames;
            break;
        default:
            break;
        }
        bullet->next_command++;
    }
}

static void M_StepStartFast(BULLET *const bullet, const float speed)
{
    FRAME_TIMER *const timer = &bullet->start_fast.timer;
    if (timer->current <= M_START_FAST_FRAMES) {
        const float fast = 5.0f - timer->elapsed * 0.3125f + bullet->speed;
        M_SetPolar(&bullet->velocity, bullet->angle, fast);
    } else {
        bullet->running ^= BULLET_FLAG_START_FAST;
    }
    FrameTimer_Tick(timer, speed);
}

static void M_StepAccelerate(BULLET *const bullet, const float speed)
{
    if (bullet->accelerate.timer.current >= bullet->accelerate.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        bullet->speed += speed * bullet->accelerate.speed;
        bullet->velocity = Vec3_Add(
            bullet->velocity, Vec3_Scale(bullet->accelerate.accel, speed));
        if (fabsf(bullet->velocity.x) > 0.0001f
            || fabsf(bullet->velocity.y) > 0.0001f) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    FrameTimer_Tick(&bullet->accelerate.timer, speed);
}

static void M_StepCurve(BULLET *const bullet, const float speed)
{
    if (bullet->curve.timer.current >= bullet->curve.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_CURVE;
    } else {
        bullet->angle =
            Angle_AddNormalizeWide(bullet->angle, speed * bullet->curve.angle);
        bullet->speed = speed * bullet->curve.speed + bullet->speed;
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->curve.timer, speed);
}

// Runs the turn of flag, one of BULLET_FLAG_TURN*.
static void M_StepTurn(BULLET *const bullet, const uint32_t flag, float speed)
{
    FRAME_TIMER *const timer = &bullet->turn.timer;
    float magnitude;
    if (timer->current >= bullet->turn.frames) {
        M_PlaySound(bullet->sound);
        if (++bullet->turn.count >= bullet->turn.max) {
            bullet->running &= ~flag;
        }
        if (flag == BULLET_FLAG_TURN) {
            bullet->angle = bullet->turn.angle + bullet->angle;
        } else if (flag == BULLET_FLAG_TURN_TO) {
            bullet->angle = bullet->turn.angle;
        } else {
            const float aim = M_AngleTo(bullet->pos, g_Player->pos);
            bullet->angle = Angle_AddNormalizeWide(aim, bullet->turn.angle);
        }
        bullet->speed = bullet->turn.speed;
        magnitude = bullet->speed;
        FrameTimer_Reset(timer);
    } else {
        magnitude = bullet->speed
            - bullet->speed * timer->elapsed / (float)bullet->turn.frames;
    }
    M_SetPolar(&bullet->velocity, bullet->angle, magnitude);
    FrameTimer_Tick(timer, speed);
}

static void M_StepBounce(BULLET *const bullet)
{
    VEC3 *const pos = &bullet->pos;
    const bool inside_x = pos->x > M_PLAY_LEFT && pos->x < M_PLAY_RIGHT;
    const bool inside_y = pos->y > M_PLAY_TOP && pos->y < M_PLAY_BOTTOM;
    if (inside_x && inside_y) {
        return;
    }
    bool bounced = false;
    M_PlaySound(bullet->sound);
    if (pos->x < M_PLAY_LEFT || pos->x >= M_PLAY_RIGHT) {
        bullet->angle = Angle_AddNormalizeWide(-bullet->angle - MATH_PI, 0.0f);
        bounced = true;
        pos->x = (pos->x < M_PLAY_LEFT ? -M_PLAY_WIDTH : M_PLAY_WIDTH) - pos->x;
    }
    const bool bottom = bullet->running & BULLET_FLAG_BOUNCE_ALL;
    if (!(bullet->running & BULLET_FLAG_BOUNCE_SIDES)
        && (pos->y < M_PLAY_TOP || (pos->y >= M_PLAY_BOTTOM && bottom))) {
        bounced = true;
        bullet->angle = -bullet->angle;
        if (pos->y < M_PLAY_TOP) {
            pos->y = -pos->y;
        } else {
            pos->y = M_PLAY_BOTTOM - pos->y + M_PLAY_BOTTOM;
        }
    }
    if (bullet->bounce.speed > M_OWN_ANGLE) {
        bullet->speed = bullet->bounce.speed;
    }
    M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    if (bounced) {
        bullet->bounce.count++;
    }
    if (bullet->bounce.count >= bullet->bounce.max) {
        bullet->running &= ~(uint32_t)M_BOUNCES;
    }
}

static void M_StepHome(BULLET *const bullet, const float speed)
{
    if (bullet->home.timer.current >= bullet->home.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_HOME;
    } else {
        const float aim = M_AngleTo(bullet->pos, g_Player->pos);
        const float target = Angle_AddNormalizeWide(bullet->home.angle, aim);
        const float turn = M_AngleDifference(target, bullet->angle)
            * bullet->home.rate * speed;
        bullet->angle = Angle_AddNormalizeWide(bullet->angle, turn);
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->home.timer, speed);
}

static void M_StepWrap(
    BULLET *const bullet, const VEC2 size, const bool y, const float speed)
{
    if (!M_IsOutside(bullet->pos, size.x, size.y, M_PLAY_TOP)) {
        return;
    }
    float *const coord = y ? &bullet->pos.y : &bullet->pos.x;
    const float low = y ? M_PLAY_TOP : M_PLAY_LEFT;
    const float high = y ? M_PLAY_BOTTOM : M_PLAY_RIGHT;
    const float span =
        (y ? size.y : size.x) + (y ? M_PLAY_HEIGHT : M_PLAY_WIDTH);
    FRAME_TIMER *const timer = y ? &bullet->wrap.y : &bullet->wrap.x;
    if (*coord < low) {
        *coord = span + *coord;
    } else if (*coord > high) {
        *coord = *coord - span;
    } else {
        goto check;
    }
    FrameTimer_Advance(timer, -1.0f, speed);
    M_PlaySound(bullet->sound);
check:
    if (timer->current <= 0) {
        bullet->running ^= y ? BULLET_FLAG_WRAP_Y : BULLET_FLAG_WRAP_X;
    }
}

static void M_StepRunning(BULLET *const bullet, const float speed)
{
    const uint32_t running = bullet->running;
    if (running & BULLET_FLAG_START_FAST) {
        M_StepStartFast(bullet, speed);
    }
    if (bullet->running & BULLET_FLAG_ACCELERATE) {
        M_StepAccelerate(bullet, speed);
    }
    if (bullet->running & BULLET_FLAG_CURVE) {
        M_StepCurve(bullet, speed);
    }
    if (bullet->running & BULLET_FLAG_TURN) {
        M_StepTurn(bullet, BULLET_FLAG_TURN, speed);
    }
    if (bullet->running & BULLET_FLAG_TURN_TO) {
        M_StepTurn(bullet, BULLET_FLAG_TURN_TO, speed);
    }
    if (bullet->running & BULLET_FLAG_TURN_AT_PLAYER) {
        M_StepTurn(bullet, BULLET_FLAG_TURN_AT_PLAYER, speed);
    }
    if (bullet->running & M_BOUNCES) {
        M_StepBounce(bullet);
    }
    if (bullet->running & BULLET_FLAG_HOME) {
        M_StepHome(bullet, speed);
    }
    if (bullet->running & BULLET_FLAG_WAIT) {
        if (bullet->wait.timer.current <= 0) {
            bullet->running ^= BULLET_FLAG_WAIT;
        } else {
            FrameTimer_Advance(&bullet->wait.timer, -1.0f, speed);
        }
    }
}

static void M_TestPlayer(BULLET *const bullet)
{
    const VEC3 size = { bullet->hitbox_size.x, bullet->hitbox_size.y, 0.0f };
    const PLAYER_CONTACT contact = Player_CheckHit(bullet->pos, size);
    if (contact == PLAYER_CONTACT_HIT) {
        bullet->state = BULLET_CANCELLED;
        bullet->sprite.pending_interrupt = M_SPRITE_CANCEL;
        if (bullet->cancel_script >= 0) {
            M_SpawnEffect(bullet->cancel_script, bullet->pos);
        }
    } else if (contact == PLAYER_CONTACT_GRAZE && !bullet->grazed) {
        bullet->grazed = true;
        M_SpawnEffect(M_GRAZE_SCRIPT, bullet->pos);
        Sound_PlayEffectAt(M_GRAZE_SOUND, bullet->pos.x);
    }
}

// Runs a frame of bullet. Returns false once it is to be freed.
static bool M_Tick(BULLET *const bullet)
{
    if (bullet->removed) {
        return false;
    }
    const float speed = GameTime_GetSpeed();
    switch (bullet->state) {
    case BULLET_CANCELLED:
        bullet->pos = Vec3_Add(
            bullet->pos, Vec3_Scale(Vec3_Scale(bullet->velocity, speed), 0.5f));
        break;
    case BULLET_SPAWNING:
        bullet->pos = Vec3_Add(
            bullet->pos, Vec3_Scale(Vec3_Scale(bullet->velocity, speed), 0.5f));
        if (bullet->sprite.int_vars[0] == 0) {
            break;
        }
        bullet->state = BULLET_FLYING;
        [[fallthrough]];
    case BULLET_FLYING:
        M_RunCommands(bullet);
        if (bullet->running != 0) {
            M_StepRunning(bullet, speed);
        }
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->velocity, speed));
        if (bullet->harmful) {
            M_TestPlayer(bullet);
        }
        break;
    default:
        break;
    }
    const ANM_SPRITE *const sprite = bullet->sprite.sprite_data;
    if (sprite != nullptr) {
        const VEC2 size = { sprite->width, sprite->height };
        if (bullet->running & BULLET_FLAG_WRAP_X) {
            M_StepWrap(bullet, size, false, speed);
        }
        if (bullet->running & BULLET_FLAG_WRAP_Y) {
            M_StepWrap(bullet, size, true, speed);
        }
        if (bullet->keep_outside_frames <= 0
            && M_IsOutside(bullet->pos, size.x, size.y, M_LEAVE_TOP)) {
            return false;
        }
    }
    if (bullet->countdown != 0) {
        bullet->countdown--;
    }
    if (bullet->keep_outside_frames > 0) {
        bullet->keep_outside_frames--;
    }
    return !Anm_Step(&bullet->sprite);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    BULLET *tails[BULLET_LAYER_COUNT] = {};
    memset(m_Pool.layers, 0, sizeof(m_Pool.layers));
    m_Pool.count = 0;
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (!M_Tick(bullet)) {
            bullet->state = BULLET_FREE;
            bullet->removed = false;
            continue;
        }
        const int32_t layer = bullet->layer;
        if (tails[layer] != nullptr) {
            tails[layer]->next_drawn = bullet;
        } else {
            m_Pool.layers[layer] = bullet;
        }
        tails[layer] = bullet;
        bullet->next_drawn = nullptr;
        m_Pool.count++;
        FrameTimer_Tick(&bullet->timer, speed);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (int32_t layer = 0; layer < BULLET_LAYER_COUNT; layer++) {
        BULLET *next = m_Pool.layers[layer];
        while (next != nullptr) {
            BULLET *const bullet = next;
            next = bullet->next_drawn;
            ANM_VM *const vm = &bullet->sprite;
            vm->pos = Playfield_ToScreen(bullet->pos);
            if (vm->flag_27) {
                vm->rotation.z =
                    Angle_AddNormalizeWide(bullet->angle, MATH_PI / 2.0f);
                vm->rotation_changed = true;
            }
            Anm_DrawSprite(vm, Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
}

RESULT BulletPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Pool.next_free = m_Pool.bullets;
    MUST(Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void BulletPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

void BulletPool_Reset(void)
{
    Anm_RemoveFile(BULLET_ANM_SLOT);
    memset(m_Pool.bullets, 0, sizeof(m_Pool.bullets));
    m_Pool.next_free = m_Pool.bullets;
}

void BulletPool_ResetShooter(BULLET_SHOOTER *const shooter)
{
    memset(shooter, 0, sizeof(*shooter));
    shooter->columns = 1;
    shooter->rows = 1;
    shooter->speed1 = 2.0f;
    shooter->sound = 7;
    shooter->bullet_sound = 0x18;
    shooter->flags =
        BULLET_FLAG_START_FAST | BULLET_FLAG_SPAWN_1 | BULLET_FLAG_SOUND;
}

// Returns the next free bullet from next_free on, or nullptr when the pool
// is full.
static BULLET *M_FindFree(void)
{
    BULLET *bullet = m_Pool.next_free;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (bullet->state == BULLET_FREE) {
            return bullet;
        }
        bullet++;
        if (bullet == &m_Pool.bullets[BULLET_COUNT]) {
            bullet = m_Pool.bullets;
        }
    }
    return nullptr;
}

static float M_CellAngle(
    const BULLET_SHOOTER *const shooter, const int32_t column,
    const int32_t row, const float aim, float *const speed)
{
    const float columns = (float)shooter->columns;
    float angle = 0.0f;
    switch (shooter->aim) {
    case BULLET_AIM_FAN_AT_PLAYER:
    case BULLET_AIM_FAN:
        if (shooter->columns & 1) {
            angle = (float)((column + 1) / 2);
        } else {
            angle = (float)(column / 2) + 0.5f;
        }
        angle *= shooter->angle2;
        if (column & 1) {
            angle *= -1.0f;
        }
        if (shooter->aim == BULLET_AIM_FAN_AT_PLAYER) {
            angle += aim;
        }
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RING_AT_PLAYER:
        angle = aim;
        [[fallthrough]];
    case BULLET_AIM_RING:
        angle += (float)column * MATH_TWO_PI / columns;
        angle += row * shooter->angle2;
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RING_OFFSET_AT_PLAYER:
        angle = aim;
        [[fallthrough]];
    case BULLET_AIM_RING_OFFSET:
        angle += MATH_PI / columns;
        angle += (float)column * MATH_TWO_PI / columns;
        angle += row * shooter->angle2;
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RANDOM_ANGLE:
        angle = Random_F32() * (shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        break;
    case BULLET_AIM_RING_RANDOM_SPEED:
        *speed = Random_F32() * (shooter->speed1 - shooter->speed2)
            + shooter->speed2;
        angle = (float)column * MATH_TWO_PI / columns + row * shooter->angle2
            + shooter->angle1;
        break;
    case BULLET_AIM_RANDOM:
        angle = Random_F32() * (shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        *speed = Random_F32() * (shooter->speed1 - shooter->speed2)
            + shooter->speed2;
        break;
    }
    return angle;
}

static int32_t M_CancelScript(const int16_t type, const int16_t color)
{
    switch (m_CancelKind[type]) {
    case 0:
        return color * 2 + 17;
    case 1:
        return m_CancelByColor[color];
    case 3:
        return 29;
    case 4:
        return 19;
    default:
        return -1;
    }
}

// Fires the bullet of a cell of shooter. Returns false when the pool is
// full.
static bool M_FireCell(
    const BULLET_SHOOTER *const shooter, const int32_t column,
    const int32_t row, const float aim)
{
    BULLET *const bullet = M_FindFree();
    if (bullet == nullptr) {
        return false;
    }
    float speed = shooter->speed1;
    if (shooter->rows > 1) {
        const float drop = (shooter->speed1 - shooter->speed2) * row;
        speed = shooter->speed1 - drop / shooter->rows;
    }
    const float angle = M_CellAngle(shooter, column, row, aim, &speed);
    // The original keeps the countdown of the slot's last bullet, which
    // the clears that spare countdown bullets then see.
    const int32_t countdown = bullet->countdown;
    memset(bullet, 0, sizeof(*bullet));
    bullet->countdown = countdown;
    bullet->state = BULLET_FLYING;
    FrameTimer_Reset(&bullet->timer);
    FrameTimer_Reset(&bullet->start_fast.timer);
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalizeWide(angle, 0.0f);
    bullet->pos = shooter->pos;
    bullet->pos.z = 0.1f;
    M_SetPolar(&bullet->velocity, angle, speed);
    bullet->color = shooter->color;
    bullet->type = shooter->type;
    bullet->harmful = true;
    M_StartSprite(bullet, m_FirstScript[shooter->type] + shooter->color);
    bullet->cancel_script = M_CancelScript(shooter->type, shooter->color);
    bullet->layer = m_Layer[shooter->type];
    bullet->sound = shooter->bullet_sound;
    bullet->keep_outside_frames = M_FIRE_OUTSIDE_FRAMES;
    const float hitbox = m_HitboxSize[shooter->type];
    bullet->hitbox_size = (VEC2) { hitbox, hitbox };
    int16_t interrupt = M_SPRITE_FLY;
    for (int32_t i = 0; i < 3; i++) {
        if (shooter->flags & (BULLET_FLAG_SPAWN_1 << i)) {
            interrupt = (int16_t)(M_SPRITE_SPAWN_1 + i);
            bullet->state = BULLET_SPAWNING;
            bullet->pos =
                Vec3_Sub(bullet->pos, Vec3_Scale(bullet->velocity, 4.0f));
            break;
        }
    }
    bullet->sprite.pending_interrupt = interrupt;
    memcpy(bullet->commands, shooter->commands, sizeof(bullet->commands));
    bullet->flags = shooter->flags;
    bullet->running = 0;
    bullet->next_command = shooter->first_command;
    M_RunCommands(bullet);
    Anm_Step(&bullet->sprite);
    BULLET *next = bullet + 1;
    m_Pool.next_free =
        next == &m_Pool.bullets[BULLET_COUNT] ? m_Pool.bullets : next;
    return true;
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    const float aim = M_AngleTo(shooter->pos, g_Player->pos);
    for (int32_t row = 0; row < shooter->rows; row++) {
        for (int32_t column = 0; column < shooter->columns; column++) {
            if (!M_FireCell(shooter, column, row, aim)) {
                goto full;
            }
        }
    }
full:
    if (shooter->flags & BULLET_FLAG_SOUND) {
        Sound_PlayEffectAt(shooter->sound, shooter->pos.x);
    }
}

void BulletPool_ClearAll(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        M_Cancel(&m_Pool.bullets[i]);
    }
}

void BulletPool_ClearAllButCountdown(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (m_Pool.bullets[i].countdown == 0) {
            M_Cancel(&m_Pool.bullets[i]);
        }
    }
}

// Cancels the bullets that touch a circle at pos of radius, dropping an
// item for each in the play area with to_items.
static void M_ClearCircle(
    const VEC3 pos, const float radius, const bool to_items,
    const bool spare_countdown)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)
            || (spare_countdown && bullet->countdown != 0)) {
            continue;
        }
        const float dx = bullet->pos.x - pos.x;
        const float dy = bullet->pos.y - pos.y;
        const float reach = bullet->hitbox_size.x * 0.5f + radius;
        if (dx * dx + dy * dy > reach * reach) {
            continue;
        }
        M_Cancel(bullet);
        if (to_items && !M_IsOutsideMargin(bullet->pos, 2.0f)) {
            M_DropItem(bullet->pos);
        }
    }
}

void BulletPool_ClearCircle(const VEC3 pos, const float radius)
{
    M_ClearCircle(pos, radius, false, false);
}

void BulletPool_ClearCircleToItems(const VEC3 pos, const float radius)
{
    M_ClearCircle(pos, radius, true, false);
}

void BulletPool_ClearCircleButCountdown(
    const VEC3 pos, const float radius, const bool items)
{
    M_ClearCircle(pos, radius, items, true);
}

void BulletPool_SetClearRect(const VEC3 center, const VEC3 size)
{
    m_Pool.clear_center = center;
    m_Pool.clear_size = size;
}

// Frees the bullets whose boxes touch the clear rectangle, each with the
// clear effect, and with items an ITEM_CANCEL.
static void M_ClearRect(const bool items)
{
    const VEC3 half = Vec3_Scale(m_Pool.clear_size, 0.5f);
    const VEC3 low = Vec3_Sub(m_Pool.clear_center, half);
    const VEC3 high = Vec3_Add(half, m_Pool.clear_center);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)) {
            continue;
        }
        const float half_w = bullet->hitbox_size.x * 0.5f;
        const float half_h = bullet->hitbox_size.y * 0.5f;
        if (bullet->pos.x + half_w > low.x && bullet->pos.x - half_w < high.x
            && bullet->pos.y + half_h > low.y
            && bullet->pos.y - half_h < high.y) {
            bullet->removed = true;
            if (items) {
                M_DropItem(bullet->pos);
            }
            M_SpawnEffect(M_CLEAR_SCRIPT, bullet->pos);
        }
    }
}

void BulletPool_ClearRect(void)
{
    M_ClearRect(false);
}

void BulletPool_ClearRectToItems(void)
{
    M_ClearRect(true);
}
