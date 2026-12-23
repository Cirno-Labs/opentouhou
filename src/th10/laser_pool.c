#include "th10/laser_pool.h"

#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/game_time.h"
#include "th10/item_pool.h"
#include "th10/player.h"
#include "th10/render.h"
#include "th10/sound.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 19
#define M_DRAW_PRIORITY 27
#define M_START_FRAMES 30
#define M_SPRITE_FLY 2
#define M_FLARE_SCRIPT 0x103 // plus the color
#define M_CANCEL_SCRIPT 17 // plus twice the color
#define M_CANCEL_STEP 12.0f
#define M_CANCEL_ITEM_SPEED 0.6f
#define M_CUT_MIN_LENGTH 18.0f
#define M_CUT_PIECE_COUNT 256
#define M_HIT_MIN_LENGTH 16.0f
#define M_HIT_MIN_LINE_WIDTH 3.0f
#define M_HIT_CUT_SIZE 32.0f
#define M_GRAZE_SCRIPT 434
#define M_GRAZE_SOUND 28
#define M_GRAZE_INTERVAL 5
#define M_PLAY_LEFT -192.0f
#define M_PLAY_RIGHT 192.0f
#define M_PLAY_TOP 0.0f
#define M_PLAY_BOTTOM 448.0f
// Moves a laser from play area to screen pixels as it is drawn.
#define M_SCREEN_X 224.0f
#define M_SCREEN_Y 16.0f
#define M_OWN_ANGLE -990.0f
#define M_PLAYER_ANGLE 990.0f
#define M_OWN_SPEED -999.0f
#define M_COMMAND_SOUND 24
#define M_BOUNCES                                                              \
    (BULLET_FLAG_BOUNCE_ALL | BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_SIDES)

// The bullet.anm scripts of each type, the first of its colors, as
// bullet_pool's.
static const int32_t m_FirstScript[] = {
    0,   64,  80,  96,  112, 128, 144, 160, 176, 192, 208, 224, 275, 283,
    291, 299, 307, 347, 373, 315, 323, 331, 339, 240, 48,  374, 243,
};

static const VEC3 m_ScreenOffset = { M_SCREEN_X, M_SCREEN_Y, 0.0f };

static LASER_POOL m_Pool;
const LASER_POOL *const g_LaserPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static VEC3 M_Polar(const float angle, const float length)
{
    VEC3 out = {};
    X87_SinCosScale(angle, length, &out.x, &out.y);
    return out;
}

static bool M_IsOutside(const VEC3 pos, const float margin_x, float margin_y)
{
    return pos.x + margin_x <= M_PLAY_LEFT || pos.x - margin_x >= M_PLAY_RIGHT
        || pos.y + margin_y <= M_PLAY_TOP || pos.y - margin_y >= M_PLAY_BOTTOM;
}

// Starts script on vm and runs its first frame, drawn turned, with
// additive blending with additive. A beam sprite stands on its bottom edge,
// centered across.
static void M_StartSprite(
    ANM_VM *const vm, const int32_t script, const bool additive,
    const bool beam)
{
    Anm_StartScript(vm, BULLET_ANM_SLOT, script);
    vm->pending_interrupt = M_SPRITE_FLY;
    Anm_Step(vm);
    if (additive) {
        vm->blend_mode = (uint8_t)((vm->blend_mode & ~2u) | 1u);
    }
    if (beam) {
        vm->anchor_x = ANM_ANCHOR_CENTER;
        vm->anchor_y = ANM_ANCHOR_END;
    }
    vm->draw_mode = ANM_DRAW_MODE_ROTATED;
}

static void M_Unlink(LASER *const laser)
{
    if (laser->prev == nullptr) {
        m_Pool.first = laser->next;
    } else {
        laser->prev->next = laser->next;
    }
    if (laser->next == nullptr) {
        m_Pool.last = laser->prev;
    } else {
        laser->next->prev = laser->prev;
    }
    m_Pool.count--;
    Mem_Free(laser);
}

// Spawns script of bullet.anm at pos in the play area.
static void M_SpawnEffect(const int32_t script, const VEC3 pos)
{
    const ANM_ID id =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, 0);
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        vm->pos = Vec3_Add(pos, m_ScreenOffset);
    }
}

