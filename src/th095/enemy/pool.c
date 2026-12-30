#include "th095/enemy/pool.h"

#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 12
#define M_DRAW_PRIORITY 10
#define M_DEFAULT_HITBOX 24.0f
#define M_DEFAULT_SCORE 100
#define M_HALF_WIDTH 192.0f
#define M_WIDTH 384.0f
#define M_HEIGHT 448.0f
// The photo pulse starts at twice its size and shrinks to nothing.
#define M_PULSE_SCALE 2.0f
// The script of bullet.anm that marks a photo target.
#define M_SCRIPT_MARKER 0x127
// A photographed enemy without a capture subroutine shows for this many
// more updates and is then removed.
#define M_PHOTOGRAPHED_UPDATES 2
#define M_ATTACHED_FOLLOW 0.07f

// The colors of the charge items that a photographed enemy drops.
static const uint32_t m_ItemColors[] = {
    COLOR_ARGB(0xff, 0xff, 0xff, 0xff), COLOR_ARGB(0xff, 0xff, 0x00, 0x00),
    COLOR_ARGB(0xff, 0x00, 0xff, 0x00), COLOR_ARGB(0xff, 0x00, 0x00, 0xff),
    COLOR_ARGB(0xff, 0x00, 0xff, 0xff),
};

// Holds where a timeline is.
typedef struct {
    int32_t index; // the next instruction
    FRAME_TIMER timer;
} M_TIMELINE;

static ENEMY_POOL m_Pool;
static ENEMY m_Template;
static M_TIMELINE m_Timelines[ECL_TIMELINE_COUNT];
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

const ENEMY_POOL *const g_EnemyPool = &m_Pool;

static void M_InitTemplate(void)
{
    ENEMY *const e = &m_Template;
    memset(e, 0, sizeof(*e));
    Anm_InitVm(&e->vm);
    BulletPool_ResetShooter(&e->shooter);
    // The sounds of a pattern and of its bullets' behaviors, until a script
    // sets others.
    e->shooter.sound = SOUND_EFFECT_SHOT_0;
    e->shooter.bullet_sound = SOUND_EFFECT_KIRA_0;
    e->flags.active = true;
    FrameTimer_Reset(&e->timer);
    e->hitbox_size =
        (VEC3) { M_DEFAULT_HITBOX, M_DEFAULT_HITBOX, M_DEFAULT_HITBOX };
    e->life = 1;
    e->score = M_DEFAULT_SCORE;
    e->scripts.left = -1;
    e->scripts.right = -1;
    e->scripts.idle = -1;
    e->flags.stays_offscreen = true;
    EnemyEcl_Init(&e->script);
}

static void M_Deactivate(ENEMY *const enemy)
{
    Anm_Remove(&enemy->script.marker.pulse_vm);
    Anm_Remove(&enemy->attached_effect);
    EnemyEcl_FreeThreads(&enemy->script);
    memset(enemy, 0, sizeof(*enemy));
}

static ENEMY *M_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life,
    const ECL_VARS *const vars, const bool mirrored)
{
    for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
        ENEMY *const enemy = &m_Pool.enemies[i];
        if (enemy->flags.active) {
            continue;
        }
        *enemy = m_Template;
        enemy->index = i;
        enemy->flags.mirrored = mirrored;
        if (life >= 0) {
            enemy->life = life;
        }
        enemy->pos = pos;
        EnemyEcl_StartSub(&enemy->script.main, (int16_t)sub);
        if (vars != nullptr) {
            enemy->script.main.vars = *vars;
        }
        if (EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
            M_Deactivate(enemy);
            return nullptr;
        }
        enemy->max_life = enemy->life;
        enemy->phase_life = enemy->life;
        return enemy;
    }
    return nullptr;
}

