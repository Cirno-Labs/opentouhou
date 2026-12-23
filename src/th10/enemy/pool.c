#include "th10/enemy/pool.h"

#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/enemy/ecl/file.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/item_pool.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/spell_card.h"
#include "th10/stage.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 18
#define M_FIELD_HALF_WIDTH 192.0f
#define M_FIELD_HEIGHT 448.0f
#define M_FACING_SPEED 0.1f
#define M_INVULNERABLE_FRAMES 2
#define M_BOX_SIZE 24.0f // of the hitbox and the contact box at first
#define M_DROP_SPREAD 32.0f
#define M_DROP_SPEED 2.2f
#define M_DEATH_FAITH_HOLD 10 // frames the faith gauge holds on a death
#define M_HIT_SOUND 0x13
#define M_RESET_ANM_SLOTS 4 // of the listed files, as the original retires
#define M_HIT_SOUND_FRAMES 4
#define M_HIT_FLASH_COLOR 0xff0000ffu // sprite 0's color2 on a hit
// Divides the damage of shots while the player is dying or respawning.
#define M_WEAK_SHOT_DIVISOR 5
// Divides the damage that a boss takes during a spell card, to at least 1.
#define M_SPELL_CARD_DIVISOR 5
// Sound a boss's hit while the life above its next interrupt is below
// these, out of a spell card and in one.
#define M_BOSS_HIT_LIFE 900
#define M_SPELL_CARD_HIT_LIFE 300
#define M_SECONDS_MAX 99 // that the boss's timer shows
#define M_TIME_OUT_FAITH 3000 // taken when an interrupt runs on the timer
// The death effect of an enemy that is no fairy, a bullet.anm script.
#define M_DEATH_SCRIPT 0x167
#define M_FAIRY_FILE 1 // the ecl/file.h file of the fairies' sprites

// The steps from the first turning script to the one of each turn.
enum {
    M_TURN_FROM_LEFT_TO_STILL = 3,
    M_TURN_TO_LEFT = 1,
    M_TURN_TO_RIGHT = 2,
    M_TURN_FROM_RIGHT_TO_STILL = 4,
};

// Picks the death effect of a fairy by the script of its main sprite.
typedef struct {
    int32_t main_scripts[3];
    int32_t death_script;
} M_FAIRY_DEATH;

static const M_FAIRY_DEATH m_FairyDeaths[] = {
    { { 0, 20, 49 }, 0x167 },
    { { 5, 25, 50 }, 0x164 },
    { { 15, 35, 52 }, 0x16D },
    { { 10, 30, 51 }, 0x16A },
};

static ENEMY_POOL m_Pool;
const ENEMY_POOL *const g_EnemyPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;

static void M_SnapToHundredths(VEC3 *const pos)
{
    pos->x = floorf(pos->x * 100.0f) * 0.01f;
    pos->y = floorf(pos->y * 100.0f) * 0.01f;
}

// Sets the velocity from the angle and speed, or turns the orbit.
static void M_Steer(ENEMY_MOTION *const motion)
{
    if (!motion->orbit) {
        X87_SinCosScale(
            motion->angle, motion->speed, &motion->velocity.x,
            &motion->velocity.y);
        motion->velocity.z = 0.0f;
        return;
    }
    motion->radius += motion->radius_step;
    motion->angle = Angle_AddNormalize(motion->speed, motion->angle);
}

// Steps the heading and the orbit of motion, then sets its velocity from
// the path or steers it.
static void M_Move(
    ENEMY_MOTION *const motion, ANM_INTERP_FLOAT *const heading,
    ANM_INTERP_FLOAT *const orbit, ANM_INTERP_FLOAT *const path,
    const float speed)
{
    if (heading->end_time != 0) {
        float step[2] = {};
        Anm_StepInterp(heading, 2, step, speed);
        motion->angle = Angle_AddNormalize(step[0], 0.0f);
        motion->speed = step[1];
    }
    if (orbit->end_time != 0) {
        float step[2] = {};
        Anm_StepInterp(orbit, 2, step, speed);
        motion->radius = step[0];
        motion->radius_step = step[1];
    }
    if (path->end_time == 0) {
        M_Steer(motion);
        return;
    }
    VEC3 to = {};
    Anm_StepInterp(path, 3, &to.x, speed);
    motion->velocity = Vec3_Sub(to, motion->pos);
}

