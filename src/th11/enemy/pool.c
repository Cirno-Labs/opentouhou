#include "th11/enemy/pool.h"

#include "th11/angle.h"
#include "th11/bomb.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/host.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/item_pool.h"
#include "th11/player/character.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <string.h>

#define M_CALC_PRIORITY 18
#define M_DRAW_PRIORITY 20

// Names the interrupt that ends a looping ANM script.
#define M_ANM_INTERRUPT_END 1

// Names the spells that cut the damage to a fifth while the player is
// shielded.
#define M_CARD_DAMPED_FIRST 0x9e
#define M_CARD_DAMPED_LAST 0xa1
// Names the spells that guard the boss while a special runs.
#define M_CARD_GUARDED_FIRST 0xa5
#define M_CARD_GUARDED_LAST 0xae
// Names the ring drawn around a guarded boss: a script of the stage's
// third enemy ANM.
#define M_GUARD_SCRIPT 0x15
#define M_GUARD_ANM 2
// Names the sprite slot that holds the guard ring, also its ANM layer.
#define M_GUARD_SPRITE 9
// Sizes the boss's hitbox to the ring while it is guarded.
#define M_GUARD_HIT_SIZE 192.0f
// Gives the boss its hitbox back once the guard ends.
#define M_BOSS_HIT_SIZE 48.0f

// Names the life that a bomb's clear takes from an enemy.
#define M_CLEAR_DAMAGE 99999
// Names how far past a cleared enemy's position the clear circle reaches.
#define M_CLEAR_REACH 16.0
// Names the margin that an enemy may be past the play area's edge and
// still count as inside it for a clear.
#define M_CLEAR_AREA_MARGIN 2.0
// Names the speed of the item that a cleared enemy drops.
#define M_CLEAR_ITEM_SPEED 0.6f
// Names the color of the item that a cleared enemy drops.
#define M_CLEAR_ITEM_COLOR COLOR_WHITE
// Names the heading of the item that a cleared enemy drops: up.
#define M_CLEAR_ITEM_ANGLE (-MATH_HALF_PI)
// Names the pool variable that counts the deaths (ECL_VAR_G0).
#define M_DEATH_COUNT_VAR 0
// Names the pool variable that counts the bombs (ECL_VAR_G1).
#define M_BOMB_COUNT_VAR 1
// Names the pool variable that lets a boss attack drop its reward
// (ECL_VAR_G2).
#define M_REWARD_VAR 2

// Keeps an enemy from EnemyPool_KillAll unless it is ENEMY_FLAG_SWEPT.
#define M_KILL_PROTECTED                                                       \
    (ENEMY_FLAG_INTANGIBLE | ENEMY_FLAG_NO_DEATH | ENEMY_FLAG_MARKED           \
     | ENEMY_FLAG_SPARED | ENEMY_FLAG_BOSS)
// Keeps the player's homing shots from tracking an enemy.
#define M_UNTRACKED                                                            \
    (ENEMY_FLAG_NO_HIT | ENEMY_FLAG_INTANGIBLE | ENEMY_FLAG_UNSCROLLED         \
     | ENEMY_FLAG_UNTARGETED)

// Steps abs's pairs before rel's, each heading before its orbit. The
// ellipse pairs never step.
static const int32_t m_MotionOrder[] = {
    ENEMY_PAIR_ABS_HEADING,
    ENEMY_PAIR_ABS_ORBIT,
    ENEMY_PAIR_REL_HEADING,
    ENEMY_PAIR_REL_ORBIT,
};

static const int32_t m_GrazeGauge[] = { 800, 500, 500, 500, 500 };
static ENEMY_POOL m_Pool;
const ENEMY_POOL *const g_EnemyPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static int32_t M_Subtract(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left - (uint32_t)right);
}

void Enemy_Damage(ENEMY *const enemy, const int32_t damage)
{
    if (enemy->scaled_damage) {
        enemy->scaled_life = M_Subtract(enemy->scaled_life, damage);
        const int32_t baseline = (int32_t)((uint32_t)enemy->life_baseline * 7);
        enemy->life =
            (int32_t)((uint32_t)(M_Subtract(enemy->scaled_life, baseline) / 7)
                      + (uint32_t)enemy->life_baseline);
    } else {
        enemy->life = M_Subtract(enemy->life, damage);
    }
}

static void M_Effect(const ENEMY *const enemy)
{
    if (enemy->death_script >= 0) {
        Anm_SpawnAt(
            ANM_SPAWN_PRIMARY_BACK, EnemyEcl_GetAnmSlot(enemy->death_file),
            enemy->death_script, 3, Playfield_ToScreen(enemy->final.pos));
    }
}

static void M_Unlink(ENEMY *const enemy)
{
    if (enemy->previous != nullptr) {
        enemy->previous->next = enemy->next;
        enemy->previous->target.next =
            enemy->next != nullptr ? &enemy->next->target : nullptr;
    } else {
        m_Pool.first = enemy->next;
    }
    if (enemy->next != nullptr) {
        enemy->next->previous = enemy->previous;
    } else {
        m_Pool.last = enemy->previous;
    }
    m_Pool.count = M_Subtract(m_Pool.count, 1);
}