static void M_RunTimelineInstr(const ECL_TIMELINE_INSTR *const instr)
{
    const ECL_ARG *const a = instr->args;
    bool mirrored = false;
    switch ((ECL_TIMELINE_OP)instr->opcode) {
    case ECL_TIMELINE_SPAWN_MIRRORED:
        mirrored = true;
        [[fallthrough]];
    case ECL_TIMELINE_SPAWN:
    case ECL_TIMELINE_SPAWN_AGAIN: {
        const VEC3 pos = { a[1].f, a[2].f, 0.0f };
        EnemyPool_Spawn(a[0].i, pos, a[3].i, a[4].i, a[5].i, mirrored);
        break;
    }
    case ECL_TIMELINE_SPAWN_WITH_ARGS_MIRRORED:
        mirrored = true;
        [[fallthrough]];
    case ECL_TIMELINE_SPAWN_WITH_ARGS: {
        const VEC3 pos = { a[1].f, a[2].f, 0.0f };
        ENEMY *const enemy =
            EnemyPool_Spawn(a[0].i, pos, a[3].i, -1, a[6].i, mirrored);
        if (enemy != nullptr) {
            enemy->timeline_args[0] = a[4].i;
            enemy->timeline_args[1] = a[5].i;
        }
        break;
    }
    case ECL_TIMELINE_SPAWN_IN_RANGE_MIRRORED:
        mirrored = true;
        [[fallthrough]];
    case ECL_TIMELINE_SPAWN_IN_RANGE: {
        const float x = Random_F32InRange(a[2].f - a[1].f) + a[1].f;
        const VEC3 pos = { x, a[3].f, 0.0f };
        EnemyPool_Spawn(a[0].i, pos, a[4].i, a[5].i, a[6].i, mirrored);
        break;
    }
    case ECL_TIMELINE_SPAWN_ACROSS_MIRRORED:
        mirrored = true;
        [[fallthrough]];
    case ECL_TIMELINE_SPAWN_ACROSS: {
        const VEC3 pos = { Random_F32() * M_WIDTH, a[1].f, 0.0f };
        EnemyPool_Spawn(a[0].i, pos, a[2].i, a[3].i, a[4].i, mirrored);
        break;
    }
    default:
        // The scene's timelines name no enemy for the slot opcodes, which
        // then do nothing.
        break;
    }
}

static void M_RunTimeline(const int32_t index)
{
    const ECL_TIMELINE *const timeline = EnemyEcl_GetTimeline(index);
    M_TIMELINE *const t = &m_Timelines[index];
    while (timeline->instrs[t->index].time >= 0) {
        const ECL_TIMELINE_INSTR *const instr = &timeline->instrs[t->index];
        if (t->timer.current < instr->time) {
            break;
        }
        if (t->timer.current == instr->time) {
            M_RunTimelineInstr(instr);
        }
        t->index++;
    }
    FrameTimer_Tick(&t->timer, GameTime_GetSpeed());
}

static void M_RunSchedules(ENEMY *const enemy)
{
    ECL_SCRIPT *const script = &enemy->script;
    for (int32_t i = 0; i < ECL_SCHEDULE_COUNT; i++) {
        const int32_t photo = script->schedule_photos[i];
        if (photo < 0 || g_PlayerCamera->photos < photo) {
            continue;
        }
        EnemyEcl_StartSub(&script->main, (int16_t)script->schedule_subs[i]);
        script->schedule_photos[i] = -1;
        EnemyEcl_FreeThreads(script);
        enemy->shot_interval = 0;
    }
}

static void M_UpdateMarkers(ENEMY *const enemy)
{
    ECL_MARKER *const m = &enemy->script.marker;
    const float speed = GameTime_GetSpeed();
    if (m->pulse_timer.current > 0) {
        FrameTimer_Advance(&m->pulse_timer, -1.0f, speed);
    }
    ANM_VM *const pulse = Anm_Find(m->pulse_vm);
    if (pulse != nullptr && m->pulse_timer.current > 0) {
        pulse->pos_offset = Player_ToScreen(enemy->pos);
        const float scale =
            m->pulse_timer.elapsed / m->pulse_duration.elapsed * M_PULSE_SCALE;
        pulse->scale_x = scale;
        pulse->scale_y = scale;
    } else if (m->pulse_vm != 0) {
        Anm_Remove(&m->pulse_vm);
    }
    if (!m->shown || !enemy->flags.photo_target) {
        Anm_Remove(&m->vm);
        return;
    }
    ANM_VM *const marker = Anm_Find(m->vm);
    if (m->vm == 0) {
        const VEC3 at = Player_ToScreen(enemy->world_pos);
        m->vm = Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_MARKER, at);
    } else if (marker != nullptr) {
        marker->pos_offset = Player_ToScreen(enemy->pos);
    }
}