static void M_Advance(ENEMY_MOTION *const motion)
{
    if (!motion->orbit) {
        motion->pos = Vec3_Add(motion->pos, motion->velocity);
    } else {
        VEC3 offset = {};
        X87_SinCosScale(motion->angle, motion->radius, &offset.x, &offset.y);
        motion->pos = Vec3_Add(offset, motion->velocity);
    }
    M_SnapToHundredths(&motion->pos);
}

// Keeps final within the limit box, and abs where that puts it.
static void M_Limit(ENEMY *const enemy)
{
    VEC3 *const pos = &enemy->final.pos;
    const float reach_x = enemy->limit_size.x * 0.5f;
    if (enemy->limit_center.x - reach_x > pos->x) {
        pos->x = enemy->limit_center.x - reach_x;
    } else if (reach_x + enemy->limit_center.x < pos->x) {
        pos->x = reach_x + enemy->limit_center.x;
    }
    const float reach_y = enemy->limit_size.y * 0.5f;
    if (enemy->limit_center.y - reach_y > pos->y) {
        pos->y = enemy->limit_center.y - reach_y;
    } else if (reach_y + enemy->limit_center.y < pos->y) {
        pos->y = reach_y + enemy->limit_center.y;
    }
    enemy->abs.pos = Vec3_Sub(*pos, enemy->rel.pos);
}

static bool M_IsOutside(const ENEMY *const enemy)
{
    const VEC3 pos = enemy->final.pos;
    const float half_width = enemy->visible_size.x * 0.5f;
    const float half_height = enemy->visible_size.y * 0.5f;
    return half_width + pos.x < -M_FIELD_HALF_WIDTH
        || pos.x - half_width > M_FIELD_HALF_WIDTH || half_height + pos.y < 0.0f
        || pos.y - half_height > M_FIELD_HEIGHT;
}

static int32_t M_TurnStep(const int32_t from, const int32_t to)
{
    switch (from) {
    case -1:
        return to != 0 ? M_TURN_TO_RIGHT : M_TURN_FROM_LEFT_TO_STILL;
    case 0:
        return to != -1 ? M_TURN_TO_RIGHT : M_TURN_TO_LEFT;
    default:
        return to != 0 ? M_TURN_TO_LEFT : M_TURN_FROM_RIGHT_TO_STILL;
    }
}

// Starts the turning script of sprite 0 when the movement turns.
static void M_Face(ENEMY *const enemy)
{
    int32_t facing = 0;
    if (enemy->final.velocity.x < -M_FACING_SPEED) {
        facing = -1;
    } else if (enemy->final.velocity.x > M_FACING_SPEED) {
        facing = 1;
    }
    if (enemy->facing == facing) {
        return;
    }
    const int32_t step = M_TurnStep(enemy->facing, facing);
    enemy->facing = facing;
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    // The original (0x0040dc80) forgets a sprite 0 that is gone here too.
    if (vm != nullptr) {
        Anm_ChangeScript(vm, vm->file, enemy->facing_script + step);
    }
}

// Puts the following sprites, and the children of those that are no
// child, at the enemy, in screen pixels unless it is unscrolled.
static void M_MoveSprites(ENEMY *const enemy)
{
    VEC3 pos = enemy->final.pos;
    if (!(enemy->flags & ENEMY_FLAG_UNSCROLLED)) {
        pos = Playfield_ToScreen(pos);
    }
    for (int32_t i = 0; i < ENEMY_FOLLOWING_SPRITE_COUNT; i++) {
        ANM_VM *const vm = Anm_Find(enemy->sprites[i]);
        if (vm == nullptr) {
            continue;
        }
        vm->pos_offset = pos;
        if (vm->prev_child != nullptr) {
            continue;
        }
        for (ANM_VM *child = vm->next_child; child != nullptr;
             child = child->next_child) {
            child->pos_offset = pos;
        }
    }
}

