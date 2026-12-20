#include "th09/enemy/pool.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/bullet_pool.h"
#include "th09/enemy/ecl/vm.h"
#include "th09/enemy/timeline.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 0xa
#define M_DRAW_PRIORITY_LOW 0xa
#define M_DRAW_PRIORITY_HIGH 0x11
#define M_NOWHERE -999.0f
#define M_CONTACT_SCALE 1.5f
#define M_BURST_SPREAD 0.15707964f // 9 degrees
#define M_SURVIVE_INVULNERABLE_FRAMES 90
#define M_CLEAR_BONUS_START 2000
#define M_CLEAR_BONUS_STEP 30
#define M_CONTACT_STEP 6
#define M_ORBIT_GROWTH 0.3f
#define M_ORBIT_TURN 0.031415928f
#define M_YELLOW COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_FLASH_COLOR 0xff6080u
#define M_TRAIL_GONE -990.0f
#define M_FULL_TURN MATH_TWO_PI
#define M_STRIP_ANGLE_EPSILON 0.00001f
#define M_EFFECT_SMOKE ((EFFECT_TYPE)9)
#define M_EFFECT_SPIRIT_HIT ((EFFECT_TYPE)5)
#define M_EFFECT_DEATH 0x14
#define M_DEATH_AREA_RADIUS 32.0f
#define M_DEATH_AREA_DELAY 4
#define M_SPIRIT_SEND_MAX 25
#define M_SPIRIT_LAND_MAX 10
#define M_SPIRIT_LIFE 0x14
#define M_SPIRIT_SCORE 1000
#define M_CARRIER_SUB 0x13
#define M_CARRIER_LIFE 0x33e
#define M_CARRIER_SCORE 10000

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw_low;
    CHAIN_ELEM draw_high;
    SIDE_ID side;
} M_ELEMS;

static ENEMY_POOL m_Pools[SIDE_SHARED];

const ENEMY_POOL *const g_EnemyPools = m_Pools;

static ENEMY m_Templates[SIDE_SHARED];
static M_ELEMS m_Elems[SIDE_SHARED];
// Whether a side loaded the enemy ANM, which both sides share.
static bool m_AnmLoaded;

static SIDE_ID M_Other(const SIDE_ID side)
{
    return side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
}

static void M_ResetPool(const SIDE_ID side)
{
    memset(&m_Pools[side], 0, sizeof(m_Pools[side]));
    ENEMY *const enemy = &m_Templates[side];
    memset(enemy, 0, sizeof(*enemy));
    enemy->side = side;
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        enemy->vms[i].script_index = -1;
    }
    for (int32_t i = 0; i < ENEMY_TRAIL_COUNT; i++) {
        enemy->trail.boxes[i].pos.x = M_NOWHERE;
    }
    enemy->script.state.frame_func = -1;
    enemy->flags.active = true;
    Timer_Set(&enemy->callbacks.timer, 0);
    enemy->hitbox_size = (VEC3) { 24.0f, 24.0f, 24.0f };
    enemy->life = 1;
    enemy->score = 100;
    Timer_Set(&enemy->shots.timer, 0);
    enemy->turns.left = -1;
    enemy->turns.right = -1;
    enemy->turns.still = -1;
    enemy->flags.shootable = true;
    enemy->flags.takes_damage = true;
    enemy->flags.hit_by_shots = true;
    enemy->flags.death = ENEMY_DEATH_REMOVE;
    enemy->script.death_sub = -1;
    enemy->script.pending_interrupt = -1;
    for (int32_t i = 0; i < ENEMY_LIFE_CALLBACK_COUNT; i++) {
        enemy->callbacks.life[i] = -1;
    }
    enemy->callbacks.time = -1;
    enemy->shots.rank_speed_low = -0.15f;
    enemy->shots.rank_speed_high = 0.15f;
    enemy->shots.shooter.sound = SOUND_EFFECT_SHOT_0;
    enemy->shots.shooter.bullet_sound = SOUND_EFFECT_KIRA_0;
    enemy->shots.min_distance_sq = 1024.0f;
}

// Runs a frame of the enemy's script. Returns false once the enemy is
// gone.
static bool M_RunScript(ENEMY *const enemy)
{
    return EnemyEcl_RunEnemy(enemy) == ECL_RUN_CONTINUE;
}

// Fires the burst of a bursting enemy: a row of 3 bullets aimed at the
// player, 1 on Shikieiki's side, 9 degrees apart at 1 + rank / 10.
static void M_FireBurst(const ENEMY *const enemy)
{
    const bool eiki = g_Session->run.characters[enemy->side] == CHARACTER_EIKI;
    BULLET_SHOOTER shooter = {};
    BulletPool_ResetShooter(&shooter);
    shooter.type = 1;
    shooter.color = 2;
    shooter.pos = enemy->move.pos;
    shooter.aim = BULLET_AIM_FAN_AT_PLAYER;
    // The x87 runs at 24-bit precision, so the product rounds to float
    // before the sum.
    shooter.speed1 = (float)g_Session->rank.value * 0.1f + 1.0f;
    shooter.angle2 = M_BURST_SPREAD;
    shooter.columns = eiki ? 1 : 3;
    shooter.rows = 1;
    shooter.flags = BULLET_FLAG_SPAWN_2;
    BulletPool_FirePattern(enemy->side, BULLET_SET_ATTACK, &shooter);
}

static void M_UpdateAbsPos(ENEMY *const enemy)
{
    enemy->move.abs_pos = Vec3_Add(enemy->move.pos, enemy->move.origin);
    enemy->move.abs_pos.z = 0.0f;
}

static bool M_HasTickedEvery(const TIMER *const timer, const int32_t frames)
{
    return Timer_HasTicked(timer) && timer->current % frames == 0;
}

