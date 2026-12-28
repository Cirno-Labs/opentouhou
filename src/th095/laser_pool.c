#include "th095/laser_pool.h"

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/photo/print.h"
#include "th095/player.h"
#include "th095/render.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 13
#define M_DRAW_PRIORITY 13
#define M_ANM_SLOT PLAYER_EFFECT_ANM_SLOT
#define M_INTERRUPT_FLY 2
#define M_FLARE_SCRIPT 0xc2 // plus the color
#define M_BURST_SCRIPT 0x126
#define M_PIECE_STEP 12.0f
#define M_PIECE_COUNT 256
#define M_PIECE_SPEED 8.0f
#define M_NEAR_COUNT 2 // what a laser near Aya counts
#define M_FLOWN 0.01f // the distance a line laser spawned long has flown
#define M_WAITING_WIDTH 2.0f
#define M_HIT_MIN_LENGTH 16.0f
#define M_HIT_MIN_LINE_WIDTH 3.0f
#define M_HIT_START 8.0f
#define M_HIT_WIDE 32.0f
#define M_HIT_MARGIN 16.0f
#define M_HIT_CUT_SIZE 32.0f
#define M_HALF_WIDTH 192.0f
#define M_HEIGHT 448.0f

// The tint of a burst, by the laser's color.
static const uint32_t m_BurstColors[16] = {
    0xff808080, 0xffff0000, 0xffff0000, 0xff800080, 0xff800080, 0xff0000ff,
    0xff0000ff, 0xff008080, 0xff008080, 0xff00ff00, 0xff00ff00, 0xff00ff00,
    0xff808000, 0xff808000, 0xff808000, 0xff808080,
};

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

static bool M_IsOutside(const VEC3 pos, const float margin)
{
    return pos.x + margin <= -M_HALF_WIDTH || pos.x - margin >= M_HALF_WIDTH
        || pos.y + margin <= 0.0f || pos.y - margin >= M_HEIGHT;
}