// Starts script of the ANM slot at pos, behind the other VMs of the
// primary list.
static void M_SpawnEffect(
    const int32_t slot, const int32_t script, const VEC3 pos)
{
    Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, slot, script, 0, Playfield_ToScreen(pos));
}

// Returns 32 random bits: the second of two draws, in both halves.
static uint32_t M_RandomDoubledU16(void)
{
    Random_U16();
    const uint32_t word = Random_U16();
    return (word << 16) | word;
}

// Scatters the counted drops around pos, each on the ellipse of spread at
// half to all of its size, turning about a quarter turn from one to the
// next, and clears the counts.
static void M_ScatterDrops(ENEMY_DROPS *const drops, const VEC3 pos)
{
    float angle = Random_F32Signed() * MATH_PI;
    for (int32_t type = 1; type < ENEMY_DROP_COUNT; type++) {
        for (int32_t i = 0; i < drops->counts[type]; i++) {
            float sine = 0.0f;
            float cosine = 0.0f;
            X87_SinCos(angle, &sine, &cosine);
            VEC3 target = {
                cosine * drops->spread.x,
                sine * drops->spread.y,
                0.0f,
            };
            const float roll = (float)M_RandomDoubledU16();
            const float distance = roll * (1.0f / 8589934592.0f) + 0.5f;
            target.x *= distance;
            target.y *= distance;
            target.x += pos.x;
            target.y += pos.y;
            target.z = pos.z;
            ItemPool_Spawn(
                target, (ITEM_TYPE)type, 0xffffffff, -MATH_HALF_PI,
                M_DROP_SPEED);
            const float turn =
                (float)M_RandomDoubledU16() * (1.0f / 2147483648.0f) - 1.0f;
            angle = Angle_AddNormalize(
                turn * MATH_QUARTER_PI + angle + MATH_HALF_PI, 0.0f);
        }
    }
    memset(drops->counts, 0, sizeof(drops->counts));
}

// Plays the death of enemy: its sound and effect, and its drops; the faith
// gauge holds a while.
static void M_Die(ENEMY *const enemy)
{
    const VEC3 pos = enemy->final.pos;
    if (enemy->death_sound >= 0) {
        Sound_PlayEffectAt(enemy->death_sound, pos.x);
    }
    if (enemy->death_script >= 0) {
        M_SpawnEffect(
            EnemyEcl_GetAnmSlot(enemy->death_file), enemy->death_script, pos);
    }
    Enemy_DropItems(enemy);
    Session_HoldFaith(M_DEATH_FAITH_HOLD, GameTime_GetSpeed());
}

// Returns the subroutine of the interrupt that is due, or -1 for none: the
// first bound one once the life has fallen to its life, or else the first
// bound one with a time once the timer has reached it, which shows the
// seconds left until then. A due interrupt sets the life to its own and
// restarts the timer; one due on the timer takes faith and marks the enemy
// timed out.
static int32_t M_DueInterrupt(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ENEMY_INTERRUPT_COUNT; i++) {
        ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[i];
        if (interrupt->life < 0) {
            continue;
        }
        enemy->life_to_interrupt = enemy->life - interrupt->life;
        if (enemy->life > interrupt->life) {
            break;
        }
        enemy->life = interrupt->life;
        interrupt->life = -1;
        FrameTimer_Reset(&enemy->timer);
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_TIMED_OUT;
        return interrupt->life_sub;
    }
    for (int32_t i = 0; i < ENEMY_INTERRUPT_COUNT; i++) {
        ENEMY_INTERRUPT *const interrupt = &enemy->interrupts[i];
        if (interrupt->life < 0 || interrupt->time <= 0) {
            continue;
        }
        const int32_t frames_left = interrupt->time - enemy->timer.current;
        Gui_ShowBossSeconds(MIN((frames_left + 59) / 60, M_SECONDS_MAX));
        if (enemy->timer.current < interrupt->time) {
            return -1;
        }
        enemy->life = interrupt->life;
        interrupt->life = -1;
        FrameTimer_Reset(&enemy->timer);
        enemy->flags |= ENEMY_FLAG_TIMED_OUT;
        Session_CutFaith(M_TIME_OUT_FAITH);
        SpellCard_TimeOut();
        return interrupt->time_sub;
    }
    return -1;
}