// Moves the enemy by its velocity at the game speed: velocity2 unmirrored
// while it bursts.
static void M_Move(ENEMY *const enemy)
{
    const float speed = GameTime_GetSpeed();
    enemy->move.step = Vec3_Sub(enemy->move.pos, enemy->move.prev_pos);
    enemy->move.prev_pos = enemy->move.pos;
    if (enemy->flags.bursting) {
        enemy->move.pos.x += speed * enemy->move.velocity2.x;
        enemy->move.pos.y += speed * enemy->move.velocity2.y;
        return;
    }
    if (!enemy->flags.mirrored) {
        enemy->move.pos.x += speed * enemy->move.velocity.x;
    } else {
        enemy->move.pos.x -= speed * enemy->move.velocity.x;
    }
    enemy->move.pos.y += speed * enemy->move.velocity.y;
}

static void M_MoveOrbits(ENEMY *const enemy)
{
    for (int32_t i = 0; i < enemy->orbits.count; i++) {
        EFFECT *const effect = enemy->orbits.effects[i];
        if (effect == nullptr) {
            continue;
        }
        effect->origin = enemy->move.pos;
        if (effect->radius < enemy->orbits.radius) {
            effect->radius += M_ORBIT_GROWTH;
        } else {
            effect->radius = enemy->orbits.radius;
        }
        effect->angle = Angle_AddNormalize(effect->angle, M_ORBIT_TURN);
    }
}

static bool M_IsInPlayArea(const ENEMY *const enemy, const VEC3 pos)
{
    const ANM_SPRITE *const sprite = enemy->vm.sprite_data;
    ASSERT(sprite != nullptr);
    return Playfield_IsInArea(pos.x, pos.y, sprite->width, sprite->height);
}

// Returns whether the enemy left the play area after it came on screen:
// with a trail, only once the end of the trail left it too.
static bool M_HasLeft(const ENEMY *const enemy)
{
    if (!enemy->flags.on_screen || enemy->flags.stays_off_screen
        || M_IsInPlayArea(enemy, enemy->move.abs_pos)) {
        return false;
    }
    if (enemy->trail.flags == 0) {
        return true;
    }
    ASSERT(enemy->trail.count > 0);
    return !M_IsInPlayArea(
        enemy, enemy->trail.boxes[enemy->trail.count - 1].pos);
}

static void M_MoveTrail(ENEMY *const enemy)
{
    ENEMY_TRAIL_BOX *const boxes = enemy->trail.boxes;
    for (int32_t i = enemy->trail.count - 1; i > 0; i--) {
        boxes[i] = boxes[i - 1];
    }
    boxes[0] = (ENEMY_TRAIL_BOX) {
        enemy->move.abs_pos,
        enemy->move.velocity,
        enemy->move.angle,
    };
}

static void M_StepSprites(ENEMY *const enemy)
{
    enemy->vm.color = enemy->color;
    Anm_Step(&enemy->vm);
    enemy->color = enemy->vm.color;
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        ANM_VM *const vm = &enemy->vms[i];
        if (vm->script_index >= 0 && Anm_Step(vm)) {
            vm->script_index = -1;
        }
    }
}

// Runs the script and the move of enemy. Returns false once it is gone.
static bool M_RunEnemy(ENEMY *const enemy)
{
    if (!M_RunScript(enemy)) {
        enemy->flags.active = false;
        Enemy_Despawn(enemy);
        return false;
    }
    if (!enemy->flags.warping_to_boss) {
        Enemy_ClampPos(enemy);
        M_Move(enemy);
        Enemy_ClampPos(enemy);
    }
    M_UpdateAbsPos(enemy);
    if (enemy->trail.flags != 0) {
        M_MoveTrail(enemy);
    }
    if (enemy->vm.sprite_data == nullptr) {
        enemy->flags.hidden = true;
    }
    if (!enemy->flags.hidden && !enemy->flags.on_screen
        && M_IsInPlayArea(enemy, enemy->move.abs_pos)) {
        enemy->flags.on_screen = true;
    } else if (M_HasLeft(enemy)) {
        enemy->flags.active = false;
        Enemy_Despawn(enemy);
        return false;
    }
    // ecl: th09's life and time callbacks never start a subroutine.
    M_StepSprites(enemy);
    return true;
}

// Hands side's player a body box at pos, two thirds of size.
static void M_TouchAt(const SIDE_ID side, const VEC3 pos, const VEC3 size)
{
    const VEC3 box = Vec3_Scale(size, 1.0f / M_CONTACT_SCALE);
    Player_AddThreat(side, pos, box, nullptr);
}

// Hands the player the body of enemy and of every sixth box of its trail
// up to contact_count, narrowing along a narrow trail.
static void M_TouchPlayer(const ENEMY *const enemy)
{
    M_TouchAt(enemy->side, enemy->move.abs_pos, enemy->hitbox_size);
    if (enemy->trail.flags == 0) {
        return;
    }
    VEC3 size = enemy->hitbox_size;
    for (int32_t i = 1; i < enemy->trail.contact_count; i += M_CONTACT_STEP) {
        if ((enemy->trail.flags & ENEMY_TRAIL_NARROW) != 0) {
            // D3DX divides by multiplying with the inverse.
            const float count = (float)enemy->trail.contact_count;
            const VEC3 part = Vec3_Scale(enemy->hitbox_size, (float)i);
            size = Vec3_Sub(enemy->hitbox_size, Vec3_Scale(part, 1.0f / count));
        }
        M_TouchAt(enemy->side, enemy->trail.boxes[i].pos, size);
    }
}