// Holds the area of a cut: a rectangle from low to high, or a circle at
// center of radius_squared.
typedef struct {
    bool circle;
    VEC3 low;
    VEC3 high;
    VEC3 center;
    float radius_squared;
} M_CUT;

static M_CUT M_RectCut(const VEC3 center, const VEC3 size)
{
    const VEC3 half = Vec3_Scale(size, 0.5f);
    return (M_CUT) {
        .low = Vec3_Sub(center, half),
        .high = Vec3_Add(half, center),
    };
}

static bool M_CutCovers(const M_CUT *const cut, const VEC3 point)
{
    if (cut->circle) {
        const float dy = cut->center.y - point.y;
        const float dx = cut->center.x - point.x;
        return !(dx * dx + dy * dy > cut->radius_squared);
    }
    return !(point.x < cut->low.x) && !(point.x > cut->high.x)
        && !(point.y < cut->low.y) && !(point.y > cut->high.y);
}

// Returns whether a piece starts at done of a laser length long; a line
// laser's last piece may end at its end.
static bool M_HasPiece(const bool line, const float done, const float length)
{
    if (line) {
        return done + M_CANCEL_STEP / 2.0f <= length;
    }
    return done + M_CANCEL_STEP / 2.0f < length;
}

// Marks in cut_pieces the pieces of laser that cut covers, laying their
// cancel sprites and items. Sets *count to the pieces tested and *step to
// the step from one to the next, and returns how many were cut.
static int32_t M_MarkPieces(
    const LASER *const laser, const M_CUT *const cut, const bool items,
    bool cut_pieces[M_CUT_PIECE_COUNT], int32_t *const count, VEC3 *const step)
{
    const VEC3 half = M_Polar(laser->angle, M_CANCEL_STEP / 2.0f);
    VEC3 point = Vec3_Add(half, laser->pos);
    point.z = 0.0f;
    *step = Vec3_Scale(half, 2.0f);
    const int32_t script = laser->color * 2 + M_CANCEL_SCRIPT;
    const bool line = laser->kind == LASER_LINE;
    int32_t hits = 0;
    *count = 0;
    float done = M_CANCEL_STEP / 2.0f;
    const float length = laser->length;
    while (*count < M_CUT_PIECE_COUNT && M_HasPiece(line, done, length)) {
        if (M_CutCovers(cut, point)) {
            cut_pieces[*count] = true;
            hits++;
            if (items && !M_IsOutside(point, 32.0f, 32.0f)) {
                ItemPool_Spawn(
                    point, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI,
                    M_CANCEL_ITEM_SPEED);
            }
            M_SpawnEffect(script, point);
        }
        point = Vec3_Add(point, *step);
        done += M_CANCEL_STEP;
        ++*count;
    }
    return hits;
}

// Returns the end of the run of pieces from *cursor whose cut is cut,
// and moves *cursor there.
static int32_t M_SkipRun(
    const bool cut_pieces[M_CUT_PIECE_COUNT], const int32_t count,
    int32_t *const cursor, const bool cut)
{
    int32_t run = 0;
    while (*cursor < count && cut_pieces[*cursor] == cut) {
        ++*cursor;
        run++;
    }
    return run;
}

// Spawns the uncut runs from cursor on as line lasers: from spawn, or
// with spawn nullptr as a beam's pieces at speed 8 that fly as far as the
// beam would have reached.
static void M_SpawnPieces(
    const LASER *const laser, const LASER_SPAWN *const spawn,
    const bool cut_pieces[M_CUT_PIECE_COUNT], const int32_t count,
    int32_t cursor, const VEC3 origin, const VEC3 step)
{
    while (cursor < count) {
        M_SkipRun(cut_pieces, count, &cursor, true);
        if (cursor >= count) {
            break;
        }
        const int32_t start = cursor;
        const float run =
            (float)M_SkipRun(cut_pieces, count, &cursor, false) * M_CANCEL_STEP;
        LASER_SPAWN piece = {};
        if (spawn != nullptr) {
            if (!(run > M_CUT_MIN_LENGTH)) {
                continue;
            }
            piece = *spawn;
        } else {
            piece.kind = LASER_LINE;
            piece.speed = 8.0f;
            piece.angle = laser->angle;
            piece.width = laser->width;
            piece.type = laser->type;
            piece.color = laser->color;
            piece.distance = laser->max_length - (float)start * M_CANCEL_STEP;
        }
        piece.max_length = run;
        piece.length = run;
        piece.pos = Vec3_Add(origin, Vec3_Scale(step, (float)start));
        LaserPool_Spawn(&piece);
    }
}