// Starts the script of enemy over at the subroutine of the interrupt that
// is due, if any, without its children. Returns whether one was due.
static bool M_Interrupt(ENEMY *const enemy)
{
    const int32_t sub = M_DueInterrupt(enemy);
    if (sub < 0) {
        return false;
    }
    EnemyEcl_FreeChildren(&enemy->script);
    EnemyEcl_Start(&enemy->script, sub, enemy->script.root.rank);
    return true;
}

// Takes the damage of the player's shots on the hitbox; an interrupt that
// the damage makes due runs at once. Returns false when the enemy dies of
// it or its script ends.
static bool M_TakeShots(ENEMY *const enemy)
{
    const VEC3 size = { enemy->hit_size.x, enemy->hit_size.y, 0.0f };
    int32_t damage = Player_CalcDamage(enemy->final.pos, size);
    if (g_Player->state == PLAYER_DYING
        || g_Player->state == PLAYER_RESPAWNING) {
        damage /= M_WEAK_SHOT_DIVISOR;
    }
    if (damage == 0) {
        return true;
    }
    if (g_SpellCard->active && (enemy->flags & ENEMY_FLAG_BOSS)) {
        damage /= M_SPELL_CARD_DIVISOR;
        if (damage <= 0) {
            damage = 1;
        }
    }
    if (!(enemy->flags & ENEMY_FLAG_NO_DAMAGE)
        && enemy->invulnerable_timer.current <= 0) {
        enemy->life -= damage;
    }
    if (M_Interrupt(enemy) && EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
        return false;
    }
    if (enemy->life <= 0 && !(enemy->flags & ENEMY_FLAG_INVINCIBLE)) {
        Session_AddPoints(enemy->score);
        M_Die(enemy);
        return false;
    }
    enemy->flags |= ENEMY_FLAG_HIT;
    return true;
}

// Makes enemy the target of the player's homing shots when they have none.
static void M_OfferTarget(ENEMY *const enemy)
{
    const uint32_t untargeted = ENEMY_FLAG_NO_HIT | ENEMY_FLAG_INTANGIBLE
        | ENEMY_FLAG_UNSCROLLED | ENEMY_FLAG_UNTARGETED;
    if (!(enemy->flags & untargeted) && g_Player->homing_target == nullptr) {
        Player_SetHomingTarget(&enemy->target);
    }
}

// Returns whether a hit on enemy sounds that its next interrupt is near:
// a boss below M_BOSS_HIT_LIFE above it, or M_SPELL_CARD_HIT_LIFE in a
// spell card whose bonus is not frozen.
static bool M_IsNearInterrupt(const ENEMY *const enemy)
{
    if (!(enemy->flags & ENEMY_FLAG_BOSS)) {
        return false;
    }
    if (!g_SpellCard->active) {
        return enemy->life_to_interrupt < M_BOSS_HIT_LIFE;
    }
    return !g_SpellCard->bonus_frozen
        && enemy->life_to_interrupt < M_SPELL_CARD_HIT_LIFE;
}

// Sounds a hit and flashes sprite 0 in M_HIT_FLASH_COLOR for a frame, at
// most once every M_HIT_SOUND_FRAMES frames.
static void M_FlashHit(ENEMY *const enemy)
{
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    // The original (0x0040dc80) forgets a sprite 0 that is gone here too.
    if (vm == nullptr) {
        enemy->sprites[0] = 0;
    }
    if (enemy->flash_frames != 0) {
        if (vm != nullptr) {
            vm->use_color2 = false;
        }
        enemy->flash_frames--;
        return;
    }
    if (enemy->flags & ENEMY_FLAG_HIT) {
        if (vm != nullptr) {
            vm->color2 = M_HIT_FLASH_COLOR;
            vm->use_color2 = true;
        }
        enemy->flash_frames = M_HIT_SOUND_FRAMES;
        const int32_t sound =
            M_IsNearInterrupt(enemy) ? SOUND_EFFECT_DAMAGE_1 : M_HIT_SOUND;
        Sound_PlayEffectAt(sound, enemy->final.pos.x);
    }
}