static void M_Free(ENEMY *const enemy)
{
    M_Unlink(enemy);
    if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
        ASSERT(enemy->boss_index >= 0 && enemy->boss_index < ENEMY_BOSS_COUNT);
        m_Pool.bosses[enemy->boss_index] = nullptr;
    }
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        Anm_Remove(&enemy->sprites[i]);
    }
    Player_DropTarget(Player_GetShots(), &enemy->target);
    EnemyEcl_DestroyScript(&enemy->script);
    EnemyRipple_Destroy(&enemy->ripple);
    Mem_Free(enemy);
}

static void M_Steer(ENEMY_MOTION *const motion)
{
    if ((motion->flags & ENEMY_MOTION_ORBIT) == 0) {
        X87_SinCosScale(
            motion->angle, motion->speed, &motion->velocity.x,
            &motion->velocity.y);
        motion->velocity.z = 0.0f;
    } else {
        motion->radius = motion->radius_step + motion->radius;
        motion->angle = Angle_Normalize(motion->speed + motion->angle);
    }
}

static VEC2 M_StepPair(ENEMY_PAIR *const pair, const float speed)
{
    if (pair->end_time > 0) {
        FrameTimer_Tick(&pair->timer, speed);
        if (pair->timer.current >= pair->end_time) {
            FrameTimer_Set(&pair->timer, pair->end_time);
            pair->end_time = 0;
            return pair->mode == ANM_EASE_ADD ? pair->start : pair->goal;
        }
    }
    if (pair->mode == ANM_EASE_ADD) {
        pair->start.x = pair->start.x + pair->goal.x;
        pair->start.y = pair->start.y + pair->goal.y;
        return pair->start;
    }
    if (pair->mode == ANM_EASE_ACCELERATE) {
        pair->start.x = pair->start.x + pair->velocity.x;
        pair->start.y = pair->start.y + pair->velocity.y;
        pair->velocity.x = pair->velocity.x + pair->goal.x;
        pair->velocity.y = pair->velocity.y + pair->goal.y;
        return pair->start;
    }
    if (pair->mode == ANM_EASE_HERMITE) {
        const float progress = pair->timer.elapsed / (float)pair->end_time;
        const double t = progress;
        const float a = (float)((t - 1.0) * (t - 1.0) * (t + t + 1.0));
        const float b = (float)((3.0 - (t + t)) * (t * t));
        const float c = (float)((1.0 - t) * (1.0 - t) * t);
        const float d = (float)((t - 1.0) * t * t);
        return (VEC2) {
            pair->start.x * a + pair->goal.x * b + pair->control.x * c
                + pair->velocity.x * d,
            pair->start.y * a + pair->goal.y * b + pair->control.y * c
                + pair->velocity.y * d,
        };
    }
    const float factor =
        Anm_Ease(pair->mode, pair->timer.elapsed, (float)pair->end_time);
    return (VEC2) {
        (pair->goal.x - pair->start.x) * factor + pair->start.x,
        (pair->goal.y - pair->start.y) * factor + pair->start.y,
    };
}

static VEC3 M_StepPath(ANM_INTERP_FLOAT *const path, const float speed)
{
    VEC3 result = {};
    if (path->mode == ANM_EASE_ADD || path->mode == ANM_EASE_HERMITE
        || path->mode == ANM_EASE_ACCELERATE) {
        Anm_StepInterp(path, 3, &result.x, speed);
        return result;
    }
    if (path->end_time > 0) {
        FrameTimer_Tick(&path->timer, speed);
        if (path->timer.current >= path->end_time) {
            FrameTimer_Set(&path->timer, path->end_time);
            path->end_time = 0;
            memcpy(&result.x, path->goal, sizeof(result));
            return result;
        }
    }
    const float factor =
        Anm_Ease(path->mode, path->timer.elapsed, (float)path->end_time);
    result.x = (path->goal[0] - path->start[0]) * factor + path->start[0];
    result.y = (path->goal[1] - path->start[1]) * factor + path->start[1];
    result.z = (path->goal[2] - path->start[2]) * factor + path->start[2];
    return result;
}

static void M_Compose(ENEMY_MOTION *const motion)
{
    if ((motion->flags & ENEMY_MOTION_ORBIT) == 0) {
        motion->pos.x = motion->velocity.x + motion->pos.x;
        motion->pos.y = motion->velocity.y + motion->pos.y;
        motion->pos.z = motion->velocity.z + motion->pos.z;
    }
    Enemy_PlaceMotion(motion);
}