// Cuts a line laser: it keeps its first whole run and spawns the others.
static int32_t M_CutLine(
    LASER *const laser, const M_CUT *const cut, const bool items)
{
    bool cut_pieces[M_CUT_PIECE_COUNT] = {};
    int32_t count = 0;
    VEC3 step = {};
    const VEC3 origin = laser->pos;
    const int32_t hits =
        M_MarkPieces(laser, cut, items, cut_pieces, &count, &step);
    if (hits == 0) {
        return 0;
    }
    if (hits >= count) {
        laser->cancelled = 1;
        return hits;
    }
    int32_t cursor = 0;
    M_SkipRun(cut_pieces, count, &cursor, true);
    if (cursor != 0) {
        laser->pos = Vec3_Add(laser->pos, Vec3_Scale(step, (float)cursor));
        const float removed = (float)cursor * M_CANCEL_STEP;
        laser->length -= removed;
        if (!(laser->length > M_CUT_MIN_LENGTH)) {
            laser->cancelled = 1;
            return hits;
        }
        laser->spawn.length = laser->length;
        laser->traveled = removed;
    }
    const int32_t first = M_SkipRun(cut_pieces, count, &cursor, false);
    if (cursor >= count) {
        return hits;
    }
    const float first_length = (float)first * M_CANCEL_STEP;
    laser->spawn.length -= laser->length - first_length;
    laser->length = first_length;
    if (first_length < M_CUT_MIN_LENGTH) {
        laser->cancelled = 1;
    }
    M_SpawnPieces(
        laser, &laser->spawn, cut_pieces, count, cursor, origin, step);
    return hits;
}

// Cuts a beam: it keeps its first run unless that is cut, and the others
// fly off as line lasers.
static int32_t M_CutBeam(
    LASER *const laser, const M_CUT *const cut, const bool items)
{
    bool cut_pieces[M_CUT_PIECE_COUNT] = {};
    int32_t count = 0;
    VEC3 step = {};
    const VEC3 origin = laser->pos;
    const int32_t hits =
        M_MarkPieces(laser, cut, items, cut_pieces, &count, &step);
    if (hits == 0) {
        return 0;
    }
    int32_t cursor = 0;
    M_SkipRun(cut_pieces, count, &cursor, true);
    if (cursor != 0) {
        laser->length = 0.0f;
    } else {
        const int32_t first = M_SkipRun(cut_pieces, count, &cursor, false);
        if (cursor >= count) {
            return hits;
        }
        laser->length = (float)first * M_CANCEL_STEP;
    }
    M_SpawnPieces(laser, nullptr, cut_pieces, count, cursor, origin, step);
    return hits;
}

static int32_t M_CutLaser(
    LASER *const laser, const M_CUT *const cut, const bool items)
{
    if (laser->kind == LASER_LINE) {
        return M_CutLine(laser, cut, items);
    }
    return M_CutBeam(laser, cut, items);
}

// Tests the player against the band of laser from a tenth of its length,
// 0.8 of its length long and hit_width wide. A hit cuts the laser where
// the player is; a graze shows and sounds every 5 frames of its timer.
static void M_TestPlayer(LASER *const laser, const float hit_width)
{
    const VEC3 start =
        Vec3_Add(M_Polar(laser->angle, laser->length * 0.1f), laser->pos);
    const PLAYER_CONTACT contact = Player_CheckLaserHit(
        start, laser->angle, hit_width, laser->length * 0.8f);
    if (contact == PLAYER_CONTACT_HIT) {
        const VEC3 size = { M_HIT_CUT_SIZE, M_HIT_CUT_SIZE, 0.0f };
        const M_CUT cut = M_RectCut(g_Player->pos, size);
        M_CutLaser(laser, &cut, false);
    } else if (
        contact == PLAYER_CONTACT_GRAZE
        && laser->timer.current % M_GRAZE_INTERVAL == 0) {
        M_SpawnEffect(M_GRAZE_SCRIPT, g_Player->pos);
        Sound_PlayEffectAt(M_GRAZE_SOUND, laser->pos.x);
    }
}