// Lowers the life of enemy by the player's shots. Returns whether they hit
// and sets *kind to 1 or 2 when the damage was all bullets or all spell
// areas.
static bool M_TakeDamage(ENEMY *const enemy, int32_t *const kind)
{
    const SIDE_ID side = enemy->side;
    int32_t hurt = Player_CalcDamage(
        side, enemy->move.abs_pos, enemy->hitbox_size, &enemy->bullet_damage,
        &enemy->spell_damage);
    if (enemy->extra_hitbox_size.x > 0.0f) {
        Player_CalcDamage(
            side, enemy->move.abs_pos, enemy->extra_hitbox_size,
            &enemy->bullet_damage, &enemy->spell_damage);
    }
    const bool hit = hurt > 0;
    if (hit && enemy->flags.takes_damage) {
        if (Timer_GetFloat(&enemy->invulnerable_timer) > 0.0f) {
            hurt = enemy->flags.boss ? hurt / 9 : 0;
        }
        if (hurt == enemy->bullet_damage) {
            *kind = 1;
        }
        if (hurt == enemy->spell_damage) {
            *kind = 2;
        }
        // Spirits take four times the spell damage and a quarter of the
        // bullets', a half while they burst.
        if (enemy->flags.spirit != 0) {
            const int32_t bullets = enemy->bullet_damage;
            const int32_t share = enemy->flags.bursting ? 2 : 4;
            hurt = (hurt - bullets) * 4 + bullets / share;
        }
        enemy->life -= hurt;
        enemy->last_damage = hurt;
    }
    Player_OfferTarget(side, enemy->move.abs_pos);
    return hit;
}

// Sends the next spirit from the camera's play area to the other side, as
// a spirit that shots killed does: one level up, while the other side has
// fewer than 25.
static void M_SendSpirit(const ENEMY *const enemy)
{
    const SIDE_ID side = enemy->side;
    if (m_Pools[M_Other(side)].spirit_count >= M_SPIRIT_SEND_MAX) {
        return;
    }
    VEC3 at = Playfield_ToScreen(g_Playfield->camera, enemy->move.pos);
    at.z = 0.0f;
    VEC3 target = {};
    target.x = Random_F32SignedInRange(g_Playfield->area.width * 0.5f - 8.0f);
    target.y = Random_F32InRange(128.0f);
    const int32_t level = enemy->flags.spirit;
    const EFFECT_SEND sent = {
        .from = side,
        .sprite = (int16_t)(level > 2 ? 2 : level),
        .color = (int16_t)(level + 1 > 3 ? 3 : level + 1),
    };
    EFFECT *const effect =
        EffectPool_Send(EFFECT_SEND_SPIRIT, at, target, &sent);
    Playfield_SetCamera(side);
    effect->send.load.speed = Random_F32InRange(0.5f) * 0.016666668f;
}

// Returns the radius that the clear circle of a death grows by a frame.
static float M_DeathGrowth(const int8_t effect)
{
    switch (effect) {
    case 0:
        return 5.0f;
    case 1:
        return 5.5f;
    case 2:
        return 6.0f;
    default:
        return 6.25f;
    }
}

// Scores the kill of enemy into the combo, by kind of the damage that
// killed it, clears around it and sends a spirit on.
static void M_DropItems(ENEMY *const enemy, const int32_t kind)
{
    const SIDE_ID side = enemy->side;
    const VEC3 at = enemy->move.abs_pos;
    if (kind != 0) {
        Player_RestartCombo(side);
    }
    if (enemy->flags.item_carrier) {
        Sound_PlayEffectAt(SOUND_EFFECT_ENEMY_DEATH_BIG, at.x);
        Player_CountKill(side, at, 400, 0, 300, 1000);
        Player_AddDrop(side, enemy->death.item, enemy->move.pos);
        return;
    }
    if (enemy->flags.attack_level != 0) {
        Sound_PlayEffectAt(SOUND_EFFECT_ENEMY_DEATH_BIG, at.x);
        Player_AddDrop(side, Random_U16InRange(4), enemy->move.pos);
    }
    Sound_PlayEffectAt(SOUND_EFFECT_ENEMY_DEATH_0 + enemy->index % 2, at.x);
    const uint8_t spirit = enemy->flags.spirit;
    if (spirit != 0 && kind != 0 && !enemy->flags.bursting) {
        EffectPool_Spawn(side, M_EFFECT_SPIRIT_HIT, at, 1, COLOR_WHITE);
    } else {
        const int8_t effect = enemy->death.effect;
        EffectPool_Spawn(
            side, (EFFECT_TYPE)(effect + M_EFFECT_DEATH), at, 1, COLOR_WHITE);
        Player_AddAreaCircle(
            side, PLAYER_AREA_SEND, at, M_DEATH_AREA_RADIUS,
            M_DeathGrowth(effect), spirit != 0 ? 2 : 3, effect + 8,
            M_DEATH_AREA_DELAY);
    }
    static const int32_t extras[] = { 4, 10, 20, 30 };
    const int32_t extra = spirit < 4 ? extras[spirit] : 50;
    int32_t kills = g_Players[side].combo.kills;
    const int32_t attack = kills > 10 ? 60 : kills * 3 + 30;
    const int32_t spirits = spirit != 0 ? 0 : kills > 24 ? 28 : kills + 4;
    int32_t value = 0;
    if (spirit == 0) {
        value = kills > 100 ? 3000 : kills * 30 + 10;
    } else {
        value = kills > 50 ? 11000 : (kills + 5) * 200;
    }
    if (kind != 0) {
        value *= 2;
    }
    Player_CountKill(side, at, attack, spirits, extra, value);
    kills = g_Players[side].combo.kills;
    Player_AddGauge(side, kills > 128 ? 2.0f : kills * 0.0078125f + 1.0f);
    if (spirit != 0 && spirit < 3 && kind < 2) {
        M_SendSpirit(enemy);
    }
}

static void M_Survive(ENEMY *const enemy)
{
    enemy->flags.takes_damage = false;
    enemy->flags.death = ENEMY_DEATH_REMOVE;
    enemy->life = 1;
    if (enemy->death.effect >= 0) {
        const EFFECT_TYPE type = (EFFECT_TYPE)(enemy->death.effect + 20);
        for (int32_t i = 0; i < 3; i++) {
            EffectPool_Spawn(
                enemy->side, type, enemy->move.abs_pos, 1, COLOR_WHITE);
        }
    }
    if (g_Players[enemy->side].state.value == PLAYER_ALIVE) {
        Player_SetInvulnerable(enemy->side, M_SURVIVE_INVULNERABLE_FRAMES);
    }
    enemy->flags.halted_by_bomb = false;
    enemy->flags.intangible_during_bomb = false;
}