static void M_StartSprite(ANM_VM *const vm, const int32_t script)
{
    Anm_StartScript(vm, M_ANM_SLOT, script);
    vm->pending_interrupt = M_INTERRUPT_FLY;
    Anm_Step(vm);
    vm->blend_mode = ANM_BLEND_ADD;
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

static void M_Burst(const LASER *const laser, const VEC3 pos)
{
    const ANM_ID id =
        Anm_SpawnAt(M_ANM_SLOT, M_BURST_SCRIPT, Player_ToScreen(pos));
    ANM_VM *const burst = Anm_Find(id);
    if (burst != nullptr) {
        burst->color = m_BurstColors[laser->spawn.color];
    }
}

typedef struct {
    bool cut[M_PIECE_COUNT];
    int32_t count;
    VEC3 step;
} M_PIECES;

// Marks the pieces of laser, 12 long from its start, whose middles the
// rectangle from low to high covers, each with a burst. Returns how many
// it marked.
static int32_t M_MarkPieces(
    const LASER *const laser, const VEC3 low, const VEC3 high,
    const bool capture, M_PIECES *const pieces)
{
    VEC3 step = M_Polar(laser->angle, M_PIECE_STEP / 2.0f);
    step.z = 0.0f;
    VEC3 point = Vec3_Add(laser->pos, step);
    pieces->step = Vec3_Add(step, step);
    int32_t hits = 0;
    float done = M_PIECE_STEP / 2.0f;
    while (pieces->count < M_PIECE_COUNT
           && done + M_PIECE_STEP / 2.0f < laser->length) {
        if (!(point.x < low.x) && !(point.x > high.x) && !(point.y < low.y)
            && !(point.y > high.y)) {
            pieces->cut[pieces->count] = true;
            hits++;
            M_Burst(laser, point);
            if (capture) {
                ItemPool_Spawn(point, m_BurstColors[laser->spawn.color]);
            }
        }
        point = Vec3_Add(point, pieces->step);
        done += M_PIECE_STEP;
        pieces->count++;
    }
    return hits;
}

static int32_t M_SkipRun(
    const M_PIECES *const pieces, int32_t *const cursor, const bool cut)
{
    int32_t run = 0;
    while (*cursor < pieces->count && pieces->cut[*cursor] == cut) {
        ++*cursor;
        run++;
    }
    return run;
}

// Spawns a line laser for each run of uncut pieces from cursor on, as a
// copy of from, or from the beam laser when from is nullptr.
static void M_SpawnPieces(
    const LASER *const laser, const LASER_SPAWN *const from,
    const M_PIECES *const pieces, int32_t cursor, const VEC3 origin)
{
    while (cursor < pieces->count) {
        M_SkipRun(pieces, &cursor, true);
        if (cursor >= pieces->count) {
            return;
        }
        const int32_t start = cursor;
        const float run =
            (float)M_SkipRun(pieces, &cursor, false) * M_PIECE_STEP;
        LASER_SPAWN piece = {};
        if (from != nullptr) {
            piece = *from;
        } else {
            piece.kind = LASER_LINE;
            piece.speed = M_PIECE_SPEED;
            piece.angle = laser->angle;
            piece.width = laser->width;
            piece.type = laser->spawn.type;
            piece.color = laser->spawn.color;
            piece.distance =
                laser->spawn.max_length - (float)start * M_PIECE_STEP;
        }
        piece.length = run;
        piece.max_length = run;
        piece.pos = Vec3_Add(origin, Vec3_Scale(pieces->step, (float)start));
        LaserPool_Spawn(&piece);
    }
}

static int32_t M_CutLine(
    LASER *const laser, const VEC3 low, const VEC3 high, const bool capture)
{
    M_PIECES pieces = {};
    const VEC3 origin = laser->pos;
    const int32_t hits = M_MarkPieces(laser, low, high, capture, &pieces);
    if (hits == 0) {
        return 0;
    }
    if (hits >= pieces.count) {
        laser->cancelled = 1;
        return hits;
    }
    int32_t cursor = 0;
    M_SkipRun(&pieces, &cursor, true);
    if (cursor != 0) {
        const float removed = (float)cursor * M_PIECE_STEP;
        laser->pos =
            Vec3_Add(laser->pos, Vec3_Scale(pieces.step, (float)cursor));
        laser->length -= removed;
        laser->spawn.max_length = laser->length;
        laser->traveled = removed;
    }
    const float first =
        (float)M_SkipRun(&pieces, &cursor, false) * M_PIECE_STEP;
    if (cursor >= pieces.count) {
        return hits;
    }
    laser->spawn.max_length -= laser->length - first;
    laser->length = first;
    M_SpawnPieces(laser, &laser->spawn, &pieces, cursor, origin);
    return hits;
}

static int32_t M_CutBeam(
    LASER *const laser, const VEC3 low, const VEC3 high, const bool capture)
{
    M_PIECES pieces = {};
    const VEC3 origin = laser->pos;
    const int32_t hits = M_MarkPieces(laser, low, high, capture, &pieces);
    if (hits == 0) {
        return 0;
    }
    int32_t cursor = 0;
    M_SkipRun(&pieces, &cursor, true);
    if (cursor != 0) {
        laser->length = 0.0f;
    } else {
        const int32_t first = M_SkipRun(&pieces, &cursor, false);
        if (cursor >= pieces.count) {
            return hits;
        }
        laser->length = (float)first * M_PIECE_STEP;
    }
    M_SpawnPieces(laser, nullptr, &pieces, cursor, origin);
    return hits;
}

// Cuts the pieces of the laser inside the rectangle, each with a burst,
// and with a charge item when a photo captures them.
static int32_t M_Cut(
    LASER *const laser, const VEC3 center, const VEC3 size, const bool capture)
{
    const VEC3 half = Vec3_Scale(size, 0.5f);
    const VEC3 low = Vec3_Sub(center, half);
    const VEC3 high = Vec3_Add(center, half);
    if (laser->spawn.kind == LASER_LINE) {
        return M_CutLine(laser, low, high, capture);
    }
    return M_CutBeam(laser, low, high, capture);
}

// Hits Aya with the laser past its first 8 pixels, and cuts it at her
// when it hits.
static void M_TestPlayer(LASER *const laser)
{
    const float w = laser->width;
    const VEC3 start = Vec3_Add(M_Polar(laser->angle, M_HIT_START), laser->pos);
    const float width = w < M_HIT_WIDE ? w * 0.5f : w - M_HIT_MARGIN;
    const float length = laser->length - M_HIT_MARGIN;
    if (Player_HitIfOnLaser(start, laser->angle, width, length)) {
        const VEC3 size = { M_HIT_CUT_SIZE, M_HIT_CUT_SIZE, 0.0f };
        M_Cut(laser, g_Player->pos, size, false);
    }
}

static void M_StepSprites(LASER *const laser)
{
    ANM_VM *const vm = &laser->sprite;
    if (vm->sprite_data != nullptr) {
        vm->scale_x = laser->width / vm->sprite_data->width;
        vm->scale_y = laser->length / vm->sprite_data->height;
        vm->scale_changed = true;
    }
    Anm_Step(vm);
    if (laser->traveled == 0.0f) {
        Anm_Step(&laser->flare);
    }
}

static void M_Grow(LASER *const laser, const float speed)
{
    if (laser->length < laser->spawn.max_length) {
        laser->length += speed * laser->speed;
        if (laser->length > laser->spawn.max_length) {
            laser->length = laser->spawn.max_length;
        }
    }
}

// Returns false once the laser is to be freed.
static bool M_TickLine(LASER *const laser, const float speed)
{
    if (laser->length < laser->spawn.max_length) {
        M_Grow(laser, speed);
    } else {
        laser->traveled += speed * laser->speed;
        laser->pos = Vec3_Add(laser->pos, Vec3_Scale(laser->velocity, speed));
        const float distance = laser->spawn.distance;
        if (distance > 0.0f && distance < laser->traveled + laser->length) {
            laser->length = distance - laser->traveled;
            laser->spawn.max_length = laser->length;
            if (laser->length <= 0.0f) {
                return false;
            }
        }
    }
    const float w = laser->width;
    const VEC3 head =
        Vec3_Add(M_Polar(laser->angle, laser->length), laser->pos);
    if (M_IsOutside(laser->pos, w) && M_IsOutside(head, w)) {
        return false;
    }
    if (laser->length > M_HIT_MIN_LENGTH && w > M_HIT_MIN_LINE_WIDTH) {
        M_TestPlayer(laser);
    }
    M_StepSprites(laser);
    return true;
}

static bool M_BeamDone(LASER *const laser, const int32_t frames)
{
    if (laser->timer.current < frames) {
        return false;
    }
    FrameTimer_Set(&laser->timer, 0);
    return true;
}

static bool M_TickBeam(LASER *const laser, const float speed)
{
    const LASER_SPAWN *const spawn = &laser->spawn;
    M_Grow(laser, speed);
    laser->angle =
        Angle_AddNormalizeWide(laser->angle, speed * spawn->turn_speed);
    if (spawn->follow != nullptr) {
        spawn->follow(&laser->pos);
    }
    laser->pos = Vec3_Add(laser->pos, Vec3_Scale(spawn->velocity, speed));
    switch (laser->state) {
    case LASER_WAITING:
        if (M_BeamDone(laser, spawn->wait_frames)) {
            laser->state = LASER_GROWING;
        }
        break;
    case LASER_GROWING:
        if (!M_BeamDone(laser, spawn->grow_frames)) {
            const float grown = laser->timer.elapsed * spawn->width;
            laser->width = grown / (float)spawn->grow_frames;
            break;
        }
        laser->state = LASER_ON;
        laser->width = spawn->width;
        [[fallthrough]];
    case LASER_ON:
        if (!M_BeamDone(laser, spawn->hold_frames)) {
            break;
        }
        laser->state = LASER_SHRINKING;
        [[fallthrough]];
    case LASER_SHRINKING: {
        if (laser->timer.current >= spawn->shrink_frames) {
            return false;
        }
        const float shrunk = laser->timer.elapsed * spawn->width;
        laser->width = spawn->width - shrunk / (float)spawn->shrink_frames;
        break;
    }
    default:
        break;
    }
    const bool on = laser->state == LASER_GROWING || laser->state == LASER_ON;
    if (on && laser->length > M_HIT_MIN_LENGTH) {
        M_TestPlayer(laser);
    }
    M_StepSprites(laser);
    return true;
}

// Updates every laser, reading the game speed again for each laser and
// its timer, so a laser that hits Aya slows the ones after it in the
// same update.
static void M_UpdateAll(void)
{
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
        const float speed = GameTime_GetSpeed();
        const bool alive = laser->spawn.kind == LASER_LINE
            ? M_TickLine(laser, speed)
            : M_TickBeam(laser, speed);
        if (!alive) {
            M_Unlink(laser);
            continue;
        }
        FrameTimer_Tick(&laser->timer, GameTime_GetSpeed());
    }
}