// Stretches the sprite over the laser and runs both sprites a frame.
static void M_StepSprites(LASER *const laser)
{
    ANM_VM *const vm = &laser->sprite;
    if (vm->sprite_data != nullptr) {
        vm->scale_x = laser->width / vm->sprite_data->height;
        vm->scale_y = laser->length / vm->sprite_data->width;
        vm->scale_changed = true;
    }
    Anm_Step(vm);
    if (laser->traveled == 0.0f) {
        Anm_Step(&laser->flare);
    }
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

// Plays the commands' sound as a behavior after the first command starts.
static void M_PlayStartSound(const int32_t index)
{
    if (index != 0) {
        Sound_PlayEffect(M_COMMAND_SOUND);
    }
}

// Starts the commands of a line laser from next_command, as far as they
// go.
static void M_RunCommands(LASER *const laser)
{
    while (laser->next_command < BULLET_COMMAND_COUNT) {
        const int32_t index = laser->next_command;
        BULLET_COMMAND *const command = &laser->spawn.commands[index];
        const uint32_t flag = command->flag;
        if (flag == 0) {
            return;
        }
        if (!command->concurrent && laser->running != 0) {
            return;
        }
        switch (flag) {
        case BULLET_FLAG_NOP:
            laser->next_command = index + 1;
            continue;
        case BULLET_FLAG_START_FAST:
            laser->running |= flag;
            break;
        case BULLET_FLAG_ACCELERATE: {
            laser->running |= flag;
            laser->accelerate.speed = command->args[0];
            float angle = command->args[1];
            if (angle <= M_OWN_ANGLE) {
                angle = laser->angle;
            } else if (angle >= M_PLAYER_ANGLE) {
                angle = M_AngleTo(laser->pos, g_Player->pos);
            }
            laser->accelerate.angle = angle;
            FrameTimer_Set(&laser->accelerate.timer, 0);
            laser->accelerate.frames = command->frames;
            laser->accelerate.accel = M_Polar(angle, command->args[0]);
            M_PlayStartSound(index);
            break;
        }
        case BULLET_FLAG_CURVE:
            laser->running |= flag;
            M_PlayStartSound(index);
            break;
        case BULLET_FLAG_TURN:
        case BULLET_FLAG_TURN_AT_PLAYER:
        case BULLET_FLAG_TURN_TO:
            laser->running |= flag;
            laser->turn.angle = command->args[0];
            laser->turn.speed = command->args[1] > M_OWN_SPEED
                ? command->args[1]
                : laser->speed;
            FrameTimer_Set(&laser->turn.timer, 0);
            laser->turn.frames = command->frames;
            laser->turn.max = command->count;
            laser->turn.count = 0;
            break;
        case BULLET_FLAG_CHANGE_TYPE: {
            const int32_t script =
                m_FirstScript[command->frames] + command->count;
            Anm_StartScript(&laser->sprite, BULLET_ANM_SLOT, script);
            break;
        }
        case BULLET_FLAG_WAIT:
            laser->running |= flag;
            FrameTimer_Set(&laser->wait_timer, command->frames);
            break;
        case BULLET_FLAG_PLAY_SOUND:
            Sound_PlayEffectAt(command->frames, laser->pos.x);
            break;
        case BULLET_FLAG_CANCEL: // a laser's sets its state
            laser->state = LASER_WAITING;
            break;
        case BULLET_FLAG_WRAP_X:
        case BULLET_FLAG_WRAP_Y:
            laser->running |= flag;
            break;
        case BULLET_FLAG_SET_TURNS: // a laser's sets its id
            laser->id = command->frames;
            laser->next_command = index + 1;
            continue;
        case BULLET_FLAG_JUMP:
            laser->next_command = command->frames;
            continue;
        case BULLET_FLAG_BOUNCE_ALL:
        case BULLET_FLAG_BOUNCE:
        case BULLET_FLAG_BOUNCE_SIDES:
            if (command->frames > 0) {
                laser->running |= flag;
                laser->bounce_speed =
                    command->args[0] >= 0.0f ? command->args[0] : laser->speed;
                command->frames--;
            }
            break;
        case BULLET_FLAG_HOME:
            laser->running |= flag;
            break;
        default:
            break;
        }
        laser->next_command = index + 1;
    }
}

static void M_StepAccelerate(LASER *const laser, const float speed)
{
    if (laser->accelerate.timer.current >= laser->accelerate.frames) {
        laser->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        laser->speed += speed * laser->accelerate.speed;
        laser->velocity = Vec3_Add(
            laser->velocity, Vec3_Scale(laser->accelerate.accel, speed));
        if (fabsf(laser->velocity.x) > 0.0001f
            || fabsf(laser->velocity.y) > 0.0001f) {
            laser->angle = X87_Atan2(laser->velocity.y, laser->velocity.x);
        }
    }
    FrameTimer_Tick(&laser->accelerate.timer, speed);
}

static void M_StepTurn(LASER *const laser, const float speed)
{
    FRAME_TIMER *const timer = &laser->turn.timer;
    float magnitude;
    if (timer->current >= laser->turn.frames) {
        Sound_PlayEffect(M_COMMAND_SOUND);
        if (++laser->turn.count >= laser->turn.max) {
            laser->running &= ~(uint32_t)BULLET_FLAG_TURN;
        }
        laser->angle = laser->turn.angle + laser->angle;
        laser->speed = laser->turn.speed;
        magnitude = laser->speed;
        FrameTimer_Set(timer, 0);
    } else {
        magnitude = laser->speed
            - laser->speed * timer->elapsed / (float)laser->turn.frames;
    }
    laser->velocity = M_Polar(laser->angle, magnitude);
    FrameTimer_Tick(timer, speed);
}

// Spawns the bounce of laser from head along angle.
static void M_SpawnBounce(
    LASER *const laser, const VEC3 head, const float angle)
{
    laser->spawn.pos = head;
    laser->spawn.angle = angle;
    laser->spawn.speed = laser->bounce_speed;
    LaserPool_Spawn(&laser->spawn);
}

static void M_StepBounce(LASER *const laser)
{
    const VEC3 head =
        Vec3_Add(M_Polar(laser->angle, laser->length), laser->pos);
    if (head.x > M_PLAY_LEFT && head.x < M_PLAY_RIGHT && head.y > M_PLAY_TOP
        && head.y < M_PLAY_BOTTOM) {
        return;
    }
    bool bounced = false;
    Sound_PlayEffect(M_COMMAND_SOUND);
    if (head.x < M_PLAY_LEFT || head.x >= M_PLAY_RIGHT) {
        const float angle = Angle_AddNormalize(-laser->angle - MATH_PI, 0.0f);
        M_SpawnBounce(laser, head, angle);
        bounced = true;
    }
    const bool bottom = laser->running & BULLET_FLAG_BOUNCE_ALL;
    if (!(laser->running & BULLET_FLAG_BOUNCE_SIDES)
        && (head.y < M_PLAY_TOP || (head.y >= M_PLAY_BOTTOM && bottom))) {
        M_SpawnBounce(laser, head, -laser->angle);
    } else if (!bounced) {
        return;
    }
    laser->running &= ~(uint32_t)M_BOUNCES;
}

// Runs the behaviors of a line laser.
static void M_StepBehaviors(LASER *const laser, const float speed)
{
    if (laser->running & BULLET_FLAG_ACCELERATE) {
        M_StepAccelerate(laser, speed);
    }
    if (laser->running & BULLET_FLAG_TURN) {
        M_StepTurn(laser, speed);
    }
    if (laser->running & M_BOUNCES) {
        M_StepBounce(laser);
    }
    if (laser->running & BULLET_FLAG_WAIT) {
        if (laser->wait_timer.current <= 0) {
            laser->running ^= BULLET_FLAG_WAIT;
        } else {
            FrameTimer_Advance(&laser->wait_timer, -1.0f, speed);
        }
    }
}

// Runs a frame of a line laser. Returns false once it is to be freed.
static bool M_TickLine(LASER *const laser, const float speed)
{
    M_RunCommands(laser);
    M_StepBehaviors(laser, speed);
    if (laser->length < laser->max_length) {
        laser->length += speed * laser->speed;
        if (laser->length > laser->max_length) {
            laser->length = laser->max_length;
        }
    } else {
        laser->traveled += speed * laser->speed;
        laser->pos = Vec3_Add(laser->pos, Vec3_Scale(laser->velocity, speed));
        const float reach = laser->traveled + laser->length;
        if (laser->distance > 0.0f && reach > laser->distance) {
            laser->length = laser->distance - laser->traveled;
            laser->max_length = laser->length;
            if (laser->length <= 0.0f) {
                return false;
            }
        }
    }
    const float w = laser->width;
    if (laser->start_timer.current <= 0) {
        const VEC3 head =
            Vec3_Add(M_Polar(laser->angle, laser->length), laser->pos);
        if (M_IsOutside(laser->pos, w, w) && M_IsOutside(head, w, w)) {
            return false;
        }
    } else {
        FrameTimer_Advance(&laser->start_timer, -1.0f, speed);
    }
    if (laser->length > M_HIT_MIN_LENGTH && w > M_HIT_MIN_LINE_WIDTH) {
        M_TestPlayer(laser, w < 32.0f ? w * 0.5f : w - (w + 16.0f) * 0.5f);
    }
    M_StepSprites(laser);
    return true;
}

// Moves a beam on to its next state once its timer reaches frames.
static bool M_BeamDone(LASER *const laser, const int32_t frames)
{
    if (laser->timer.current < frames) {
        return false;
    }
    FrameTimer_Set(&laser->timer, 0);
    return true;
}

// Runs a frame of a beam. Returns false once it is to be freed.
static bool M_TickBeam(LASER *const laser, const float speed)
{
    if (laser->length < laser->max_length) {
        laser->length += speed * laser->speed;
        if (laser->length > laser->max_length) {
            laser->length = laser->max_length;
        }
    }
    laser->angle = Angle_AddNormalize(laser->angle, speed * laser->turn_speed);
    laser->pos = Vec3_Add(laser->pos, Vec3_Scale(laser->velocity, speed));
    const float elapsed = laser->timer.elapsed;
    switch (laser->state) {
    case LASER_WAITING:
        if (M_BeamDone(laser, laser->wait_frames)) {
            laser->state = LASER_GROWING;
        }
        break;
    case LASER_GROWING:
        if (!M_BeamDone(laser, laser->grow_frames)) {
            laser->width =
                laser->target_width * elapsed / (float)laser->grow_frames;
            break;
        }
        laser->state = LASER_ON;
        laser->width = laser->target_width;
        [[fallthrough]];
    case LASER_ON:
        if (!M_BeamDone(laser, laser->hold_frames)) {
            break;
        }
        laser->state = LASER_SHRINKING;
        [[fallthrough]];
    case LASER_SHRINKING: {
        if (laser->timer.current >= laser->shrink_frames) {
            return false;
        }
        const float full = laser->target_width;
        const float shrunk = full * laser->timer.elapsed;
        laser->width = full - shrunk / (float)laser->shrink_frames;
        break;
    }
    default:
        break;
    }
    const bool on = laser->state == LASER_GROWING || laser->state == LASER_ON;
    if (on && laser->length > M_HIT_MIN_LENGTH) {
        const float w = laser->width;
        M_TestPlayer(
            laser, w < 32.0f ? w * 0.5f : w - (w + 16.0f) * (1.0f / 3.0f));
    }
    M_StepSprites(laser);
    return true;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    const float speed = GameTime_GetSpeed();
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->cancelled != 0 && ++laser->cancelled >= 2) {
            M_Unlink(laser);
            continue;
        }
        if (laser->state == LASER_REMOVED) {
            M_Unlink(laser);
            continue;
        }
        bool alive = false;
        if (laser->kind == LASER_LINE) {
            alive = M_TickLine(laser, speed);
        } else {
            alive = M_TickBeam(laser, speed);
        }
        if (!alive) {
            M_Unlink(laser);
            continue;
        }
        FrameTimer_Tick(&laser->timer, speed);
    }
    return CHAIN_CONTINUE;
}