static void M_ClearCallbacks(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ENEMY_LIFE_CALLBACK_COUNT; i++) {
        enemy->callbacks.life[i] = -1;
    }
    enemy->callbacks.time = -1;
}

// Runs the death of enemy by its death mode, scores its kill and starts
// its death subroutine.
static void M_Die(ENEMY *const enemy, const int32_t kind)
{
    const SIDE_ID side = enemy->side;
    enemy->flags.has_died = true;
    enemy->callbacks.phase_seconds_left =
        (enemy->callbacks.time - enemy->callbacks.timer.current) / 60;
    M_ClearCallbacks(enemy);
    Enemy_FreeThreads(enemy);
    switch (enemy->flags.death) {
    case ENEMY_DEATH_SURVIVE:
        M_Survive(enemy);
        break;
    case ENEMY_DEATH_KEEP:
        Session_AddScore(side, enemy->score);
        enemy->flags.kept_dead = true;
        enemy->flags.shootable = false;
        enemy->flags.takes_damage = false;
        enemy->flags.hit_by_shots = false;
        if (enemy->flags.boss) {
            Enemy_FadeOutOrbits(enemy);
        }
        enemy->life = 0;
        break;
    case ENEMY_DEATH_REMOVE:
        Session_AddScore(side, enemy->score);
        enemy->flags.active = false;
        if (enemy->flags.boss) {
            Enemy_FadeOutOrbits(enemy);
        }
        enemy->life = 0;
        break;
    case ENEMY_DEATH_DROP:
        enemy->life = 0;
        break;
    }
    if (!enemy->flags.cancelled) {
        M_DropItems(enemy, kind);
    }
    if (enemy->script.death_sub < 0) {
        return;
    }
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    enemy->script.depth = 0;
    M_ClearCallbacks(enemy);
    Enemy_FreeThreads(enemy);
    enemy->shots.shooter = m_Templates[enemy->side].shots.shooter;
    enemy->shots.interval = 0;
    EnemyEcl_StartSub(
        &enemy->script.state, ECL_FILE_ENEMY, enemy->script.death_sub);
    enemy->script.death_sub = -1;
}

static void M_UpdateHitFlash(ENEMY *const enemy, const bool hit)
{
    ANM_VM *const vm = &enemy->vm;
    if (enemy->hit_flash_frames != 0) {
        enemy->hit_flash_frames--;
        vm->use_color2 = false;
    } else if (hit) {
        const int32_t sound = enemy->callbacks.proximity < 2
            ? SOUND_EFFECT_DAMAGE
            : SOUND_EFFECT_DAMAGE_1;
        Sound_PlayEffectAt(sound, enemy->move.abs_pos.x);
        vm->color2 = (vm->color & 0xff000000u) | M_FLASH_COLOR;
        vm->use_color2 = true;
        enemy->hit_flash_frames = 1;
    } else {
        vm->use_color2 = false;
    }
}

static void M_AddToDrawList(ENEMY_POOL *const pool, ENEMY *const enemy)
{
    ENEMY **const head = &pool->draw_lists[enemy->draw_list];
    enemy->next_drawn = *head;
    *head = enemy;
}

// Counts enemy, and returns whether it holds the next timeline back.
static void M_Count(ENEMY_POOL *const pool, const ENEMY *const enemy)
{
    pool->active_count++;
    const ENEMY_FLAGS *const flags = &enemy->flags;
    if (flags->spirit == 0 && flags->attack_level == 0 && !flags->uncounted) {
        pool->holding_count++;
    }
    if (flags->attack_level != 0) {
        pool->attack_count++;
    }
    if (flags->spirit != 0) {
        pool->spirit_count++;
    }
}

// Runs a bursting enemy's smoke and burst. Returns false once it burst.
static bool M_Burst(const ENEMY_POOL *const pool, ENEMY *const enemy)
{
    if (M_HasTickedEvery(&enemy->burst_timer, 2)) {
        EffectPool_Spawn(
            enemy->side, M_EFFECT_SMOKE, enemy->move.pos, 1, COLOR_WHITE);
    }
    if (enemy->burst_timer.current <= pool->burst_frames) {
        return true;
    }
    M_FireBurst(enemy);
    enemy->flags.active = false;
    Enemy_Despawn(enemy);
    return false;
}

// Keeps the enemy that the CPU aims at and shows the boss's marker.
static void M_UpdateTargets(ENEMY_POOL *const pool, ENEMY *const enemy)
{
    // ascii: a boss moves its marker below the play area and sets its
    // state by its hit flash and its proximity.
    if ((enemy->flags.lead && pool->target == nullptr)
        || enemy->flags.bursting) {
        pool->target = enemy;
    }
    if (pool->first == nullptr) {
        pool->first = enemy;
    }
    if (enemy->flags.attack_level == 3) {
        Gui_ShowEnemyMarker(enemy->side, enemy->move.pos);
        pool->target = enemy;
    } else if (enemy->flags.item_carrier) {
        pool->target = enemy;
    }
}