static void M_Move(ENEMY *const enemy, const float speed)
{
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_MotionOrder); i++) {
        const int32_t index = m_MotionOrder[i];
        ENEMY_PAIR *const pair = &enemy->pairs[index];
        if (pair->end_time == 0) {
            continue;
        }
        ENEMY_MOTION *const motion =
            (index & 1) == 0 ? &enemy->abs : &enemy->rel;
        const VEC2 value = M_StepPair(pair, speed);
        if (index < ENEMY_PAIR_ABS_ORBIT) {
            if ((motion->flags & ENEMY_MOTION_ORBIT) == 0) {
                motion->angle = Angle_Normalize(value.x);
            }
            motion->speed = value.y;
        } else {
            motion->radius = value.x;
            motion->radius_step = value.y;
        }
    }
    if (enemy->abs_path.end_time != 0) {
        const VEC3 pos = M_StepPath(&enemy->abs_path, speed);
        enemy->abs.velocity = Vec3_Sub(pos, enemy->abs.pos);
    } else {
        M_Steer(&enemy->abs);
    }
    if (enemy->rel_path.end_time != 0) {
        const VEC3 pos = M_StepPath(&enemy->rel_path, speed);
        enemy->rel.velocity = Vec3_Sub(pos, enemy->rel.pos);
    } else {
        M_Steer(&enemy->rel);
    }
    M_Compose(&enemy->abs);
    if ((enemy->flags & ENEMY_FLAG_UNSCROLLED) != 0) {
        const VEC3 offset =
            Render_GetCamera(RENDER_STAGE_PLAY_AREA)->scroll_step;
        enemy->rel.pos.x = enemy->rel.pos.x + offset.x;
        enemy->rel.pos.y = enemy->rel.pos.y + offset.y;
        enemy->rel.pos.z = offset.z + enemy->rel.pos.z;
    }
    M_Compose(&enemy->rel);
    Enemy_UpdatePosition(enemy);
}

static int32_t M_Transition(ENEMY *const enemy)
{
    enemy->life_to_interrupt = enemy->life;
    enemy->life_baseline = 0;
    for (int32_t i = 0; i < ENEMY_INTERRUPT_COUNT; i++) {
        ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[i];
        if (interrupt->life < 0) {
            continue;
        }
        enemy->life_to_interrupt = M_Subtract(enemy->life, interrupt->life);
        enemy->life_baseline = interrupt->life;
        if (enemy->life <= interrupt->life) {
            enemy->life = interrupt->life;
            interrupt->life = -1;
            FrameTimer_Reset(&enemy->timer);
            enemy->flags &= ~(uint32_t)ENEMY_FLAG_TIMED_OUT;
            return interrupt->life_sub;
        }
        break;
    }
    for (int32_t i = 0; i < ENEMY_INTERRUPT_COUNT; i++) {
        ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[i];
        if (interrupt->life < 0 || interrupt->time <= 0) {
            continue;
        }
        const int32_t remaining =
            M_Subtract(interrupt->time, enemy->timer.current);
        const int32_t seconds = remaining / 60;
        Gui_ShowBossSeconds(
            seconds > 99 ? 99 : seconds,
            seconds > 99 ? 99 : (remaining % 60) * 100 / 60);
        if (enemy->timer.current < interrupt->time) {
            return -1;
        }
        enemy->life = interrupt->life;
        interrupt->life = -1;
        FrameTimer_Reset(&enemy->timer);
        enemy->flags |= ENEMY_FLAG_TIMED_OUT;
        if (!g_SpellCard->bonus_frozen) {
            SpellCard_TimeOut();
            enemy->pool->int_vars[M_REWARD_VAR] = 0;
        }
        return interrupt->time_sub;
    }
    return -1;
}

static bool M_Interrupt(ENEMY *const enemy)
{
    const int32_t sub = M_Transition(enemy);
    if (sub == -1) {
        return false;
    }
    FrameTimer_Set(&enemy->timer, 0);
    EnemyEcl_FreeChildren(&enemy->script);
    enemy->script.active = &enemy->script.root;
    enemy->script.root.flag = false;
    enemy->script.root.id = -1;
    enemy->script.root.state = 0;
    EnemyEcl_Restart(&enemy->script, sub);
    return true;
}

static bool M_Protected(void)
{
    return g_SpellCard->active && g_SpellCard->card >= M_CARD_GUARDED_FIRST
        && g_SpellCard->card <= M_CARD_GUARDED_LAST && g_Bomb->running
        && (g_Player->flags & PLAYER_FLAG_ARMED) == 0;
}

static void M_Protection(ENEMY *const enemy)
{
    if ((enemy->flags & ENEMY_FLAG_BOSS) == 0
        || (enemy->flags & ENEMY_FLAG_INTANGIBLE) != 0) {
        return;
    }
    ANM_ID *const ring = &enemy->sprites[M_GUARD_SPRITE];
    if (M_Protected()) {
        if (Anm_Find(*ring) == nullptr) {
            const int32_t slot = EnemyEcl_GetAnmSlot(M_GUARD_ANM);
            *ring = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, slot, M_GUARD_SCRIPT, M_GUARD_SPRITE);
        }
        ANM_VM *const vm = Anm_Find(*ring);
        if (vm != nullptr) {
            Anm_PlaceAt(vm, Playfield_ToScreen(enemy->final.pos));
        }
        enemy->hit_size.x = M_GUARD_HIT_SIZE;
        enemy->hit_size.y = M_GUARD_HIT_SIZE;
    } else if (Anm_Find(*ring) != nullptr) {
        Anm_Interrupt(*ring, M_ANM_INTERRUPT_END);
        *ring = 0;
        enemy->hit_size.x = M_BOSS_HIT_SIZE;
        enemy->hit_size.y = M_BOSS_HIT_SIZE;
    }
}