static void M_DrawSprite(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos.x = pos.x + M_SCREEN_X;
    vm->pos.y = pos.y + M_SCREEN_Y;
    vm->pos.z = pos.z;
    Anm_DrawSprite(vm, Render_GetDraw());
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        laser->sprite.rotation.z =
            Angle_AddNormalize(laser->angle, MATH_PI / 2.0f);
        laser->sprite.rotation_changed = true;
        M_DrawSprite(&laser->sprite, laser->pos);
        if (laser->traveled == 0.0f) {
            M_DrawSprite(&laser->flare, laser->pos);
        }
    }
    return CHAIN_CONTINUE;
}

static void M_FreeAll(void)
{
    while (m_Pool.first != nullptr) {
        M_Unlink(m_Pool.first);
    }
}

static void M_Deleted(void *const arg)
{
    M_FreeAll();
    memset(&m_Pool, 0, sizeof(m_Pool));
}

RESULT LaserPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    MUST(Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void LaserPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

void LaserPool_Reset(void)
{
    M_FreeAll();
}

int32_t LaserPool_Spawn(const LASER_SPAWN *const spawn)
{
    if (m_Pool.count >= LASER_COUNT) {
        return 0;
    }
    if (++m_Pool.last_id == 0) {
        m_Pool.last_id = 1;
    }
    LASER *const laser = Mem_AllocZ(sizeof(*laser));
    laser->id = m_Pool.last_id;
    laser->prev = m_Pool.last;
    if (m_Pool.last == nullptr) {
        m_Pool.first = laser;
    } else {
        m_Pool.last->next = laser;
    }
    m_Pool.last = laser;
    m_Pool.count++;
    laser->spawn = *spawn;
    laser->kind = spawn->kind;
    laser->type = spawn->type;
    laser->color = spawn->color;
    laser->pos = spawn->pos;
    laser->angle = spawn->angle;
    laser->length = spawn->length;
    laser->max_length = spawn->max_length;
    FrameTimer_Reset(&laser->timer);
    const int32_t script = m_FirstScript[spawn->type] + spawn->color;
    M_StartSprite(&laser->sprite, script, spawn->additive, true);
    M_StartSprite(&laser->flare, spawn->color + M_FLARE_SCRIPT, true, false);
    if (spawn->kind == LASER_LINE) {
        laser->state = LASER_ON;
        FrameTimer_Set(&laser->start_timer, M_START_FRAMES);
        laser->speed = spawn->speed;
        laser->distance = spawn->distance;
        laser->width = spawn->width;
        laser->traveled = laser->length > 0.0f ? 0.01f : 0.0f;
        laser->velocity = M_Polar(laser->angle, laser->speed);
    } else {
        laser->state = LASER_WAITING;
        // A beam grows 8 a frame and starts 2 wide; scripts change both.
        laser->speed = 8.0f;
        laser->width = 2.0f;
        laser->velocity = spawn->velocity;
        laser->target_width = spawn->width;
        laser->turn_speed = spawn->turn_speed;
        laser->wait_frames = spawn->wait_frames;
        laser->grow_frames = spawn->grow_frames;
        laser->hold_frames = spawn->hold_frames;
        laser->shrink_frames = spawn->shrink_frames;
    }
    return laser->id;
}

LASER *LaserPool_Find(const int32_t id)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->id == id) {
            return laser;
        }
    }
    return nullptr;
}