static void M_UpdateEnemy(ENEMY_POOL *const pool, ENEMY *const enemy)
{
    const SIDE_ID side = enemy->side;
    bool hit = false;
    int32_t kind = 0;
    if (enemy->flags.cancelled) {
        M_UpdateAbsPos(enemy);
        M_Die(enemy, kind);
    } else {
        M_Count(pool, enemy);
        if (enemy->flags.bursting && !M_Burst(pool, enemy)) {
            return;
        }
        const bool halted = enemy->flags.halted
            || (enemy->flags.halted_by_bomb
                && g_Players[side].state.value != PLAYER_ALIVE);
        if (halted) {
            Timer_SubAt(&enemy->callbacks.timer, 1, GameTime_GetSpeed());
        } else {
            if (!M_RunEnemy(enemy)) {
                return;
            }
            if (!enemy->flags.hidden && !enemy->flags.hidden_by_bomb) {
                const bool medicine =
                    g_Session->run.characters[side] == CHARACTER_MEDICINE;
                if (enemy->flags.shootable
                    && (enemy->flags.spirit == 0 || !medicine)) {
                    M_TouchPlayer(enemy);
                }
                enemy->last_damage = 0;
                if (enemy->flags.hit_by_shots) {
                    hit = M_TakeDamage(enemy, &kind);
                }
            }
            if (enemy->flags.has_died && enemy->life > 0) {
                enemy->flags.has_died = false;
            }
            if (enemy->life <= 0 && !enemy->flags.has_died
                && !enemy->flags.undying) {
                M_Die(enemy, kind);
            }
        }
    }
    M_UpdateHitFlash(enemy, hit);
    M_UpdateTargets(pool, enemy);
    M_MoveOrbits(enemy);
    Timer_TickAt(&enemy->callbacks.timer, GameTime_GetSpeed());
    if (Timer_GetFloat(&enemy->invulnerable_timer) > 0.0f) {
        Timer_SubAt(&enemy->invulnerable_timer, 1, GameTime_GetSpeed());
    }
    if (!enemy->flags.hidden && enemy->flags.active) {
        M_AddToDrawList(pool, enemy);
    }
}