// Puts sprite 0 on its covered script, and keeps the player's shots off the
// enemy, while a bomb runs; puts it back on the script it had once the bomb
// stops.
static void M_Cover(ENEMY *const enemy)
{
    const uint32_t covered = ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT;
    int32_t script;
    if (g_Bomb->running && !(enemy->flags & ENEMY_FLAG_COVERED)) {
        script = enemy->covered_script;
        enemy->flags |= covered;
    } else if (!g_Bomb->running && (enemy->flags & ENEMY_FLAG_COVERED)) {
        script = enemy->uncovered_script;
        enemy->flags &= ~covered;
    } else {
        return;
    }
    enemy->facing_script = script;
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    // The original (0x0040dc80) forgets a sprite 0 that is gone here too.
    if (vm != nullptr) {
        Anm_ChangeScript(vm, vm->file, script);
    }
}

// Runs a frame of enemy, unless it has run this frame: it moves, runs its
// script, takes the player's shots and touches the player. Returns false
// when the enemy leaves: its script ended, it died, or it left the play
// area after it had been in it.
static bool M_Tick(ENEMY *const enemy)
{
    if (enemy->flags & ENEMY_FLAG_TICKED) {
        return true;
    }
    enemy->flags |= ENEMY_FLAG_TICKED;
    enemy->prev = enemy->final;
    const float speed = GameTime_GetSpeed();
    M_Move(
        &enemy->abs, &enemy->abs_heading, &enemy->abs_orbit, &enemy->abs_path,
        speed);
    M_Move(
        &enemy->rel, &enemy->rel_heading, &enemy->rel_orbit, &enemy->rel_path,
        speed);
    M_Advance(&enemy->abs);
    if (enemy->flags & ENEMY_FLAG_UNSCROLLED) {
        enemy->rel.pos = Vec3_Add(enemy->rel.pos, g_Stage->camera.scroll_step);
    }
    M_Advance(&enemy->rel);
    enemy->final.velocity =
        Vec3_Sub(Vec3_Add(enemy->abs.pos, enemy->rel.pos), enemy->final.pos);
    M_Advance(&enemy->final);
    if (enemy->flags & ENEMY_FLAG_LIMITED) {
        M_Limit(enemy);
    }
    if (M_IsOutside(enemy)) {
        if ((enemy->flags & ENEMY_FLAG_SEEN)
            && !(enemy->flags & ENEMY_FLAG_KEEP_OFFSCREEN)) {
            return false;
        }
    } else {
        enemy->flags |= ENEMY_FLAG_SEEN;
    }
    if (enemy->flags & ENEMY_FLAG_COVERABLE) {
        M_Cover(enemy);
    }
    if (EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
        return false;
    }
    enemy->flags &= ~(uint32_t)ENEMY_FLAG_HIT;
    const uint32_t intangible = ENEMY_FLAG_NO_HIT | ENEMY_FLAG_INTANGIBLE;
    if (!(enemy->flags & intangible)) {
        if (!M_TakeShots(enemy)) {
            return false;
        }
        Session_SlowFaithDrain();
    }
    M_Interrupt(enemy);
    const uint32_t untouchable = ENEMY_FLAG_NO_CONTACT | ENEMY_FLAG_INTANGIBLE;
    if (!(enemy->flags & untouchable) && enemy->contact_timer.current <= 0) {
        const VEC3 size = {
            enemy->contact_size.x,
            enemy->contact_size.y,
            0.0f,
        };
        Player_CheckHit(enemy->final.pos, size);
    }
    if (enemy->flags & ENEMY_FLAG_FACES) {
        M_Face(enemy);
    }
    M_MoveSprites(enemy);
    enemy->target.pos = enemy->final.pos;
    M_OfferTarget(enemy);
    M_FlashHit(enemy);
    if (enemy->invulnerable_timer.current > 0) {
        FrameTimer_Advance(&enemy->invulnerable_timer, -1.0f, speed);
    }
    if (enemy->contact_timer.current > 0) {
        FrameTimer_Advance(&enemy->contact_timer, -1.0f, speed);
    }
    FrameTimer_Tick(&enemy->timer, speed);
    return true;
}