int32_t Enemy_SampleDamage(const VEC3 pos, const VEC2 size)
{
    const VEC3 box = { size.x, size.y, 0.0f };
    // The shots deal damage only on a frame on which the player's timer
    // moves.
    const bool frame_changed =
        g_Player->state_timer.current != g_Player->state_timer.previous;
    int32_t special = 0;
    if (frame_changed && g_Bomb->running) {
        special = Bomb_CalcDamage(pos, box);
    }
    return Player_CalcShotDamage(
        Player_GetShots(), pos, box, frame_changed, g_Bomb->running, special);
}

static bool M_TakeDamage(ENEMY *const enemy)
{
    int32_t damage = enemy->damage_hook != nullptr
        ? enemy->damage_hook(enemy)
        : Enemy_SampleDamage(enemy->final.pos, enemy->hit_size);
    if (g_Player->mode == PLAYER_MODE_DYING
        || g_Player->mode == PLAYER_MODE_RESPAWNING) {
        damage /= 5;
    }
    const bool active = g_SpellCard->active;
    const bool shielded = g_Bomb->running
        || g_Player->invulnerable_timer.current != 0
        || (g_Player->flags & PLAYER_FLAG_SPARED) != 0;
    if (active && g_SpellCard->card >= M_CARD_DAMPED_FIRST
        && g_SpellCard->card <= M_CARD_DAMPED_LAST && shielded
        && (g_Player->flags & PLAYER_FLAG_ARMED) == 0) {
        damage /= 5;
    }
    if (active && M_Protected()) {
        damage = 0;
    }
    if (damage == 0) {
        return true;
    }
    if (g_SpellCard->active && g_SpellCard->bomb_pending) {
        damage /= 7;
    }
    if ((enemy->flags & ENEMY_FLAG_INVINCIBLE) == 0
        && enemy->invulnerable_timer.current <= 0) {
        Enemy_Damage(enemy, damage);
    }
    if (M_Interrupt(enemy)
        && EnemyEcl_RunScript(&enemy->script, GameTime_GetSpeed())
            == ECL_RUN_DELETE) {
        return false;
    }
    if (enemy->life <= 0 && (enemy->flags & ENEMY_FLAG_NO_DEATH) == 0) {
        Session_AddPoints(enemy->score);
        if (enemy->death_sound >= 0) {
            Sound_PlayEffectAt(enemy->death_sound, enemy->final.pos.x);
        }
        M_Effect(enemy);
        Enemy_DropItems(enemy);
        return false;
    }
    enemy->flags |= ENEMY_FLAG_HIT;
    return true;
}

static void M_Face(ENEMY *const enemy)
{
    const int32_t direction =
        enemy->final.velocity.x<(double)-0.1f ? -1 : enemy->final.velocity.x>(
            double) 0.1f
        ? 1
        : 0;
    if (direction == enemy->facing) {
        return;
    }
    int32_t step = 0;
    switch (enemy->facing) {
    case -1:
        step = direction != 0 ? 2 : 3;
        break;
    case 0:
        step = direction == -1 ? 1 : 2;
        break;
    case 1:
        step = direction != 0 ? 1 : 4;
        break;
    }
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    ASSERT(vm != nullptr);
    const int32_t file = vm->file;
    enemy->facing = direction;
    Anm_Remove(&enemy->sprites[0]);
    enemy->sprites[0] = Anm_Spawn(
        ANM_SPAWN_PRIMARY_BACK, file,
        (int32_t)((uint32_t)enemy->facing_script + (uint32_t)step), 7);
}

static void M_Present(ENEMY *const enemy)
{
    if ((enemy->flags & ENEMY_FLAG_FACES) != 0) {
        M_Face(enemy);
    }
    for (int32_t i = 0; i < ENEMY_FOLLOWING_SPRITE_COUNT; i++) {
        ANM_VM *const vm = Anm_Find(enemy->sprites[i]);
        if (vm == nullptr) {
            if ((enemy->flags & ENEMY_FLAG_UNSCROLLED) == 0) {
                enemy->sprites[i] = 0;
            }
            continue;
        }
        Anm_PlaceAt(
            vm,
            (enemy->flags & ENEMY_FLAG_UNSCROLLED) != 0
                ? enemy->final.pos
                : Playfield_ToScreen(enemy->final.pos));
        if ((enemy->flags & ENEMY_FLAG_UNSCROLLED) == 0 && vm->flag_27) {
            vm->rotation.z = enemy->final.angle;
            vm->rotation_changed = true;
        }
    }
    if ((enemy->flags & M_UNTRACKED) == 0) {
        PLAYER_SHOTS *const shots = Player_GetShots();
        const float player_x = g_Player->movement.pos.x;
        if (shots->tracked == nullptr
            || Math_Abs(shots->tracked->pos->x - player_x)
                < Math_Abs(enemy->final.pos.x - player_x)) {
            Player_TrackTarget(shots, &enemy->target);
        }
    }
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    if (vm == nullptr) {
        enemy->sprites[0] = 0;
        return;
    }
    const bool strong =
        (enemy->flags & (ENEMY_FLAG_STRONG | ENEMY_FLAG_BOSS)) != 0;
    const bool vulnerable = !g_SpellCard->active || !g_SpellCard->bonus_frozen;
    const bool spell = g_SpellCard->active;
    if (enemy->flash_frames != 0) {
        vm->use_color2 = false;
        if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
            Gui_SetBossBlocked(false);
        }
        enemy->flash_frames = M_Subtract(enemy->flash_frames, 1);
    } else if ((enemy->flags & ENEMY_FLAG_HIT) != 0) {
        vm->use_color2 = true;
        vm->color2 = COLOR_ARGB(0xff, 0x00, 0x00, 0xff);
        enemy->flash_frames = 4;
        Sound_PlayEffectAt(
            strong && vulnerable
                    && enemy->life_to_interrupt < (spell ? 200 : 900)
                ? SOUND_EFFECT_DAMAGE_1
                : SOUND_EFFECT_DAMAGE,
            enemy->final.pos.x);
    } else if (enemy->timer.current % 4 == 0) {
        if ((enemy->flags & ENEMY_FLAG_PURPLE_FLASH) != 0) {
            vm->use_color2 = true;
            vm->color2 = COLOR_ARGB(0xff, 0xff, 0x00, 0xff);
        }
        if (strong && vulnerable
            && enemy->life_to_interrupt < (spell ? 100 : 500)) {
            vm->use_color2 = true;
            vm->color2 = COLOR_ARGB(0xff, 0x00, 0x00, 0xff);
        }
    } else {
        vm->use_color2 = false;
    }
}