// EnemyManager::OnUpdate differs from the original's by 25 bytes in the
// decomp; see the asm-check notes.
static CHAIN_STATUS M_Update(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    ENEMY_POOL *const pool = &m_Pools[side];
    if (Session_IsHeld()) {
        return CHAIN_CONTINUE;
    }
    Gui_ShowEnemyMarker(side, (VEC3) { M_NOWHERE, 0.0f, 0.0f });
    for (int32_t i = 0; i < ENEMY_DRAW_LIST_COUNT; i++) {
        pool->draw_lists[i] = nullptr;
    }
    if (g_Gui->round.state == GUI_ROUND_PLAYING) {
        // The counts are the last update's.
        const bool may_start =
            pool->holding_count == 0 || pool->unfocused_frames.current > 0;
        EnemyTimeline_Update(side, may_start);
    }
    pool->active_count = 0;
    pool->holding_count = 0;
    pool->target = nullptr;
    pool->first = nullptr;
    pool->attack_count = 0;
    pool->spirit_count = 0;
    if (g_Players[side].effects.focus != nullptr) {
        Timer_Set(&pool->unfocused_frames, 0);
    } else {
        Timer_TickAt(&pool->unfocused_frames, GameTime_GetSpeed());
    }
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &pool->enemies[i];
        if (!enemy->flags.active) {
            continue;
        }
        // An enemy's script may freeze or thaw the sides, which then holds
        // or frees the enemies after it on this frame.
        const uint8_t level = enemy->flags.attack_level;
        if (g_Session->match.frozen[side] && level != 1 && level != 2) {
            if (!enemy->flags.hidden) {
                M_AddToDrawList(pool, enemy);
            }
            continue;
        }
        M_UpdateEnemy(pool, enemy);
    }
    Timer_TickAt(&pool->frames, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static float M_LerpAngle(float a, const float b, const float t)
{
    float diff;
    float wrap;
    if (a < b) {
        diff = b - a;
        wrap = a + M_FULL_TURN - b;
    } else {
        diff = a - b;
        wrap = b + M_FULL_TURN - a;
        a = b;
    }
    if (diff < wrap) {
        return diff * t + a;
    }
    return wrap * t + a;
}

static void M_SetRotation(ANM_VM *const vm, const float angle)
{
    vm->rotation.z = angle;
    vm->rotation_changed = true;
}

// Moves vm to pos plus offset in side's play area, at depth z.
static void M_Place(
    const SIDE_ID side, ANM_VM *const vm, const VEC3 pos, const VEC3 offset,
    const float z)
{
    const VEC3 screen = Playfield_ToScreen(side, Vec3_Add(pos, offset));
    vm->pos = (VEC3) { screen.x, screen.y, z };
}

static void M_DrawExtraSprite(
    ENEMY *const enemy, ANM_VM *const vm, const float angle,
    const ANM_DRAW *const draw)
{
    if (vm->script_index < 0) {
        return;
    }
    if (vm->auto_rotate != 0) {
        M_SetRotation(vm, angle);
    }
    const VEC3 offset = enemy->flags.use_main_sprite_offset
        ? enemy->vm.pos_offset
        : vm->pos_offset;
    M_Place(enemy->side, vm, enemy->move.abs_pos, offset, 0.3f);
    Anm_Draw(vm, draw);
}

static uint8_t M_FadeAlpha(
    const ENEMY *const enemy, const uint32_t color, const int32_t box)
{
    const int32_t alpha = (int32_t)(color >> 24);
    return (uint8_t)(alpha - alpha * box / enemy->trail.count);
}

// Draws copies of the main sprite on every step-th box of the trail, from
// its end, leaving the sprite at the last one drawn.
static void M_DrawTrailCopies(
    ENEMY *const enemy, const VEC2 scale, const uint32_t color, ANM_DRAW draw)
{
    ANM_VM *const vm = &enemy->vm;
    const uint8_t flags = enemy->trail.flags;
    for (int32_t i = enemy->trail.count - 1; i > 0; i -= enemy->trail.step) {
        const ENEMY_TRAIL_BOX *const box = &enemy->trail.boxes[i];
        if (box->pos.x < M_TRAIL_GONE) {
            continue;
        }
        if (enemy->flags.rotate_sprite) {
            M_SetRotation(vm, box->angle);
        }
        if ((flags & ENEMY_TRAIL_NARROW) != 0) {
            vm->scale_x = scale.x - (float)i * scale.x / enemy->trail.count;
        }
        if ((flags & ENEMY_TRAIL_FADE) != 0) {
            vm->color = (vm->color & 0xffffffu)
                | (uint32_t)M_FadeAlpha(enemy, color, i) << 24;
        }
        draw.part = (uint32_t)i;
        M_Place(enemy->side, vm, box->pos, vm->pos_offset, 0.3f);
        Anm_Draw(vm, &draw);
    }
}

// Writes the pair of strip vertices of trail box index across the trail
// at angle, half the sprite's height (by scale_y) to each side.
static void M_WriteStripPair(
    const ENEMY *const enemy, ANM_STRIP_VERTEX *const out, const int32_t index,
    const float angle, const float scale_y, const uint32_t color, const float u)
{
    const ANM_VM *const vm = &enemy->vm;
    const ANM_SPRITE *const sprite = vm->sprite_data;
    const float sine = X87_Sin(angle);
    const float cosine = X87_Cos(angle);
    float width = 0.0f;
    float height = scale_y * sprite->height / 2.0f;
    if ((enemy->trail.flags & ENEMY_TRAIL_NARROW) != 0) {
        const float narrow = 1.0f - (float)index / enemy->trail.count;
        width *= narrow;
        height *= narrow;
    }
    uint32_t pair_color = vm->color;
    if ((enemy->trail.flags & ENEMY_TRAIL_FADE) != 0) {
        pair_color = (pair_color & 0xffffffu)
            | (uint32_t)M_FadeAlpha(enemy, color, index) << 24;
    }
    const VEC3 pos = enemy->trail.boxes[index].pos;
    // The original places the strip at a fixed corner of 32, 16.
    out[0] = (ANM_STRIP_VERTEX) {
        {
            cosine * width - sine * height + pos.x + 32.0f,
            sine * width + cosine * height + pos.y + 16.0f,
            pos.z,
        },
        pair_color,
        { u, sprite->v0 + vm->uv_scroll_y },
    };
    out[1] = (ANM_STRIP_VERTEX) {
        {
            cosine * width + sine * height + pos.x + 32.0f,
            sine * width - cosine * height + pos.y + 16.0f,
            pos.z,
        },
        pair_color,
        { u, sprite->v1 + vm->uv_scroll_y },
    };
}

// Draws the trail as one strip through every step-th box up to the first
// box off the trail.
static void M_DrawTrailStrip(
    ENEMY *const enemy, const VEC2 scale, const uint32_t color, ANM_DRAW draw)
{
    const int32_t count = enemy->trail.count;
    const int32_t step = enemy->trail.step;
    const ENEMY_TRAIL_BOX *const boxes = enemy->trail.boxes;
    int32_t vertices = 0;
    for (int32_t i = 0; i < count; i += step) {
        if (boxes[i].pos.x < M_TRAIL_GONE) {
            break;
        }
        vertices += 2;
    }
    if (vertices <= 2) {
        return;
    }
    const ANM_SPRITE *const sprite = enemy->vm.sprite_data;
    const float u_step = (sprite->u1 - sprite->u0) / ((vertices + 1) / 2 - 1);
    float u = sprite->u1 + enemy->vm.uv_scroll_x;
    ANM_STRIP_VERTEX strip[ENEMY_TRAIL_COUNT * 2];
    ANM_STRIP_VERTEX *out = strip;
    float last_angle = 0.0f;
    for (int32_t i = 0; i < count; i += step, u -= u_step) {
        if (boxes[i].pos.x < M_TRAIL_GONE) {
            break;
        }
        const float angle = i == 0
            ? boxes[0].angle
            : M_LerpAngle(boxes[i - 1].angle, boxes[i].angle, 0.5f);
        if ((enemy->trail.flags & ENEMY_TRAIL_NARROW) != 0 && i > 0
            && i + step < count) {
            // Compares with the box at step, not the one after this box.
            const float next =
                M_LerpAngle(boxes[i + step - 1].angle, boxes[step].angle, 0.5f);
            if (fabsf(last_angle - angle) < M_STRIP_ANGLE_EPSILON
                && fabsf(angle - next) < M_STRIP_ANGLE_EPSILON) {
                vertices -= 2;
                continue;
            }
        }
        last_angle = angle;
        M_WriteStripPair(enemy, out, i, angle, scale.y, color, u);
        out += 2;
    }
    if (vertices > 2) {
        draw.part = 1;
        Anm_DrawStrip(&enemy->vm, strip, vertices, &draw);
    }
}

static void M_DrawTrail(ENEMY *const enemy, const ANM_DRAW *const draw)
{
    ANM_VM *const vm = &enemy->vm;
    const VEC2 scale = { vm->scale_x, vm->scale_y };
    const uint32_t color = vm->color;
    ASSERT(enemy->trail.step > 0);
    if ((enemy->trail.flags & ENEMY_TRAIL_STRIP) == 0) {
        M_DrawTrailCopies(enemy, scale, color, *draw);
    } else {
        M_DrawTrailStrip(enemy, scale, color, *draw);
    }
    vm->scale_x = scale.x;
    vm->scale_y = scale.y;
    vm->color = color;
}

// Draws the sprites of enemy: vms[0], the trail, the main sprite at the
// last place the trail left it, and vms[1].
static void M_DrawEnemy(ENEMY *const enemy, const ANM_DRAW *const draw)
{
    M_DrawExtraSprite(enemy, &enemy->vms[0], enemy->move.angle, draw);
    ANM_VM *const vm = &enemy->vm;
    if (enemy->flags.rotate_sprite) {
        M_SetRotation(vm, enemy->move.angle);
    }
    M_Place(enemy->side, vm, enemy->move.abs_pos, vm->pos_offset, 0.25f);
    if (enemy->trail.flags != 0) {
        M_DrawTrail(enemy, draw);
    }
    if ((enemy->trail.flags & ENEMY_TRAIL_HIDE_HEAD) == 0
        && !enemy->flags.hidden_by_bomb) {
        Anm_Draw(vm, draw);
    }
    M_DrawExtraSprite(enemy, &enemy->vms[1], -enemy->move.angle, draw);
}

static void M_DrawLists(const SIDE_ID side, const int32_t first)
{
    ANM_DRAW draw = Playfield_GetDraw(side);
    for (int32_t i = first; i < first + 2; i++) {
        for (ENEMY *enemy = m_Pools[side].draw_lists[i]; enemy != nullptr;
             enemy = enemy->next_drawn) {
            M_DrawEnemy(enemy, &draw);
        }
    }
}

static CHAIN_STATUS M_DrawLow(void *const arg)
{
    const M_ELEMS *const elems = arg;
    M_DrawLists(elems->side, ENEMY_DRAW_LOW);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawHigh(void *const arg)
{
    const M_ELEMS *const elems = arg;
    M_DrawLists(elems->side, ENEMY_DRAW_HIGH);
    return CHAIN_CONTINUE;
}

// Returns the enemy ANM of the match's stage.
static const char *M_GetAnmPath(void)
{
    switch (g_Session->match.stage) {
    case 0:
    case 3:
    case 7:
        return "enemy1.anm";
    case 12:
    case 15:
        return "enemy13.anm";
    default:
        return "enemy.anm";
    }
}

static RESULT M_Added(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    const bool loads = !m_AnmLoaded;
    if (loads) {
        MUST(Anm_Load(ANM_SLOT_ENEMY, M_GetAnmPath(), ENEMY_FIRST_SCRIPT));
        m_AnmLoaded = true;
    }
    RESULT result = EnemyEcl_Load(side);
    if (IS_OK(result)) {
        result = EnemyTimeline_Load(side);
        if (!IS_OK(result)) {
            EnemyEcl_Free(side);
        }
    }
    if (!IS_OK(result) && loads) {
        Anm_Free(ANM_SLOT_ENEMY);
        m_AnmLoaded = false;
    }
    MUST(result);
    const bool cirno = g_Session->run.characters[side] == CHARACTER_CIRNO;
    m_Pools[side].burst_frames = cirno ? 200 : 160;
    return OK;
}

static void M_Deleted(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        Enemy_FreeThreads(&m_Pools[side].enemies[i]);
    }
    if (m_AnmLoaded) {
        Anm_Free(ANM_SLOT_ENEMY);
        m_AnmLoaded = false;
    }
    EnemyEcl_Free(side);
    EnemyTimeline_Free(side);
}

RESULT EnemyPool_Register(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    M_ResetPool(side);
    M_ELEMS *const elems = &m_Elems[side];
    elems->side = side;
    Chain_InitElem(&elems->calc, M_Update, elems);
    elems->calc.added = M_Added;
    elems->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&elems->calc, (int16_t)(M_CALC_PRIORITY + side)));
    Chain_InitElem(&elems->draw_low, M_DrawLow, elems);
    MUST(
        Chain_AddDraw(&elems->draw_low, (int16_t)(M_DRAW_PRIORITY_LOW + side)));
    Chain_InitElem(&elems->draw_high, M_DrawHigh, elems);
    return Chain_AddDraw(
        &elems->draw_high, (int16_t)(M_DRAW_PRIORITY_HIGH + side));
}