// Runs nothing while the shutter opens or a photo transition stands play
// still, and runs the lasers at speed 0, hits and sprites included, while
// a photo holds the play area.
static CHAIN_STATUS M_Calc(void *const arg)
{
    if (g_PhotoPrint->shutter == PHOTO_PRINT_SHUTTER_OPEN
        || Anm_IsPhotoTransition()) {
        return CHAIN_CONTINUE;
    }
    if (!Anm_IsPhotoHeld()) {
        M_UpdateAll();
        return CHAIN_CONTINUE;
    }
    const float speed = GameTime_GetSpeed();
    GameTime_SlowDown(0.0f);
    M_UpdateAll();
    GameTime_SlowDown(speed);
    return CHAIN_CONTINUE;
}

static void M_DrawSprite(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos = Player_ToScreen(pos);
    Anm_DrawSprite(vm, Render_GetDraw());
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        laser->sprite.rotation.z =
            Angle_AddNormalizeWide(laser->angle, MATH_HALF_PI);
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

RESULT LaserPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void LaserPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    M_FreeAll();
    memset(&m_Pool, 0, sizeof(m_Pool));
}

int32_t LaserPool_Spawn(const LASER_SPAWN *const spawn)
{
    if (m_Pool.count >= LASER_COUNT) {
        return 0;
    }
    // Ids wrap past INT32_MAX to negative ones and skip 0.
    m_Pool.last_id = (int32_t)((uint32_t)m_Pool.last_id + 1u);
    if (m_Pool.last_id == 0) {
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
    const int32_t script = BulletPool_GetTypeScript(spawn->type) + spawn->color;
    M_StartSprite(&laser->sprite, script);
    laser->sprite.anchor_x = ANM_ANCHOR_CENTER;
    laser->sprite.anchor_y = ANM_ANCHOR_END;
    M_StartSprite(&laser->flare, spawn->color + M_FLARE_SCRIPT);
    laser->pos = spawn->pos;
    laser->length = spawn->length;
    laser->speed = spawn->speed;
    laser->angle = spawn->angle;
    if (spawn->kind == LASER_LINE) {
        laser->state = LASER_ON;
        laser->width = spawn->width;
        laser->traveled = laser->length > 0.0f ? M_FLOWN : 0.0f;
        laser->velocity = M_Polar(laser->angle, laser->speed);
    } else {
        laser->state = LASER_WAITING;
        laser->width = M_WAITING_WIDTH;
    }
    return laser->id;
}

void LaserPool_SetSprite(
    const int32_t id, const int32_t slot, const int32_t script)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->id == id) {
            Anm_StartScript(&laser->sprite, slot, script);
            laser->flare.shown = false;
            return;
        }
    }
}