static void M_Touch(const ENEMY *const enemy)
{
    const int32_t contact = Player_CheckCircle(
        enemy->final.pos, (float)(enemy->contact_size.x * 0.5));
    if ((enemy->flags & ENEMY_FLAG_GRAZE) != 0 && contact == 2
        && enemy->timer.current % 3 == 0) {
        Session_AddGraze();
        Anm_SpawnAt(
            ANM_SPAWN_PRIMARY_BACK, ECL_ANM_SLOT_BULLET, 0x9c, 0x16,
            Playfield_ToScreen(g_Player->movement.pos));
        ASSERT(
            g_Session->run.difficulty >= 0
            && g_Session->run.difficulty < DIFFICULTY_COUNT);
        Session_AddGauge(m_GrazeGauge[g_Session->run.difficulty]);
        Sound_PlayEffectAt(SOUND_EFFECT_GRAZE, g_Player->movement.pos.x);
    }
}

static bool M_Tick(ENEMY *const enemy)
{
    if ((enemy->flags & ENEMY_FLAG_TICKED) != 0) {
        return true;
    }
    enemy->flags |= ENEMY_FLAG_TICKED;
    enemy->prev = enemy->final;
    const float speed = GameTime_GetSpeed();
    M_Move(enemy, speed);
    const double half_width = enemy->visible_size.x * 0.5;
    if (enemy->final.pos.x + half_width < -192.0
        || enemy->final.pos.x - half_width > 192.0) {
        if ((enemy->flags & ENEMY_FLAG_SEEN) != 0
            && (enemy->flags & ENEMY_FLAG_RETAIN_X) == 0) {
            return false;
        }
    } else {
        const double half_height = enemy->visible_size.y * 0.5;
        if (enemy->final.pos.y + half_height < 0.0
            || enemy->final.pos.y - half_height > 448.0) {
            if ((enemy->flags & ENEMY_FLAG_SEEN) != 0
                && (enemy->flags & ENEMY_FLAG_RETAIN_Y) == 0) {
                return false;
            }
        } else {
            enemy->flags |= ENEMY_FLAG_SEEN;
        }
    }
    if ((enemy->flags & ENEMY_FLAG_COVERABLE) != 0) {
        int32_t script = -1;
        if (g_Bomb->running && (enemy->flags & ENEMY_FLAG_COVERED) == 0) {
            script = enemy->covered_script;
            enemy->flags |= ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT;
        } else if (
            !g_Bomb->running && (enemy->flags & ENEMY_FLAG_COVERED) != 0) {
            script = enemy->uncovered_script;
            enemy->flags &= ~(uint32_t)(ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT);
        }
        if (script >= 0) {
            enemy->facing_script = script;
            ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
            if (vm != nullptr) {
                Anm_ChangeScript(vm, vm->file, script);
            }
        }
    }
    if (EnemyEcl_RunScript(&enemy->script, speed) == ECL_RUN_DELETE) {
        return false;
    }
    if (enemy->update_hook != nullptr && enemy->update_hook(enemy)) {
        return false;
    }
    M_Protection(enemy);
    enemy->flags &= ~(uint32_t)ENEMY_FLAG_HIT;
    if ((enemy->flags & (ENEMY_FLAG_NO_HIT | ENEMY_FLAG_INTANGIBLE)) == 0
        && !M_TakeDamage(enemy)) {
        return false;
    }
    M_Interrupt(enemy);
    if ((enemy->flags
         & (ENEMY_FLAG_NO_CONTACT | ENEMY_FLAG_INTANGIBLE
            | ENEMY_FLAG_UNSCROLLED))
            == 0
        && enemy->contact_timer.current <= 0) {
        if (enemy->contact_hook != nullptr) {
            enemy->contact_hook(enemy);
        } else {
            M_Touch(enemy);
        }
    }
    M_Present(enemy);
    EnemyRipple_Update(&enemy->ripple, enemy->final.pos);
    if (enemy->invulnerable_timer.current > 0) {
        FrameTimer_Advance(&enemy->invulnerable_timer, -1.0f, speed);
    }
    if (enemy->contact_timer.current > 0) {
        FrameTimer_Advance(&enemy->contact_timer, -1.0f, speed);
    }
    FrameTimer_Tick(&enemy->timer, speed);
    return true;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr;) {
        ENEMY *const next = enemy->next;
        if ((enemy->flags & ENEMY_FLAG_REMOVED) == 0 && M_Tick(enemy)) {
            enemy->flags &= ~(uint32_t)ENEMY_FLAG_TICKED;
        } else {
            M_Free(enemy);
        }
        enemy = next;
    }
    FrameTimer_Tick(&m_Pool.frames, GameTime_GetSpeed());
    const ENEMY *const boss = m_Pool.bosses[0];
    if (boss != nullptr) {
        Gui_ShowBoss();
        Gui_ShowBossHealth(boss->life, boss->max_life);
        if ((boss->flags & (ENEMY_FLAG_NO_HIT | ENEMY_FLAG_INTANGIBLE)) != 0) {
            Gui_HideBossMarker();
        } else {
            Gui_ShowBossMarker(
                boss->final.pos.x, boss->life_to_interrupt,
                g_SpellCard->active);
        }
    } else {
        Gui_HideBoss();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    return CHAIN_CONTINUE;
}