void EnemyPool_Remove(const SIDE_ID side)
{
    M_ELEMS *const elems = &m_Elems[side];
    Chain_Remove(&elems->calc);
    Chain_Remove(&elems->draw_low);
    Chain_Remove(&elems->draw_high);
}

void EnemyPool_Reset(const SIDE_ID side)
{
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Pools[side].enemies[i];
        Enemy_FreeThreads(enemy);
        enemy->flags.active = false;
    }
    EnemyTimeline_Reset(side);
}

// Takes the first free slot of side from the template, or the spare.
static ENEMY *M_TakeSlot(const SIDE_ID side, int32_t *const index)
{
    ENEMY_POOL *const pool = &m_Pools[side];
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &pool->enemies[i];
        if (enemy->flags.active) {
            continue;
        }
        *enemy = m_Templates[side];
        enemy->index = i;
        *index = i;
        return enemy;
    }
    *index = ENEMY_COUNT;
    return &pool->enemies[ENEMY_COUNT];
}

// Runs the first frame of a spawned enemy and finishes it. Returns false
// when its script ended.
static bool M_FinishSpawn(
    ENEMY *const enemy, const int32_t item, const int32_t score)
{
    if (!M_RunScript(enemy)) {
        enemy->flags.active = false;
        return false;
    }
    enemy->color = enemy->vm.color;
    enemy->death.item = (int8_t)item;
    if (score >= 0) {
        enemy->score = score;
    }
    enemy->callbacks.phase_life = enemy->life;
    enemy->max_life = enemy->life;
    return true;
}

ENEMY *EnemyPool_Spawn(
    const SIDE_ID side, const ECL_FILE file, const int32_t sub, const VEC3 pos,
    const int32_t life, const int32_t item, const int32_t score,
    const bool mirrored)
{
    int32_t index = 0;
    ENEMY *const enemy = M_TakeSlot(side, &index);
    if (index < ENEMY_COUNT) {
        enemy->flags.mirrored = mirrored;
        if (life >= 0) {
            enemy->life = life;
        }
        enemy->move.pos = pos;
        if (mirrored) {
            enemy->move.pos.x = -enemy->move.pos.x;
        }
        EnemyEcl_StartSub(&enemy->script.state, file, (int16_t)sub);
        if (!M_FinishSpawn(enemy, item, score)) {
            index = ENEMY_COUNT;
        }
    }
    m_Pools[side].spawn_failed = index == ENEMY_COUNT;
    return enemy;
}

ENEMY *EnemyPool_SpawnWithVars(
    const SIDE_ID side, const ECL_FILE file, const int32_t sub, const VEC3 pos,
    const int32_t life, const int32_t item, const int32_t score,
    const ECL_VARS *const vars)
{
    int32_t index = 0;
    ENEMY *const enemy = M_TakeSlot(side, &index);
    if (index < ENEMY_COUNT) {
        if (life >= 0) {
            enemy->life = life;
        }
        enemy->move.pos = pos;
        EnemyEcl_StartSub(&enemy->script.state, file, (int16_t)sub);
        enemy->script.state.vars = *vars;
        if (!M_FinishSpawn(enemy, item, score)) {
            index = ENEMY_COUNT;
        } else if (life >= 0) {
            enemy->life = life;
            enemy->callbacks.phase_life = life;
            enemy->max_life = life;
        }
    }
    m_Pools[side].spawn_failed = index == ENEMY_COUNT;
    return enemy;
}