// Cancels laser: lays cancel sprites every 12 along it, a beam's only in
// the play area, each dropping an item there with items. Returns how many
// it laid.
static int32_t M_Cancel(LASER *const laser, const bool items)
{
    const VEC3 half = M_Polar(laser->angle, M_CANCEL_STEP / 2.0f);
    VEC3 point = Vec3_Add(half, laser->pos);
    point.z = laser->pos.z;
    const VEC3 step = Vec3_Scale(half, 2.0f);
    int32_t count = 0;
    const int32_t script = laser->color * 2 + M_CANCEL_SCRIPT;
    float done = M_CANCEL_STEP / 2.0f;
    if (M_CANCEL_STEP < laser->length) {
        do {
            count++;
            const bool shown =
                laser->kind == LASER_LINE || !M_IsOutside(point, 16.0f, 16.0f);
            if (shown) {
                M_SpawnEffect(script, point);
                if (items && !M_IsOutside(point, 32.0f, 32.0f)) {
                    ItemPool_Spawn(
                        point, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI,
                        M_CANCEL_ITEM_SPEED);
                }
            }
            point.x += step.x;
            point.y += step.y;
            done += M_CANCEL_STEP;
        } while (done + M_CANCEL_STEP / 2.0f < laser->length);
    }
    laser->cancelled = 1;
    return count;
}