void LaserPool_CancelAll(void)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        VEC3 step = M_Polar(laser->angle, M_PIECE_STEP / 2.0f);
        VEC3 point = Vec3_Add(laser->pos, step);
        step = Vec3_Add(step, step);
        float done = M_PIECE_STEP / 2.0f;
        while (done + M_PIECE_STEP / 2.0f < laser->length) {
            M_Burst(laser, point);
            point = Vec3_Add(point, step);
            done += M_PIECE_STEP;
        }
        laser->state = LASER_REMOVED;
    }
}

void LaserPool_SetClearRect(const VEC3 center, const VEC3 size)
{
    m_Pool.clear_center = center;
    m_Pool.clear_size = size;
}

int32_t LaserPool_CountInRect(const VEC3 center, const VEC3 size)
{
    const VEC3 half = Vec3_Scale(size, 0.5f);
    const VEC3 low = Vec3_Sub(center, half);
    const VEC3 high = Vec3_Add(center, half);
    int32_t count = 0;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        VEC3 step = M_Polar(laser->angle, M_PIECE_STEP / 2.0f);
        step.z = 0.0f;
        VEC3 point = Vec3_Add(laser->pos, step);
        step = Vec3_Add(step, step);
        float done = M_PIECE_STEP / 2.0f;
        while (done + M_PIECE_STEP / 2.0f < laser->length) {
            if (!(point.x < low.x) && !(point.x > high.x) && !(point.y < low.y)
                && !(point.y > high.y)) {
                count++;
            }
            point = Vec3_Add(point, step);
            done += M_PIECE_STEP;
        }
    }
    return count;
}

int32_t LaserPool_CountNear(const VEC3 pos, const float radius)
{
    int32_t count = 0;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        const VEC3 offset = Vec3_Sub(pos, laser->pos);
        const float sine = X87_Sin(-laser->angle);
        const float cosine = X87_Cos(-laser->angle);
        // Rounds each sum once, as the x87 keeps the products.
        const float x =
            (float)((double)offset.x * cosine - (double)offset.y * sine);
        const float y =
            (float)((double)offset.y * cosine + (double)offset.x * sine);
        const float half_width = laser->width / 2.0f;
        if (x - radius > laser->length || half_width < y - radius
            || x + radius < 0.0f || y + radius < -half_width) {
            continue;
        }
        count += M_NEAR_COUNT;
    }
    return count;
}

int32_t LaserPool_ClearRect(void)
{
    int32_t hits = 0;
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->state != LASER_REMOVED) {
            const VEC3 center = m_Pool.clear_center;
            const VEC3 size = m_Pool.clear_size;
            hits += M_Cut(laser, center, size, true);
        }
    }
    return hits;
}