static void M_Delete(void *const arg)
{
    EnemyPool_Reset();
    Chain_Remove(&m_DrawElem);
    EnemyEcl_Free();
    memset(&m_Pool, 0, sizeof(m_Pool));
}

static void M_Kill(const int32_t group, const bool grouped)
{
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr; enemy = enemy->next) {
        if ((enemy->flags & M_KILL_PROTECTED) != 0
            && (enemy->flags & ENEMY_FLAG_SWEPT) == 0) {
            continue;
        }
        if (grouped && enemy->group != group) {
            continue;
        }
        M_Effect(enemy);
        enemy->flags |= ENEMY_FLAG_REMOVED;
    }
    FrameTimer_Tick(&m_Pool.frames, GameTime_GetSpeed());
}

RESULT EnemyPool_Register(const int32_t stage)
{
    EnemyPool_Remove();
    MUST(EnemyEcl_Load(stage));
    FrameTimer_Reset(&m_Pool.frames);
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    m_CalcElem.disabled = true;
    m_CalcElem.deleted = M_Delete;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        EnemyPool_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        EnemyPool_Remove();
        return result;
    }
    return OK;
}

void EnemyPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void EnemyPool_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void EnemyPool_Reset(void)
{
    for (int32_t i = 0; i < 4; i++) {
        Anm_RemoveFile(ECL_ANM_SLOT_FIRST_LISTED + i);
    }
    while (m_Pool.first != nullptr) {
        M_Free(m_Pool.first);
    }
    m_Pool.spawned = 0;
    m_Pool.bosses[0] = nullptr;
    EnemyPool_SetEnabled(true);
}

void EnemyPool_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    m_Pool.bosses[index] = enemy;
}

ENEMY *EnemyPool_Spawn(const ENEMY_SPAWN *const spawn, const int32_t sub)
{
    ENEMY_POOL *const pool = &m_Pool;
    ENEMY *const enemy = Mem_AllocZ(sizeof(*enemy));
    enemy->pool = pool;
    enemy->host = g_EclEnemyHost;
    enemy->host.context = enemy;
    Result_Ignore(EnemyEcl_CreateScript(
        &enemy->script, sub, (uint8_t)(1u << g_Session->run.difficulty),
        &enemy->host));
    enemy->abs.pos = spawn->pos;
    enemy->life = spawn->life;
    enemy->max_life = spawn->life;
    enemy->score = spawn->score;
    enemy->drops.main = spawn->item;
    enemy->drops.spread = (VEC2) { 32.0f, 32.0f };
    enemy->hit_size = (VEC2) { 24.0f, 24.0f };
    enemy->contact_size = (VEC2) { 24.0f, 24.0f };
    enemy->boss_index = -1;
    enemy->layer_base = 1;
    for (int32_t i = 0; i < ENEMY_SHOOTER_COUNT; i++) {
        enemy->shooters[i].bullet_sound = BULLET_NO_SOUND;
    }
    enemy->target.pos = &enemy->final.pos;
    enemy->target.flags = &enemy->flags;
    if (spawn->mirrored) {
        enemy->flags |= ENEMY_FLAG_MIRRORED;
    }
    if (spawn->unscrolled) {
        enemy->flags |= ENEMY_FLAG_UNSCROLLED;
    }
    if (spawn->life >= 1000) {
        enemy->flags |= ENEMY_FLAG_STRONG;
    }
    memcpy(enemy->int_vars, spawn->int_vars, sizeof(enemy->int_vars));
    memcpy(enemy->float_vars, spawn->float_vars, sizeof(enemy->float_vars));
    for (int32_t i = 0; i < ENEMY_INTERRUPT_COUNT; i++) {
        enemy->interrupts[i].life = -1;
        enemy->interrupts[i].time = -1;
        enemy->interrupts[i].life_sub = -1;
        enemy->interrupts[i].time_sub = -1;
    }
    FrameTimer_Reset(&enemy->timer);
    FrameTimer_Reset(&enemy->invulnerable_timer);
    FrameTimer_Reset(&enemy->contact_timer);
    FrameTimer_Set(&enemy->invulnerable_timer, 2);
    M_Tick(enemy);
    if ((enemy->flags & ENEMY_FLAG_BOSS) != 0) {
        if (enemy->drops.main == 1) {
            enemy->drops.main = 10;
        } else if (enemy->drops.main == 4) {
            enemy->drops.main = 11;
        }
    }
    enemy->death_sound = (pool->spawned & 1) + 2;
    enemy->death_script = 0x51;
    if (enemy->main_file == 1) {
        switch (enemy->main_script) {
        case 5:
        case 0x32:
            enemy->death_script = 0x4e;
            break;
        case 15:
        case 0x34:
            enemy->death_script = 0x57;
            break;
        case 10:
        case 0x33:
            enemy->death_script = 0x54;
            break;
        }
    }
    if (pool->last == nullptr) {
        pool->first = enemy;
    } else {
        pool->last->next = enemy;
        pool->last->target.next = &enemy->target;
        enemy->previous = pool->last;
    }
    pool->last = enemy;
    pool->count = (int32_t)((uint32_t)pool->count + 1u);
    pool->spawned = (int32_t)((uint32_t)pool->spawned + 1u);
    return enemy;
}