// Puts enemy in boss slot index, or empties the slot for nullptr. Boss 0
// shows on the interface.
static void M_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    m_Pool.bosses[index] = enemy;
    if (index != 0) {
        return;
    }
    if (enemy != nullptr) {
        Gui_ShowBoss();
    } else {
        Gui_HideBoss();
    }
}

static void M_Free(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        Anm_Remove(&enemy->sprites[i]);
    }
    for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
        if (m_Pool.bosses[i] == enemy) {
            M_AssignBoss(i, nullptr);
        }
    }
    EnemyEcl_FreeChildren(&enemy->script);
    Player_DropTarget(&enemy->target);
    Mem_Free(enemy);
}

static void M_Unlink(ENEMY *const enemy, ENEMY *const before)
{
    if (before == nullptr) {
        m_Pool.first = enemy->next;
    } else {
        before->next = enemy->next;
    }
    if (m_Pool.last == enemy) {
        m_Pool.last = before;
    }
    m_Pool.count--;
}

// Shows the life of boss 0 on the interface, and its marker while it can
// be hit.
static void M_UpdateBoss(void)
{
    const ENEMY *const boss = m_Pool.bosses[0];
    if (boss == nullptr) {
        return;
    }
    Gui_ShowBossHealth((float)boss->life / (float)boss->max_life);
    const uint32_t unmarked = ENEMY_FLAG_NO_HIT | ENEMY_FLAG_INTANGIBLE;
    if (boss->flags & unmarked) {
        Gui_HideBossMarker();
    } else {
        Gui_ShowBossMarker(
            boss->final.pos.x, boss->life_to_interrupt, g_SpellCard->active);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    ENEMY *before = nullptr;
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr;) {
        ENEMY *const next = enemy->next;
        if (!(enemy->flags & ENEMY_FLAG_REMOVED) && M_Tick(enemy)) {
            enemy->flags &= ~(uint32_t)ENEMY_FLAG_TICKED;
            before = enemy;
        } else {
            M_Unlink(enemy, before);
            M_Free(enemy);
        }
        enemy = next;
    }
    FrameTimer_Tick(&m_Pool.frames, GameTime_GetSpeed());
    M_UpdateBoss();
    return CHAIN_CONTINUE;
}

static void M_FreeAll(void)
{
    while (m_Pool.first != nullptr) {
        ENEMY *const enemy = m_Pool.first;
        M_Unlink(enemy, nullptr);
        M_Free(enemy);
    }
}

static void M_Deleted(void *const arg)
{
    M_FreeAll();
    EnemyEcl_Free();
}

// Sets the death that the first frame of enemy leads to: a boss drops the
// boss power items, the sound alternates with each spawn, and a fairy's
// effect has the color of its sprite.
static void M_SetDeath(ENEMY *const enemy)
{
    if (enemy->flags & ENEMY_FLAG_BOSS) {
        if (enemy->drops.main == ITEM_POWER) {
            enemy->drops.main = ITEM_BOSS_POWER;
        } else if (enemy->drops.main == ITEM_BIG_POWER) {
            enemy->drops.main = ITEM_BOSS_BIG_POWER;
        }
    }
    enemy->death_sound = (m_Pool.spawned & 1) + 2;
    enemy->death_file = 0;
    enemy->death_script = M_DEATH_SCRIPT;
    if (enemy->main_file != M_FAIRY_FILE) {
        return;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_FairyDeaths); i++) {
        for (size_t j = 0; j < ARRAY_SIZE(m_FairyDeaths[i].main_scripts); j++) {
            if (m_FairyDeaths[i].main_scripts[j] == enemy->main_script) {
                enemy->death_script = m_FairyDeaths[i].death_script;
            }
        }
    }
}