// Cancels the laser of id, if there is one. Returns how many cancel
// sprites it laid.
static int32_t M_CancelId(const int32_t id, const bool items)
{
    LASER *const laser = LaserPool_Find(id);
    return laser != nullptr ? M_Cancel(laser, items) : 0;
}

int32_t LaserPool_Cancel(const int32_t id)
{
    return M_CancelId(id, false);
}

int32_t LaserPool_CancelToItems(const int32_t id)
{
    return M_CancelId(id, true);
}

void LaserPool_FreeAll(void)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state != LASER_REMOVED && laser->cancelled == 0) {
            laser->cancelled = 1;
        }
    }
}

static void M_CancelAll(const bool items)
{
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->state != LASER_REMOVED) {
            M_Cancel(laser, items);
        }
    }
}

void LaserPool_CancelAll(void)
{
    M_CancelAll(false);
}

void LaserPool_CancelAllToItems(void)
{
    M_CancelAll(true);
}

// Returns whether a circle at center of radius touches laser's box, from
// its start along its angle, length long and width wide.
static bool M_Touches(
    const LASER *const laser, const VEC3 center, const float radius)
{
    const VEC3 offset = Vec3_Sub(center, laser->pos);
    const float sine = X87_Sin(-laser->angle);
    const float cosine = X87_Cos(-laser->angle);
    const VEC3 local = {
        offset.x * cosine - sine * offset.y,
        sine * offset.x + cosine * offset.y,
        offset.z,
    };
    return !(local.x - radius > laser->length)
        && !(laser->width * 0.5f < local.y - radius)
        && !(local.x + radius < 0.0f)
        && !(laser->width * -0.5f > local.y + radius);
}