// Eases the attached effect 0.07 of the way to the enemy a frame.
static void M_FollowAttachedEffect(const ENEMY *const enemy)
{
    ANM_VM *const vm = Anm_Find(enemy->attached_effect);
    if (vm == nullptr || enemy->flags.effect_frozen) {
        return;
    }
    const VEC3 goal = Player_ToScreen(enemy->pos);
    const VEC3 at = vm->pos_offset;
    vm->pos_offset = (VEC3) {
        (goal.x - at.x) * M_ATTACHED_FOLLOW + at.x,
        (goal.y - at.y) * M_ATTACHED_FOLLOW + at.y,
        (goal.z - at.z) * M_ATTACHED_FOLLOW + at.z,
    };
}

// Returns whether enemy has left the play area, by the size of its
// sprite.
static bool M_IsOutside(const ENEMY *const enemy)
{
    const ANM_VM *const vm = &enemy->vm;
    float width = 0.0f;
    float height = 0.0f;
    if (vm->sprite >= 0) {
        width = vm->sprite_width * vm->scale_x;
        height = vm->sprite_height * vm->scale_y;
    }
    const VEC3 pos = enemy->pos;
    return width + pos.x <= -M_HALF_WIDTH || pos.x - width >= M_HALF_WIDTH
        || height + pos.y <= 0.0f || pos.y - height >= M_HEIGHT;
}

// Runs a frame of enemy. Returns whether it is still active.
static bool M_UpdateEnemy(ENEMY *const enemy)
{
    ECL_MARKER *const marker = &enemy->script.marker;
    if (marker->shown) {
        FrameTimer_Advance(&marker->timer, -1.0f, GameTime_GetSpeed());
        if (marker->timer.current <= 0) {
            marker->shown = false;
        }
    }
    M_RunSchedules(enemy);
    if (EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
        M_Deactivate(enemy);
        return false;
    }
    EnemyEcl_ApplyVelocity(enemy);
    EnemyEcl_ClampPos(enemy);
    M_FollowAttachedEffect(enemy);
    M_UpdateMarkers(enemy);
    if (!enemy->flags.stays_offscreen) {
        if (!M_IsOutside(enemy)) {
            enemy->flags.entered = true;
        } else if (enemy->flags.entered) {
            M_Deactivate(enemy);
            return false;
        }
    }
    if (enemy->flags.collidable) {
        Player_HitIfTouching(enemy->pos, enemy->hitbox_size);
    }
    Anm_Step(&enemy->vm);
    return true;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (Anm_IsPhotoHeld()) {
        return CHAIN_CONTINUE;
    }
    for (int32_t i = 0; i < EnemyEcl_GetTimelineCount(); i++) {
        M_RunTimeline(i);
    }
    m_Pool.count = 0;
    for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
        ENEMY *const enemy = &m_Pool.enemies[i];
        if (!enemy->flags.active) {
            continue;
        }
        if (enemy->photographed != 0) {
            if (enemy->photographed >= M_PHOTOGRAPHED_UPDATES) {
                M_Deactivate(enemy);
                continue;
            }
            enemy->photographed++;
        } else if (!M_UpdateEnemy(enemy)) {
            continue;
        }
        m_Pool.count++;
        FrameTimer_Tick(&enemy->timer, GameTime_GetSpeed());
    }
    const ENEMY *const target = m_Pool.photo_targets[0];
    PlayerCamera_SetTarget(target != nullptr ? &target->pos : nullptr);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (int32_t list = 0; list < ENEMY_POOL_DRAW_LIST_COUNT; list++) {
        for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
            ENEMY *const enemy = &m_Pool.enemies[i];
            if (!enemy->flags.active || enemy->flags.hidden
                || enemy->draw_list != list) {
                continue;
            }
            enemy->vm.pos_offset = Player_ToScreen(enemy->pos);
            Anm_DrawSprite(&enemy->vm, Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

RESULT EnemyPool_Load(const int32_t enemy, const char *const ecl_path)
{
    char path[16];
    snprintf(path, sizeof(path), "enm%d.anm", enemy);
    MUST(Anm_Load(ENEMY_POOL_ANM_SLOT, path));
    MUST(EnemyEcl_Load(ecl_path));
    M_InitTemplate();
    return OK;
}

RESULT EnemyPool_Register(void)
{
    memset(m_Timelines, 0, sizeof(m_Timelines));
    for (int32_t i = 0; i < ECL_TIMELINE_COUNT; i++) {
        FrameTimer_Reset(&m_Timelines[i].timer);
    }
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void EnemyPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
        EnemyEcl_FreeThreads(&m_Pool.enemies[i].script);
    }
    memset(&m_Pool, 0, sizeof(m_Pool));
    EnemyEcl_ResetCallArgs();
    EnemyEcl_Free();
    Anm_Free(ENEMY_POOL_ANM_SLOT);
}

ENEMY *EnemyPool_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const bool mirrored)
{
    ENEMY *const enemy = M_Spawn(sub, pos, life, nullptr, mirrored);
    if (enemy != nullptr) {
        enemy->item = (int8_t)item;
        if (score >= 0) {
            enemy->score = score;
        }
    }
    return enemy;
}