const PLAYER_TARGET *EnemyPool_GetTargets(void)
{
    return m_Pool.first != nullptr ? &m_Pool.first->target : nullptr;
}

void EnemyPool_KillAll(void)
{
    M_Kill(0, false);
}

void EnemyPool_KillGroup(const int32_t group)
{
    M_Kill(group, true);
}

// Returns whether enemy is in the play area, where a clear fires back and
// drops an item.
static bool M_InClearArea(const ENEMY *const enemy)
{
    const PLAY_RECT *const area = &g_Playfield->area;
    const double left = area->x;
    const double right = (double)area->x + area->width;
    const double top = area->y;
    const double bottom = (double)area->y + area->height;
    const double x = enemy->final.pos.x;
    const double y = enemy->final.pos.y;
    // Written as a negation so that a NaN position counts as inside.
    return !(
        x + M_CLEAR_AREA_MARGIN <= left || x - M_CLEAR_AREA_MARGIN >= right
        || y + M_CLEAR_AREA_MARGIN <= top || y - M_CLEAR_AREA_MARGIN >= bottom);
}

// Takes the clear's life from enemy and returns whether it is in the play
// area afterwards.
static bool M_TakeClearLife(ENEMY *const enemy)
{
    Enemy_Damage(enemy, M_CLEAR_DAMAGE);
    return M_InClearArea(enemy);
}

// Returns whether enemy is within the clear's radius of pos, reach
// included. A NaN distance counts as outside.
static bool M_InCircle(
    const ENEMY *const enemy, const VEC3 pos, const float radius)
{
    const float dx = enemy->final.pos.x - pos.x;
    const float dy = enemy->final.pos.y - pos.y;
    const float reach = (float)(radius + M_CLEAR_REACH);
    return dx * dx + dy * dy <= reach * reach;
}

// Returns whether enemy is above pos and within half_width of it across.
static bool M_InBand(
    const ENEMY *const enemy, const VEC3 pos, const float half_width)
{
    const VEC3 at = enemy->final.pos;
    return at.x >= pos.x - half_width && at.x <= pos.x + half_width
        && at.y < pos.y;
}

static void M_DropClearItem(const ENEMY *const enemy)
{
    ItemPool_Spawn(
        enemy->final.pos, ITEM_CANCEL, M_CLEAR_ITEM_COLOR, M_CLEAR_ITEM_ANGLE,
        M_CLEAR_ITEM_SPEED);
}

void EnemyPool_ClearCircle(const VEC3 pos, const float radius, const bool items)
{
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr; enemy = enemy->next) {
        if ((enemy->flags & ENEMY_FLAG_CANCELLABLE) == 0
            || !M_InCircle(enemy, pos, radius)) {
            continue;
        }
        if (M_TakeClearLife(enemy) && items) {
            M_DropClearItem(enemy);
        }
    }
}

void EnemyPool_ClearCircleWithRetaliation(
    const VEC3 pos, const float radius, const bool items)
{
    PLAYER_SHOTS *const shots = Player_GetShots();
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr; enemy = enemy->next) {
        if ((enemy->flags & ENEMY_FLAG_CANCELLABLE) == 0
            || !M_InCircle(enemy, pos, radius) || !M_TakeClearLife(enemy)) {
            continue;
        }
        const float angle =
            Angle_Normalize((float)(enemy->final.angle + (double)MATH_PI));
        Player_FireRetaliationShot(shots, enemy->final.pos, angle);
        if (items) {
            M_DropClearItem(enemy);
        }
    }
}

void EnemyPool_ClearBand(
    const VEC3 pos, const float half_width, const bool items)
{
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr; enemy = enemy->next) {
        if ((enemy->flags & ENEMY_FLAG_CANCELLABLE) == 0
            || !M_InBand(enemy, pos, half_width)) {
            continue;
        }
        if (M_TakeClearLife(enemy) && items) {
            M_DropClearItem(enemy);
        }
    }
}