static int32_t M_ClearCircle(
    const VEC3 center, const float radius, const bool items)
{
    int32_t count = 0;
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->state != LASER_REMOVED && M_Touches(laser, center, radius)) {
            count += M_Cancel(laser, items);
        }
    }
    return count;
}

int32_t LaserPool_ClearCircle(const VEC3 center, const float radius)
{
    return M_ClearCircle(center, radius, false);
}

int32_t LaserPool_ClearCircleToItems(const VEC3 center, const float radius)
{
    return M_ClearCircle(center, radius, true);
}

static int32_t M_Cut(const M_CUT *const cut, const bool items)
{
    int32_t hits = 0;
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        hits += M_CutLaser(laser, cut, items);
    }
    return hits;
}

static int32_t M_CutRect(const VEC3 center, const VEC3 size, const bool items)
{
    const M_CUT cut = M_RectCut(center, size);
    return M_Cut(&cut, items);
}

static int32_t M_CutCircle(
    const VEC3 center, const float radius, const bool items)
{
    const M_CUT cut = {
        .circle = true,
        .center = center,
        .radius_squared = radius * radius,
    };
    return M_Cut(&cut, items);
}

int32_t LaserPool_CutRect(const VEC3 center, const VEC3 size)
{
    return M_CutRect(center, size, false);
}

int32_t LaserPool_CutRectToItems(const VEC3 center, const VEC3 size)
{
    return M_CutRect(center, size, true);
}

int32_t LaserPool_CutCircle(const VEC3 center, const float radius)
{
    return M_CutCircle(center, radius, false);
}

int32_t LaserPool_CutCircleToItems(const VEC3 center, const float radius)
{
    return M_CutCircle(center, radius, true);
}