RESULT EnemyPool_Register(const int32_t stage)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    FrameTimer_Reset(&m_Pool.frames);
    MUST(EnemyEcl_Load(stage));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void EnemyPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void EnemyPool_Reset(void)
{
    for (int32_t i = 0; i < M_RESET_ANM_SLOTS; i++) {
        Anm_RemoveFile(ECL_ANM_SLOT_FIRST_LISTED + i);
    }
    M_FreeAll();
    m_Pool.spawned = 0;
}

void EnemyPool_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    M_AssignBoss(index, enemy);
}

ENEMY *EnemyPool_Spawn(const ENEMY_SPAWN *const spawn, const int32_t sub)
{
    ENEMY *const enemy = Mem_AllocZ(sizeof(*enemy));
    const uint8_t rank = (uint8_t)(1 << g_Session->run.difficulty);
    EnemyEcl_Start(&enemy->script, sub, rank);
    enemy->abs.pos = spawn->pos;
    enemy->life = spawn->life;
    enemy->score = spawn->score;
    enemy->drops.main = spawn->item;
    enemy->drops.spread = (VEC2) { M_DROP_SPREAD, M_DROP_SPREAD };
    enemy->hit_size = (VEC2) { M_BOX_SIZE, M_BOX_SIZE };
    enemy->contact_size = enemy->hit_size;
    if (spawn->mirrored) {
        enemy->flags |= ENEMY_FLAG_MIRRORED;
    }
    if (spawn->unscrolled) {
        enemy->flags |= ENEMY_FLAG_UNSCROLLED;
    }
    memcpy(enemy->int_vars, spawn->int_vars, sizeof(enemy->int_vars));
    memcpy(enemy->float_vars, spawn->float_vars, sizeof(enemy->float_vars));
    for (int32_t i = 0; i < ENEMY_INTERRUPT_COUNT; i++) {
        enemy->interrupts[i].life = -1;
        enemy->interrupts[i].time = -1;
    }
    FrameTimer_Reset(&enemy->timer);
    FrameTimer_Reset(&enemy->invulnerable_timer);
    FrameTimer_Reset(&enemy->contact_timer);
    FrameTimer_Set(&enemy->invulnerable_timer, M_INVULNERABLE_FRAMES);
    M_Tick(enemy);
    M_SetDeath(enemy);
    if (m_Pool.last == nullptr) {
        m_Pool.first = enemy;
    } else {
        m_Pool.last->next = enemy;
    }
    m_Pool.last = enemy;
    m_Pool.count++;
    m_Pool.spawned++;
    return enemy;
}

void EnemyPool_KillAll(void)
{
    const uint32_t kept = ENEMY_FLAG_INTANGIBLE | ENEMY_FLAG_INVINCIBLE
        | ENEMY_FLAG_SPARED | ENEMY_FLAG_BOSS;
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr; enemy = enemy->next) {
        if ((enemy->flags & kept) && !(enemy->flags & ENEMY_FLAG_SWEPT)) {
            continue;
        }
        if (enemy->death_script >= 0) {
            M_SpawnEffect(
                EnemyEcl_GetAnmSlot(enemy->death_file), enemy->death_script,
                enemy->final.pos);
        }
        enemy->flags |= ENEMY_FLAG_REMOVED;
    }
    FrameTimer_Tick(&m_Pool.frames, GameTime_GetSpeed());
}

void Enemy_ShowSprite(ENEMY *const enemy, const int32_t slot, const bool shown)
{
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    ANM_VM *const vm = Anm_Find(enemy->sprites[slot]);
    if (vm == nullptr) {
        return;
    }
    vm->shown = shown;
    if (vm->prev_child != nullptr) {
        return;
    }
    for (ANM_VM *child = vm->next_child; child != nullptr;
         child = child->next_child) {
        child->shown = shown;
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
            M_DROP_SPEED);
    }
    M_ScatterDrops(drops, enemy->final.pos);
    drops->main = 0;
}