void EnemyPool_CountBomb(void)
{
    int32_t *const count = &m_Pool.int_vars[M_BOMB_COUNT_VAR];
    *count = (int32_t)((uint32_t)*count + 1u);
}

void EnemyPool_CountDeath(void)
{
    int32_t *const count = &m_Pool.int_vars[M_DEATH_COUNT_VAR];
    *count = (int32_t)((uint32_t)*count + 1u);
    m_Pool.int_vars[M_REWARD_VAR] = 0;
}

void Enemy_ShowSprite(ENEMY *const enemy, const int32_t slot, const bool shown)
{
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    ANM_VM *const vm = Anm_Find(enemy->sprites[slot]);
    if (vm == nullptr) {
        return;
    }
    vm->shown = shown;
    if (vm->prev_child == nullptr) {
        for (ANM_VM *child = vm->next_child; child != nullptr;
             child = child->next_child) {
            child->shown = shown;
        }
    }
}

void Enemy_ShowSprites(ENEMY *const enemy, const bool shown)
{
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        Enemy_ShowSprite(enemy, i, shown);
    }
}

void Enemy_DropItems(ENEMY *const enemy)
{
    ENEMY_DROPS *const drops = &enemy->drops;
    if (drops->main > 0) {
        ItemPool_Spawn(
            enemy->final.pos, (ITEM_TYPE)drops->main, 0xffffffff, -MATH_HALF_PI,
            2.2f);
    }
    float angle = (float)(Random_F32Signed() * (double)MATH_PI);
    for (int32_t category = 0; category < 11; category++) {
        for (int32_t count = 0; count < drops->counts[category]; count++) {
            VEC3 pos = {};
            float unused = 0.0f;
            X87_SinCosScale(angle, drops->spread.x, &pos.x, &unused);
            X87_SinCosScale(angle, drops->spread.y, &unused, &pos.y);
            const float scale = (float)(0.5 + Random_F32() * 0.5);
            pos.x = scale * pos.x;
            pos.y = scale * pos.y;
            pos.x = enemy->final.pos.x + pos.x;
            pos.y = enemy->final.pos.y + pos.y;
            pos.z = (float)(enemy->final.pos.z + 0.0);
            ItemPool_Spawn(
                pos, (ITEM_TYPE)(category + 1), 0xffffffff, -MATH_HALF_PI,
                2.2f);
            const float variation =
                (float)(Random_F32Signed() * (double)MATH_PI);
            const float adjusted =
                (float)(angle + (double)MATH_HALF_PI + variation * 0.25);
            angle = Angle_Normalize(adjusted);
        }
    }
    memset(drops->counts, 0, sizeof(drops->counts));
    drops->main = 0;
}

void Enemy_UpdatePosition(ENEMY *const enemy)
{
    const VEC3 pos = Vec3_Add(enemy->rel.pos, enemy->abs.pos);
    enemy->final.velocity = Vec3_Sub(pos, enemy->final.pos);
    M_Compose(&enemy->final);
    if ((enemy->flags & ENEMY_FLAG_LIMITED) != 0) {
        const double half_width = enemy->limit_size.x * 0.5;
        if (enemy->final.pos.x < enemy->limit_center.x - half_width) {
            enemy->final.pos.x = (float)(enemy->limit_center.x - half_width);
        } else if (enemy->final.pos.x > enemy->limit_center.x + half_width) {
            enemy->final.pos.x = (float)(enemy->limit_center.x + half_width);
        }
        const double half_height = enemy->limit_size.y * 0.5;
        if (enemy->final.pos.y < enemy->limit_center.y - half_height) {
            enemy->final.pos.y = (float)(enemy->limit_center.y - half_height);
        } else if (enemy->final.pos.y > enemy->limit_center.y + half_height) {
            enemy->final.pos.y = (float)(enemy->limit_center.y + half_height);
        }
        enemy->abs.pos = Vec3_Sub(enemy->final.pos, enemy->rel.pos);
    }
}

void Enemy_PlaceMotion(ENEMY_MOTION *const motion)
{
    if ((motion->flags & ENEMY_MOTION_ORBIT) != 0) {
        VEC2 offset = {};
        if ((motion->flags & ENEMY_MOTION_ELLIPSE) == 0) {
            X87_SinCosScale(
                motion->angle, motion->radius, &offset.x, &offset.y);
        } else {
            VEC2 local = {};
            X87_SinCosScale(
                Angle_Normalize(motion->angle - motion->tilt), motion->radius,
                &local.x, &local.y);
            local.x = motion->ellipse_ratio * local.x;
            float sine = 0.0f;
            float cosine = 0.0f;
            X87_SinCos(motion->tilt, &sine, &cosine);
            offset.x = local.x * cosine - sine * local.y;
            offset.y = local.x * sine + cosine * local.y;
        }
        motion->pos.x = motion->velocity.x + offset.x;
        motion->pos.y = motion->velocity.y + offset.y;
        motion->pos.z = (float)(motion->velocity.z + 0.0);
    }
    float value = (float)(motion->pos.x * 100.0);
    float rounded = (float)Math_FloorDouble(value);
    motion->pos.x = (float)(rounded / 100.0);
    value = (float)(100.0 * motion->pos.y);
    rounded = (float)Math_FloorDouble(value);
    motion->pos.y = (float)(rounded / 100.0);
}