ENEMY *EnemyPool_SpawnWithVars(
    const int32_t sub, const VEC3 pos, const int32_t life,
    const ECL_VARS *const vars)
{
    ENEMY *const enemy = M_Spawn(sub, pos, life, vars, false);
    if (enemy != nullptr) {
        enemy->item = 0;
    }
    return enemy;
}

void EnemyPool_SetPhotoTarget(ENEMY *const enemy, const int32_t slot)
{
    if (slot >= 0) {
        m_Pool.photo_targets[slot] = enemy;
        enemy->flags.photo_target = true;
        enemy->photo_slot = (uint8_t)slot;
    } else {
        m_Pool.photo_targets[enemy->photo_slot] = nullptr;
        enemy->flags.photo_target = false;
    }
}

void EnemyPool_ClearNonTargets(void)
{
    for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
        if (!m_Pool.enemies[i].flags.photo_target) {
            M_Deactivate(&m_Pool.enemies[i]);
        }
    }
}

void EnemyPool_RestartPhotoTargets(const int32_t slot)
{
    for (int32_t i = 0; i < ENEMY_POOL_PHOTO_TARGET_COUNT; i++) {
        ENEMY *const enemy = m_Pool.photo_targets[i];
        if (enemy != nullptr) {
            ECL_SCRIPT *const script = &enemy->script;
            EnemyEcl_StartSub(&script->main, script->slots[slot]);
        }
    }
}

int32_t EnemyPool_PhotographRect(const VEC3 center, const VEC3 size)
{
    const VEC3 half = Vec3_Scale(size, 0.5f);
    const VEC3 low = Vec3_Sub(center, half);
    const VEC3 high = Vec3_Add(half, center);
    int32_t count = 0;
    for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
        ENEMY *const enemy = &m_Pool.enemies[i];
        if (!enemy->flags.active || enemy->flags.photo_target
            || enemy->photographed != 0 || enemy->flags.hidden
            || enemy->flags.untargetable || enemy->script.marker.shown) {
            continue;
        }
        const VEC3 box = Vec3_Scale(enemy->hitbox_size, 0.5f);
        const VEC3 min = Vec3_Sub(enemy->pos, box);
        const VEC3 max = Vec3_Add(box, enemy->pos);
        if (max.x < low.x || min.x > high.x || max.y < low.y
            || min.y > high.y) {
            continue;
        }
        if (enemy->script.capture_sub < 0) {
            enemy->photographed = 1;
        } else {
            EnemyEcl_StartSub(&enemy->script.main, enemy->script.capture_sub);
        }
        for (size_t c = 0; c < ARRAY_SIZE(m_ItemColors); c++) {
            ItemPool_Spawn(enemy->pos, m_ItemColors[c]);
        }
        count++;
    }
    return count;
}