void EnemyPool_SpawnItemCarriers(const int32_t item)
{
    const VEC3 pos = { 0.0f, -32.0f, 0.0f };
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        ENEMY *const enemy = EnemyPool_Spawn(
            side, ECL_FILE_ENEMY, M_CARRIER_SUB, pos, M_CARRIER_LIFE, -2,
            M_CARRIER_SCORE, false);
        enemy->death.item = item;
        enemy->flags.item_carrier = true;
    }
}

void EnemyPool_SpawnSpirit(
    const SIDE_ID side, const int32_t sub, const int32_t level, const VEC3 pos,
    const float acceleration)
{
    if (g_Gui->round.decided
        || m_Pools[side].spirit_count >= M_SPIRIT_LAND_MAX) {
        return;
    }
    ENEMY *const enemy = EnemyPool_Spawn(
        side, ECL_FILE_ENEMY, sub, pos, M_SPIRIT_LIFE, -2, M_SPIRIT_SCORE,
        false);
    enemy->flags.spirit = (uint8_t)level;
    enemy->move.acceleration += acceleration;
    const bool mystia = g_Session->run.characters[side] == CHARACTER_MYSTIA;
    if (Random_U32InRange(mystia ? 4 : 5) != 0) {
        enemy->move.angle =
            Random_F32SignedInRange(0.015707964f) + MATH_HALF_PI;
        return;
    }
    enemy->move.angle = Player_GetAngleFrom(side, enemy->move.abs_pos)
        + Random_F32SignedInRange(MATH_PI_RATIO(1, 8));
}

void EnemyPool_SetBoss(
    const SIDE_ID side, const int32_t index, ENEMY *const enemy)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    m_Pools[side].bosses[index] = enemy;
}

void EnemyPool_InterruptBoss(
    const SIDE_ID side, const int32_t index, const int16_t interrupt)
{
    ENEMY *const boss = m_Pools[side].bosses[index];
    ASSERT(boss != nullptr);
    boss->script.pending_interrupt = interrupt;
}

ENEMY *EnemyPool_FindAttack(const SIDE_ID side, const int32_t level)
{
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Pools[side].enemies[i];
        if (enemy->flags.attack_level == level && enemy->flags.active) {
            return enemy;
        }
    }
    return nullptr;
}

void Enemy_ClampPos(ENEMY *const enemy)
{
    if (!enemy->flags.clamp_pos) {
        return;
    }
    VEC3 *const pos = &enemy->move.pos;
    if (pos->x < enemy->move.bounds_min.x) {
        pos->x = enemy->move.bounds_min.x;
    } else if (pos->x > enemy->move.bounds_max.x) {
        pos->x = enemy->move.bounds_max.x;
    }
    if (pos->y < enemy->move.bounds_min.y) {
        pos->y = enemy->move.bounds_min.y;
    } else if (pos->y > enemy->move.bounds_max.y) {
        pos->y = enemy->move.bounds_max.y;
    }
}

void Enemy_FadeOutOrbits(ENEMY *const enemy)
{
    // effect_pool: each orbit effect fades out as the pool lets it go.
    for (int32_t i = 0; i < enemy->orbits.count; i++) {
        enemy->orbits.effects[i] = nullptr;
    }
    enemy->orbits.count = 0;
}

void Enemy_FreeThreads(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ECL_THREAD_COUNT; i++) {
        Mem_Free(enemy->script.threads[i]);
        enemy->script.threads[i] = nullptr;
    }
}

void Enemy_Despawn(ENEMY *const enemy)
{
    if (enemy->flags.death == ENEMY_DEATH_REMOVE) {
        enemy->flags.active = false;
    }
    if (enemy->flags.boss && enemy->boss_index < ENEMY_BOSS_COUNT) {
        m_Pools[enemy->side].bosses[enemy->boss_index] = nullptr;
        enemy->flags.boss = false;
    }
    if (enemy->orbits.count != 0) {
        Enemy_FadeOutOrbits(enemy);
    }
    M_ClearCallbacks(enemy);
    Enemy_FreeThreads(enemy);
}

// Pops a bonus at pos and returns it; the next one grows by 30 up to
// max_bonus.
static int32_t M_PopBonus(
    const SIDE_ID side, const VEC3 pos, int32_t *const bonus,
    const int32_t max_bonus)
{
    const int32_t value = *bonus;
    Ascii_AddPopup(
        side, pos, value, value >= max_bonus ? M_YELLOW : COLOR_WHITE);
    *bonus = MIN(value + M_CLEAR_BONUS_STEP, max_bonus);
    return value;
}

int32_t EnemyPool_ClearForBonus(
    const SIDE_ID side, const int32_t max_bonus, const int32_t start)
{
    int32_t total = start;
    int32_t bonus = M_CLEAR_BONUS_START;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Pools[side].enemies[i];
        if (!enemy->flags.active || enemy->flags.boss || enemy->flags.undying) {
            continue;
        }
        enemy->life = 0;
        if (enemy->flags.grazeable) {
            M_UpdateAbsPos(enemy);
            total += M_PopBonus(side, enemy->move.abs_pos, &bonus, max_bonus);
            if (enemy->trail.flags != 0) {
                for (int32_t j = 0; j < enemy->trail.count;
                     j += M_CONTACT_STEP) {
                    const VEC3 pos = enemy->trail.boxes[j].pos;
                    total += M_PopBonus(side, pos, &bonus, max_bonus);
                }
            }
        }
        if (enemy->script.death_sub >= 0) {
            EnemyEcl_StartSub(
                &enemy->script.state, ECL_FILE_ENEMY, enemy->script.death_sub);
            enemy->script.death_sub = -1;
        }
    }
    return total;
}
