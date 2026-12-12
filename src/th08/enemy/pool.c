#include "th08/enemy/pool.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/enemy/ecl/vm.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/saves.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_ANM_SLOT 7
#define M_STAGE_ANM_SLOT 8
#define M_CALC_PRIORITY 11
#define M_DRAW_PRIORITY_LOW 8
#define M_DRAW_PRIORITY_HIGH 11
#define M_NOWHERE -999.0f
#define M_RANK_PERIOD 2400
#define M_RANK_PERIOD_PER_LIFE 240
#define M_RANK_STEP 100
#define M_HURT_CAP 70
#define M_CONTACT_DAMAGE 10
#define M_GRAZE_PERIOD 6
#define M_DEATH_GAUGE 200
#define M_BOSS_CLEAR_BONUS 8000
#define M_CLEAR_BONUS_START 2000
#define M_CLEAR_BONUS_STEP 30
#define M_CALLBACK_INVULNERABLE_FRAMES 70
#define M_SURVIVE_INVULNERABLE_FRAMES 90
#define M_HOMING_ENEMY_RANGE 64.0f
#define M_ORBIT_GROWTH 0.3f
#define M_ORBIT_TURN 0.031415928f
#define M_YELLOW COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_FLASH_COLOR 0xff6080u
#define M_YOUKAI_COLOR 0x2020c0u
#define M_FREEZE_MODULATION COLOR_ARGB(0xff, 0xf0, 0x10, 0x10)
#define M_DROP_COUNT 0x20
#define M_MARKER_OFFSET 32.0f
#define M_MARKER_Y 472.0f
#define M_TRAIL_GONE -990.0f
#define M_FULL_TURN 6.2831855f
#define M_STRIP_ANGLE_EPSILON 0.00001f
#define M_PLAY_AREA_WIDTH 384.0f
#define M_PLAY_AREA_HEIGHT 448.0f
#define M_EFFECT_TO_YOUKAI 0x1f
#define M_EFFECT_TO_HUMAN 0x1e
#define M_EFFECT_SPARK 0x26
#define M_FOLLOWER_AREA_RADIUS 32.0f
#define M_FOLLOWER_GAUGE_HOLD 50
#define M_LEADER_POPUP_COLOR COLOR_ARGB(0xff, 0xf0, 0xf0, 0x0f)

static ENEMY_POOL m_Enemies;
const ENEMY_POOL *const g_EnemyPool = &m_Enemies;

static const uint8_t m_ItemDrops[M_DROP_COUNT] = {
    0, 0, 1, 0, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0,
    1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1, 1, 0, 0,
};

static const char *const m_StageAnmPaths[STAGE_COUNT] = {
    [STAGE_1] = "stg1enm.anm",     [STAGE_2] = "stg2enm.anm",
    [STAGE_3] = "stg3enm.anm",     [STAGE_4A] = "stg4aenm.anm",
    [STAGE_4B] = "stg4benm.anm",   [STAGE_5] = "stg5enm.anm",
    [STAGE_6A] = "stg6enm.anm",    [STAGE_6B] = "stg7enm.anm",
    [STAGE_EXTRA] = "stg8enm.anm",
};

// Holds the enemy ANM of each Last Word, from SPELL_CARD_FIRST_LAST_WORD on.
static const char *const
    m_LastWordAnmPaths[SPELL_CARD_COUNT - SPELL_CARD_FIRST_LAST_WORD] = {
        "stg1enm.anm",   "stg2enm.anm",   "stg3enm.anm",   "stg5enm.anm",
        "stg6enm.anm",   "stg7enm.anm",   "stg8enm.anm",   "stg5enm.anm",
        "stg8enm.anm",   "stg4aenm.anm",  "stg4benm.anm",  "stgenm_sk.anm",
        "stgenm_ym.anm", "stgenm_al.anm", "stgenm_rm.anm", "stgenm_yy.anm",
        "stgenm_yk.anm",
    };

static ENEMY m_Template;
// Is returned by the spawns when every slot is in use. The update never
// runs it, but the timelines still give it items.
static ENEMY m_Spare;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawLowElem;
static CHAIN_ELEM m_DrawHighElem;

static void M_Reset(void)
{
    memset(&m_Enemies, 0, sizeof(m_Enemies));
    memset(&m_Spare, 0, sizeof(m_Spare));
    memset(&m_Template, 0, sizeof(m_Template));
    for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
        m_Enemies.signals[i] = -1;
    }
    Session_SetBoss(false);
    ENEMY *const enemy = &m_Template;
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        enemy->vms[i].script_index = -1;
    }
    for (int32_t i = 0; i < ENEMY_TRAIL_COUNT; i++) {
        enemy->trail.boxes[i].pos.x = M_NOWHERE;
    }
    enemy->script.state.frame_func = ECL_FUNC_NONE;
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

static bool M_IsFollower(const ENEMY *const enemy)
{
    return enemy->followers.leader != nullptr;
}

static int32_t M_CountFollowers(const ENEMY *const enemy)
{
    if (M_IsFollower(enemy)) {
        return 0;
    }
    int32_t count = 0;
    for (const ENEMY *e = enemy->followers.next; e != nullptr;
         e = e->followers.next) {
        count++;
    }
    return count;
}

static bool M_AnyBoss(void)
{
    for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
        if (m_Enemies.bosses[i] != nullptr) {
            return true;
        }
    }
    return false;
}

static bool M_IsBombing(void)
{
    return g_Session->fight.bomb;
}

static bool M_InSpellCard(void)
{
    return g_SpellCard->active;
}

// Returns a random float from -range up to range.
static float M_RandomSigned(const float range)
{
    return ((float)Random_U32() / 2147483648.0f - 1.0f) * range;
}

// Returns a point at a random angle up to radius from center. The original
// draws the radius before the angle.
static VEC3 M_RandomAround(const VEC3 center, const float radius)
{
    const float distance = Random_F32InRange(radius);
    const float angle = M_RandomSigned(MATH_PI);
    VEC3 pos = { 0.0f, 0.0f, 0.0f };
    X87_SinCosScale(angle, distance, &pos.x, &pos.y);
    return Vec3_Add(pos, center);
}

static void M_UpdateAbsPos(ENEMY *const enemy)
{
    enemy->move.abs_pos = Vec3_Add(enemy->move.pos, enemy->move.origin);
    enemy->move.abs_pos.z = 0.0f;
}

static void M_EndAttachedEffect(ENEMY *const enemy)
{
    if (enemy->attached_effect != nullptr) {
        enemy->attached_effect->vm.pending_interrupt = 3;
        enemy->attached_effect = nullptr;
    }
}

static void M_ClearCallbacks(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ENEMY_LIFE_CALLBACK_COUNT; i++) {
        enemy->callbacks.life[i] = -1;
    }
    enemy->callbacks.time = -1;
}

// Resets what a callback or a death subroutine starts from: the shooter
// of a new enemy, the rank growth and the call stack.
static void M_ResetScript(ENEMY *const enemy)
{
    enemy->shots.shooter = m_Template.shots.shooter;
    enemy->shots.interval = 0;
    enemy->shots.rank_speed_low = -0.5f;
    enemy->shots.rank_speed_high = 0.5f;
    enemy->shots.rank_columns_low = 0;
    enemy->shots.rank_columns_high = 0;
    enemy->shots.rank_rows_low = 0;
    enemy->shots.rank_rows_high = 0;
    enemy->script.depth = 0;
}

static void M_StartDeathSub(ENEMY *const enemy)
{
    EnemyEcl_StartSub(&enemy->script.state, enemy->script.death_sub);
    enemy->script.death_sub = -1;
}

static int32_t M_SecondsLeft(const ENEMY *const enemy)
{
    return (enemy->callbacks.time - enemy->callbacks.timer.current) / 60;
}

static ENEMY *M_GetBoss(const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    return m_Enemies.bosses[index];
}

static uint8_t M_DifficultyMask(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    return difficulty < 4 ? (uint8_t)(1 << difficulty) : 0xf;
}

static void M_SpawnEntry(const ECL_TIMELINE_ENTRY *const entry, VEC3 pos)
{
    const bool mirrored = entry->opcode == ECL_TIMELINE_SPAWN_MIRRORED
        || entry->opcode == ECL_TIMELINE_SPAWN_RANDOM_MIRRORED
        || entry->opcode == ECL_TIMELINE_SPAWN_ANYWHERE_MIRRORED
        || entry->opcode == ECL_TIMELINE_SPAWN_ITEMS_MIRRORED;
    const bool items = entry->opcode == ECL_TIMELINE_SPAWN_ITEMS
        || entry->opcode == ECL_TIMELINE_SPAWN_ITEMS_MIRRORED;
    pos.z = 0.0f;
    ENEMY *const enemy = EnemyPool_Spawn(
        entry->args.spawn.sub, pos, entry->args.spawn.life,
        items ? -1 : entry->args.spawn.item, entry->args.spawn.score, mirrored);
    if (items) {
        enemy->death.point_items = entry->args.spawn.point_items;
        enemy->death.power_items = entry->args.spawn.power_items;
    }
}

// Waits for signal, and takes every copy of it. Returns whether it waits.
static bool M_WaitSignal(const int32_t signal)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
        if (m_Enemies.signals[i] == signal) {
            count++;
            m_Enemies.signals[i] = -1;
        }
    }
    return count == 0;
}

// Runs one entry of a timeline on its frame. Returns whether the timeline
// waits at the entry.
static bool M_RunEntry(const ECL_TIMELINE_ENTRY *const entry)
{
    const bool spawns = !g_Gui->boss.present && !m_Enemies.hold_spawns;
    VEC3 pos = entry->args.spawn.pos;
    const int32_t arg = entry->args.other.arg;
    switch ((ECL_TIMELINE_OP)entry->opcode) {
    case ECL_TIMELINE_SPAWN:
    case ECL_TIMELINE_SPAWN_MIRRORED:
    case ECL_TIMELINE_SPAWN_ITEMS:
    case ECL_TIMELINE_SPAWN_ITEMS_MIRRORED:
        if (spawns) {
            M_SpawnEntry(entry, pos);
        }
        return false;
    case ECL_TIMELINE_SPAWN_ALWAYS:
        M_SpawnEntry(entry, pos);
        return false;
    case ECL_TIMELINE_SPAWN_RANDOM:
    case ECL_TIMELINE_SPAWN_RANDOM_MIRRORED:
        if (spawns) {
            pos.x = Random_F32InRange(entry->args.spawn.x_max - pos.x) + pos.x;
            M_SpawnEntry(entry, pos);
        }
        return false;
    case ECL_TIMELINE_SPAWN_ANYWHERE:
    case ECL_TIMELINE_SPAWN_ANYWHERE_MIRRORED:
        if (spawns) {
            pos.x = Random_F32InRange(M_PLAY_AREA_WIDTH);
            M_SpawnEntry(entry, pos);
        }
        return false;
    case ECL_TIMELINE_START_MSG:
        Gui_StartMsg(arg);
        return false;
    case ECL_TIMELINE_WAIT_MSG:
        return Gui_MsgHoldsTimeline();
    case ECL_TIMELINE_INTERRUPT_BOSS: {
        ENEMY *const boss = M_GetBoss(arg);
        ASSERT(boss != nullptr);
        boss->script.pending_interrupt = (int16_t)entry->args.other.interrupt;
        return false;
    }
    case ECL_TIMELINE_SET_POWER:
        Session_SetPower((float)arg);
        return false;
    case ECL_TIMELINE_WAIT_BOSS: {
        const ENEMY *const boss = M_GetBoss(arg);
        return boss != nullptr && boss->flags.active;
    }
    case ECL_TIMELINE_WAIT_SIGNAL:
        return M_WaitSignal(arg);
    case ECL_TIMELINE_SIGNAL:
        for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
            if (m_Enemies.signals[i] < 0) {
                m_Enemies.signals[i] = arg;
            }
        }
        return false;
    case ECL_TIMELINE_OPEN_CONTINUE:
        return false;
    }
    return false;
}

// Runs the entries of timeline index due on this frame on the difficulty
// and skips the ones whose frame has passed. An entry that waits holds the
// frame count back, so the entry runs again on the next frame.
static void M_RunTimeline(const int32_t index)
{
    const ECL_TIMELINE_ENTRY *const timeline = EnemyEcl_GetTimeline(index);
    TIMER *const time = &m_Enemies.timelines[index].time;
    const uint8_t mask = M_DifficultyMask();
    while (true) {
        const ECL_TIMELINE_ENTRY *const entry =
            &timeline[m_Enemies.timelines[index].index];
        if (entry->time < 0) {
            break;
        }
        if (time->current == entry->time) {
            if ((entry->difficulty_mask & mask) != 0 && M_RunEntry(entry)) {
                Timer_SubAt(time, 1, GameTime_GetSpeed());
                break;
            }
        } else if (time->current < entry->time) {
            break;
        }
        m_Enemies.timelines[index].index++;
    }
    Timer_TickAt(time, GameTime_GetSpeed());
}

static void M_Move(ENEMY *const enemy)
{
    VEC3 *const pos = &enemy->move.pos;
    enemy->move.step = Vec3_Sub(*pos, enemy->move.prev_pos);
    enemy->move.prev_pos = *pos;
    if (!enemy->flags.mirrored) {
        pos->x += GameTime_GetSpeed() * enemy->move.velocity.x;
    } else {
        pos->x -= GameTime_GetSpeed() * enemy->move.velocity.x;
    }
    pos->y += GameTime_GetSpeed() * enemy->move.velocity.y;
    pos->z += GameTime_GetSpeed() * enemy->move.velocity.z;
}

// Kills every active enemy except the bosses and starts their death
// subroutines.
static void M_KillAll(void)
{
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.enemies[i];
        if (!enemy->flags.active || enemy->flags.boss) {
            continue;
        }
        enemy->life = 0;
        if (enemy->script.death_sub >= 0) {
            M_StartDeathSub(enemy);
        }
    }
}

static uint8_t M_Proximity(
    const int32_t left, const int32_t near, const int32_t mid,
    const int32_t far)
{
    return left < near ? 3 : left < mid ? 2 : left < far ? 1 : 0;
}

// Sets callbacks.proximity by how close the life is to 0, with no life
// callback left.
static void M_SetFinalProximity(ENEMY *const enemy)
{
    const int32_t life = enemy->life;
    const bool spell = M_InSpellCard();
    uint8_t level = 0;
    if (enemy->flags.boss) {
        level = spell //
            ? M_Proximity(life, 120, 300, 400)
            : M_Proximity(life, 600, 1600, 2400);
    } else {
        level = life < (spell ? 10 : 50) ? 3 : 0;
    }
    if (enemy->callbacks.proximity < level) {
        enemy->callbacks.proximity = level;
    }
}

static void M_StartLifeCallback(ENEMY *const enemy, const int32_t index)
{
    enemy->life = enemy->callbacks.life[index];
    enemy->callbacks.phase_life = enemy->life;
    EnemyEcl_StartSub(
        &enemy->script.state, (int16_t)enemy->callbacks.life_sub[index]);
    enemy->callbacks.life[index] = -1;
    enemy->callbacks.phase_seconds_left = M_SecondsLeft(enemy);
    enemy->callbacks.time = -1;
    Enemy_FreeThreads(enemy);
    M_ResetScript(enemy);
    enemy->callbacks.proximity = 0;
    Enemy_ReleaseFollowers(enemy, true);
    M_KillAll();
    if (enemy->flags.boss) {
        Player_MakeInvulnerable(M_CALLBACK_INVULNERABLE_FRAMES);
    }
}

// Returns whether a life callback started. Sets callbacks.proximity
// otherwise.
static bool M_CheckLifeCallback(ENEMY *const enemy)
{
    int32_t count = 0;
    enemy->callbacks.proximity = 0;
    for (int32_t i = 0; i < ENEMY_LIFE_CALLBACK_COUNT; i++) {
        const int32_t life = enemy->callbacks.life[i];
        if (life < 0) {
            continue;
        }
        count++;
        if (enemy->life < life) {
            M_StartLifeCallback(enemy, i);
            return true;
        }
        const int32_t left = enemy->life - life;
        const uint8_t level = M_InSpellCard()
            ? M_Proximity(left, 120, 200, 300)
            : M_Proximity(left, 500, 1500, 2200);
        if (enemy->callbacks.proximity < level) {
            enemy->callbacks.proximity = level;
        }
    }
    if (count == 0) {
        M_SetFinalProximity(enemy);
    }
    return false;
}

// Returns whether the timer callback started.
static bool M_CheckTimeCallback(ENEMY *const enemy)
{
    if (enemy->flags.boss && enemy->boss_index == 0) {
        Gui_ShowBossSeconds(M_SecondsLeft(enemy));
    }
    if (enemy->callbacks.timer.current < enemy->callbacks.time) {
        return false;
    }
    enemy->callbacks.phase_seconds_left = 0;
    int32_t best = 0;
    int32_t best_index = 0;
    for (int32_t i = 0; i < ENEMY_LIFE_CALLBACK_COUNT; i++) {
        if (enemy->callbacks.life[i] >= 0 && best < enemy->callbacks.life[i]) {
            best = enemy->callbacks.life[i];
            best_index = i;
        }
    }
    if (best > 0) {
        enemy->life = best;
        enemy->callbacks.phase_life = best;
        enemy->callbacks.life[best_index] = -1;
    }
    EnemyEcl_StartSub(&enemy->script.state, (int16_t)enemy->callbacks.time_sub);
    enemy->callbacks.time = -1;
    enemy->callbacks.time_sub = enemy->script.death_sub;
    Timer_Set(&enemy->callbacks.timer, 0);
    if (!enemy->flags.keep_spell_card) {
        SpellCard_TimeOut();
        BulletPool_ClearAll();
    }
    if (enemy->flags.boss) {
        Player_MakeInvulnerable(M_CALLBACK_INVULNERABLE_FRAMES);
    }
    Enemy_ReleaseFollowers(enemy, false);
    M_KillAll();
    Enemy_FreeThreads(enemy);
    M_ResetScript(enemy);
    enemy->callbacks.proximity = 0;
    return true;
}

// Grazes the player every sixth frame while grazeable, and takes 10 life
// when the box of size / 1.5 at pos touches it.
static void M_CheckPlayerContact(
    ENEMY *const enemy, const VEC3 pos, const VEC3 size)
{
    if (enemy->flags.grazeable && Timer_HasTicked(&enemy->callbacks.timer)
        && enemy->callbacks.timer.current % M_GRAZE_PERIOD == 0) {
        Player_CheckGraze(pos, Vec3_Scale(size, 1.0f / 0.7f));
    }
    const uint8_t character = g_Session->run.character;
    if ((character == SHOT_TYPE_BARRIER_TEAM || character == SHOT_TYPE_REIMU)
        && M_IsFollower(enemy)) {
        return;
    }
    if (Player_CheckHitIgnoringAreas(pos, Vec3_Scale(size, 1.0f / 1.5f))
            == PLAYER_CONTACT_BOX
        && !enemy->flags.boss && !enemy->flags.grazeable) {
        enemy->life -= M_CONTACT_DAMAGE;
    }
}

static void M_CheckContacts(ENEMY *const enemy)
{
    M_CheckPlayerContact(enemy, enemy->move.abs_pos, enemy->hitbox_size);
    if (enemy->trail.flags == 0) {
        return;
    }
    VEC3 size = enemy->hitbox_size;
    for (int32_t i = 1; i < enemy->trail.contact_count; i += M_GRAZE_PERIOD) {
        if ((enemy->trail.flags & ENEMY_TRAIL_NARROW) != 0) {
            const VEC3 cut = Vec3_Scale(
                Vec3_Scale(enemy->hitbox_size, (float)i),
                1.0f / (float)enemy->trail.contact_count);
            size = Vec3_Sub(enemy->hitbox_size, cut);
        }
        M_CheckPlayerContact(enemy, enemy->trail.boxes[i].pos, size);
    }
}

// Divides the damage of a frame during a spell card: a shot deals a
// seventh; a bomb, once the card was bombed, its damage / 2.5 to an enemy
// that follows no leader, and else nothing. Damage that the division takes
// to 0 deals 1.
static int32_t M_SpellCardDamage(
    const ENEMY *const enemy, const int32_t hurt, const bool by_bomb)
{
    if (!by_bomb) {
        if (hurt > 7) {
            return hurt / 7;
        }
        return hurt != 0 ? 1 : 0;
    }
    if (!g_SpellCard->bombed || M_IsFollower(enemy)) {
        return 0;
    }
    if (hurt > 2) {
        return X87_Ftol((float)hurt / 2.5f);
    }
    return hurt != 0 ? 1 : 0;
}

// Passes half of damage on to the leader of enemy, outside a bomb, a
// ninth of that while the leader is an invulnerable boss and none while
// it is another invulnerable enemy. The leader's life stays above its life
// callbacks.
static void M_ShareDamage(const ENEMY *const enemy, const int32_t damage)
{
    ENEMY *const leader = enemy->followers.leader;
    if (leader == nullptr || M_IsBombing()) {
        return;
    }
    int32_t floor = 0;
    for (int32_t i = 0; i < ENEMY_LIFE_CALLBACK_COUNT; i++) {
        if (floor < leader->callbacks.life[i]) {
            floor = leader->callbacks.life[i];
        }
    }
    int32_t share = damage / 2;
    if (leader->invulnerable_timer.current > 0) {
        share = leader->flags.boss ? share / 9 : 0;
    }
    if (share == 0) {
        return;
    }
    leader->life -= share;
    if (leader->life <= floor) {
        leader->life = floor;
    }
}

static void M_ApplyDamage(ENEMY *const enemy, int32_t hurt, const bool by_bomb)
{
    if (hurt >= M_HURT_CAP) {
        hurt = M_HURT_CAP;
    }
    Session_AddScore(hurt / 5 * 10);
    if (!enemy->flags.takes_damage) {
        return;
    }
    if (M_InSpellCard()) {
        hurt = M_SpellCardDamage(enemy, hurt, by_bomb);
    }
    if (enemy->invulnerable_timer.current > 0) {
        hurt = enemy->flags.boss ? hurt / 9 : 0;
    }
    enemy->life -= hurt;
    enemy->last_damage = hurt;
    M_ShareDamage(enemy, hurt);
}

// Sets the homing target of the player: a boss nearer the player in x
// than the target, else the lowest enemy; and the homing enemy: the one
// highest up within 64 of the player in x that follows no leader.
static void M_UpdateTargets(ENEMY *const enemy)
{
    const VEC3 pos = enemy->move.abs_pos;
    if (enemy->flags.boss) {
        const VEC3 toward = Vec3_Sub(pos, g_Player->pos);
        const VEC3 target = Vec3_Sub(g_Player->homing_target, g_Player->pos);
        if (!g_Player->target_found || fabsf(target.x) > fabsf(toward.x)) {
            Player_SetHomingTarget(pos);
        }
        Player_MarkTargetFound();
    }
    if (!g_Player->target_found && g_Player->homing_target.y < pos.y) {
        Player_SetHomingTarget(pos);
    }
    const ENEMY *const homing = g_Player->homing_enemy;
    if (fabsf(pos.x - g_Player->pos.x) < M_HOMING_ENEMY_RANGE
        && !M_IsFollower(enemy)
        && (homing == nullptr || homing->move.pos.y > pos.y)) {
        Player_SetHomingEnemy(enemy);
    }
}

// Applies the damage of the shots and the bomb, and sets the targets.
// Returns whether the enemy took damage, and sets *by_bomb to whether the
// bomb hit it.
static bool M_TakeDamage(ENEMY *const enemy, bool *const by_bomb)
{
    const VEC3 pos = enemy->move.abs_pos;
    int32_t *const orb = &enemy->time_orb_damage;
    int32_t hurt = 0;
    if (!M_InSpellCard() || !M_IsFollower(enemy) || !M_IsBombing()) {
        hurt = Player_CalcDamage(pos, enemy->hitbox_size, orb, by_bomb);
    }
    if (enemy->extra_hitbox_size.x > 0.0f) {
        // The second test sets *by_bomb again.
        const int32_t extra =
            Player_CalcDamage(pos, enemy->extra_hitbox_size, orb, by_bomb);
        if (!*by_bomb) {
            const uint8_t character = g_Session->run.character;
            const float divisor = character == SHOT_TYPE_GHOST_TEAM
                    || character == SHOT_TYPE_YUYUKO
                ? 6.5f
                : 1.7f;
            hurt = X87_Ftol((float)hurt + (float)extra / divisor);
        }
    }
    bool hit = false;
    if (hurt > 0) {
        M_ApplyDamage(enemy, hurt, *by_bomb);
        hit = true;
    }
    M_UpdateTargets(enemy);
    return hit;
}

static void M_SpawnParticles(
    const ENEMY *const enemy, const VEC3 pos, const int32_t count)
{
    const EFFECT_TYPE type =
        (EFFECT_TYPE)(EFFECT_PARTICLE + enemy->death.particle_color);
    EffectPool_Spawn(type, pos, count, COLOR_WHITE);
}

// Drops the item of enemy, then its power and point items around it.
static void M_DropItems(ENEMY *const enemy, const bool by_bomb)
{
    const VEC3 pos = enemy->move.abs_pos;
    const ITEM_STATE state = by_bomb ? ITEM_HOMING : ITEM_FALLING;
    if (enemy->death.item >= 0) {
        M_SpawnParticles(enemy, pos, 3);
        ItemPool_Spawn(pos, (ITEM_TYPE)enemy->death.item, state);
    } else if (enemy->death.item == -1) {
        if (m_Enemies.drops.counter % 3 == 0) {
            M_SpawnParticles(enemy, pos, 6);
            const ITEM_TYPE type =
                (ITEM_TYPE)m_ItemDrops[m_Enemies.drops.index];
            ItemPool_Spawn(pos, type, state);
            m_Enemies.drops.index++;
            if (m_Enemies.drops.index >= M_DROP_COUNT) {
                m_Enemies.drops.index = 0;
            }
        }
        m_Enemies.drops.counter++;
    }
    const ITEM_TYPE power =
        g_Session->player.power < 128.0f ? ITEM_POWER : ITEM_POINT;
    for (int32_t i = 0; i < enemy->death.power_items; i++) {
        VEC3 at = pos;
        at.x += Random_F32() * 128.0f - 64.0f;
        at.y += Random_F32() * 128.0f - 64.0f;
        ItemPool_Spawn(at, power, ITEM_FALLING);
    }
    enemy->death.power_items = 0;
    for (int32_t i = 0; i < enemy->death.point_items; i++) {
        VEC3 at = pos;
        at.x += Random_F32() * 128.0f - 64.0f;
        at.y += Random_F32() * 128.0f - 64.0f;
        ItemPool_Spawn(at, ITEM_POINT, ITEM_FALLING);
    }
    enemy->death.point_items = 0;
}

static void M_SpawnDeathEffect(const ENEMY *const enemy)
{
    EffectPool_Spawn(
        (EFFECT_TYPE)enemy->death.effect, enemy->move.abs_pos, 1, COLOR_WHITE);
}

static void M_Survive(ENEMY *const enemy)
{
    enemy->life = 1;
    enemy->flags.takes_damage = false;
    enemy->flags.death = ENEMY_DEATH_REMOVE;
    Gui_HideBoss();
    if (enemy->death.effect >= 0) {
        for (int32_t i = 0; i < 3; i++) {
            M_SpawnDeathEffect(enemy);
        }
    }
    M_EndAttachedEffect(enemy);
    Player_MakeInvulnerable(M_SURVIVE_INVULNERABLE_FRAMES);
    enemy->flags.halted_by_bomb = false;
    enemy->flags.intangible_during_bomb = false;
}

// Drops the items of a dead enemy, and clears the bullets and the other
// enemies for a bonus when a boss dies outside a spell card.
static void M_DropOnDeath(ENEMY *const enemy, const bool by_bomb)
{
    M_DropItems(enemy, by_bomb);
    if (enemy->flags.boss && !M_InSpellCard()) {
        int32_t bonus = BulletPool_ClearAllWithBonus(M_BOSS_CLEAR_BONUS, true);
        bonus = EnemyPool_ClearForBonus(M_BOSS_CLEAR_BONUS, bonus);
        if (bonus != 0) {
            Session_AddScore(bonus);
            Gui_ShowBonusPopup(bonus);
        }
    }
    enemy->life = 0;
}

static void M_Die(ENEMY *const enemy, const int32_t slot, const bool by_bomb)
{
    enemy->flags.has_died = true;
    enemy->callbacks.phase_seconds_left = M_SecondsLeft(enemy);
    M_ClearCallbacks(enemy);
    Enemy_FreeThreads(enemy);
    if (M_IsFollower(enemy)) {
        enemy->followers.leader->followers.count--;
    }
    Enemy_ReleaseFollowers(enemy, true);
    const bool focused = g_Player->move.focused != 0;
    Session_AddGauge(focused ? M_DEATH_GAUGE : -M_DEATH_GAUGE, false);
    switch (enemy->flags.death) {
    case ENEMY_DEATH_SURVIVE:
        M_Survive(enemy);
        break;
    case ENEMY_DEATH_REMOVE:
    case ENEMY_DEATH_KEEP:
        Session_AddScore(enemy->score);
        if (enemy->flags.death == ENEMY_DEATH_KEEP) {
            enemy->flags.shootable = false;
            enemy->flags.takes_damage = false;
            enemy->flags.hit_by_shots = false;
        } else {
            enemy->flags.active = false;
            M_EndAttachedEffect(enemy);
        }
        if (enemy->flags.boss) {
            Gui_HideBoss();
            Enemy_FadeOutOrbits(enemy);
        }
        M_DropOnDeath(enemy, by_bomb);
        break;
    case ENEMY_DEATH_DROP:
        M_DropOnDeath(enemy, by_bomb);
        break;
    default:
        break;
    }
    const VEC3 pos = enemy->move.abs_pos;
    if (!enemy->flags.released) {
        Sound_PlayEffectAt(slot % 2 + SOUND_EFFECT_ENEMY_DEATH_0, pos.x);
        if (enemy->death.effect >= 0) {
            M_SpawnDeathEffect(enemy);
            M_SpawnParticles(enemy, pos, 4);
        }
        if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)
            || Session_IsGaugeAt(SESSION_GAUGE_HIGH1)) {
            ItemPool_Spawn(pos, ITEM_TIME_ORB, ITEM_HOMING);
        }
    }
    if (enemy->script.death_sub >= 0) {
        M_ResetScript(enemy);
        M_ClearCallbacks(enemy);
        Enemy_FreeThreads(enemy);
        M_StartDeathSub(enemy);
    }
}

static void M_UpdateYoukai(ENEMY *const enemy)
{
    const bool youkai = Player_IsYoukai();
    const VEC3 pos = enemy->move.abs_pos;
    if (!enemy->flags.youkai) {
        if (youkai) {
            EffectPool_Spawn(
                (EFFECT_TYPE)M_EFFECT_TO_YOUKAI, pos, 1,
                COLOR_ARGB(0x80, 0x30, 0x30, 0x80));
            if (enemy->attached_effect != nullptr) {
                enemy->attached_effect->vm.pending_interrupt = 2;
            }
            Sound_PlayEffect(SOUND_EFFECT_OPTION_HIDE);
            enemy->draw_list = ENEMY_DRAW_LOW;
        }
        if (enemy->flags.emits_sparks
            && Timer_HasTicked(&enemy->callbacks.timer)
            && enemy->callbacks.timer.current % 2 == 0) {
            EffectPool_Spawn((EFFECT_TYPE)M_EFFECT_SPARK, pos, 1, COLOR_WHITE);
        }
    } else if (!youkai) {
        EffectPool_Spawn(
            (EFFECT_TYPE)M_EFFECT_TO_HUMAN, pos, 1,
            COLOR_ARGB(0x80, 0x80, 0x30, 0x30));
        if (enemy->attached_effect != nullptr) {
            enemy->attached_effect->vm.pending_interrupt = 1;
        }
        Sound_PlayEffect(SOUND_EFFECT_OPTION_SHOW);
        enemy->draw_list = ENEMY_DRAW_HIGH;
    }
    enemy->flags.youkai = youkai;
    enemy->script.youkai_mask = youkai ? 0x40 : 0x20;
}

static void M_UpdateHitFlash(ENEMY *const enemy, const bool hit)
{
    ANM_VM *const vm = &enemy->vm;
    const uint32_t alpha = vm->color & 0xff000000u;
    if (enemy->flags.youkai) {
        vm->color2 = (alpha >> 1 & 0xff000000u) | M_YOUKAI_COLOR;
        vm->use_color2 = true;
    } else if (enemy->hit_flash_frames != 0) {
        enemy->hit_flash_frames--;
        vm->use_color2 = false;
    } else if (hit) {
        const int32_t sound = enemy->callbacks.proximity < 2
            ? SOUND_EFFECT_DAMAGE
            : SOUND_EFFECT_DAMAGE_1;
        Sound_PlayEffectAt(sound, enemy->move.abs_pos.x);
        vm->color2 = alpha | M_FLASH_COLOR;
        vm->use_color2 = true;
        enemy->hit_flash_frames = 1;
    } else {
        vm->use_color2 = false;
    }
}

static void M_UpdateBoss(const ENEMY *const enemy)
{
    if (!Gui_IsMsgRunning() && enemy->boss_index == 0) {
        Gui_ShowBossHealth((float)enemy->life / (float)enemy->max_life);
    }
    // The original also writes the markers of bosses 4 to 7, past its
    // four.
    if (enemy->boss_index >= ASCII_BOSS_MARKER_COUNT) {
        return;
    }
    const float x = enemy->flags.hidden
        ? M_NOWHERE
        : enemy->move.abs_pos.x + M_MARKER_OFFSET;
    Ascii_MoveBossMarker(enemy->boss_index, (VEC3) { x, M_MARKER_Y, 0.0f });
    const uint8_t proximity = enemy->callbacks.proximity;
    const int32_t state =
        proximity == 0 ? (enemy->vm.use_color2 ? 1 : 0) : proximity + 1;
    Ascii_SetBossMarkerState(enemy->boss_index, (ASCII_BOSS_MARKER_STATE)state);
}

static void M_MoveOrbits(ENEMY *const enemy)
{
    for (int32_t i = 0; i < enemy->orbits.count; i++) {
        EFFECT *const effect = enemy->orbits.effects[i];
        if (effect == nullptr) {
            continue;
        }
        effect->vm.visible = !enemy->flags.hidden;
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

// Moves the enemy and checks its callbacks until none starts. Returns
// false once the enemy is gone.
static bool M_RunScript(ENEMY *const enemy)
{
    do {
        if (EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
            enemy->flags.active = false;
            Enemy_Despawn(enemy);
            return false;
        }
        if (!enemy->flags.warping_to_boss) {
            Enemy_ClampPos(enemy);
            M_Move(enemy);
            Enemy_ClampPos(enemy);
            const ENEMY *const leader = enemy->followers.leader;
            if (leader != nullptr && enemy->flags.pos_relative_to_leader) {
                enemy->move.origin = leader->move.pos;
            }
        }
        M_UpdateAbsPos(enemy);
        if (enemy->attached_effect != nullptr) {
            enemy->attached_effect->pos = enemy->move.abs_pos;
        }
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
    } while (M_CheckLifeCallback(enemy)
             || (enemy->callbacks.time >= 0 && M_CheckTimeCallback(enemy)));
    return true;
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

static bool M_IsHalted(const ENEMY *const enemy)
{
    if (enemy->flags.halted) {
        return true;
    }
    return enemy->flags.halted_by_bomb
        && (M_IsBombing() || g_Player->state.value != PLAYER_ALIVE);
}

// Runs the script, the moves, the contacts and the damage of enemy.
// Returns false once it is gone; sets *hit to whether it took damage and
// *by_bomb to whether the bomb hit it.
static bool M_UpdateLiving(
    ENEMY *const enemy, bool *const hit, bool *const by_bomb)
{
    if (enemy->flags.follows_youkai) {
        M_UpdateYoukai(enemy);
    }
    if (!M_RunScript(enemy)) {
        return false;
    }
    M_StepSprites(enemy);
    *by_bomb = M_IsBombing();
    if (enemy->flags.hidden || enemy->flags.hidden_by_bomb
        || enemy->flags.youkai
        || (enemy->flags.intangible_during_bomb && M_IsBombing())) {
        return true;
    }
    if (enemy->flags.shootable) {
        M_CheckContacts(enemy);
    }
    enemy->last_damage = 0;
    if (enemy->flags.hit_by_shots) {
        *hit = M_TakeDamage(enemy, by_bomb);
    }
    return true;
}

// Ends an update of enemy: the hit flash, the boss bar and marker, the
// orbits, the timers and the draw list.
static void M_FinishUpdate(ENEMY *const enemy, const bool hit)
{
    M_UpdateHitFlash(enemy, hit);
    if (enemy->flags.boss) {
        M_UpdateBoss(enemy);
    }
    M_MoveOrbits(enemy);
    Timer_TickAt(&enemy->callbacks.timer, GameTime_GetSpeed());
    if (enemy->invulnerable_timer.current > 0) {
        Timer_SubAt(&enemy->invulnerable_timer, 1, GameTime_GetSpeed());
    }
    if (!enemy->flags.hidden && enemy->flags.active) {
        ASSERT(enemy->draw_list < ENEMY_DRAW_LIST_COUNT);
        enemy->next_drawn = m_Enemies.draw_lists[enemy->draw_list];
        m_Enemies.draw_lists[enemy->draw_list] = enemy;
    }
}

static void M_UpdateEnemy(ENEMY *const enemy, const int32_t slot)
{
    bool hit = false;
    if (enemy->flags.released) {
        M_UpdateAbsPos(enemy);
        M_Die(enemy, slot, false);
        M_FinishUpdate(enemy, hit);
        return;
    }
    m_Enemies.active_count++;
    if (M_IsHalted(enemy)) {
        Timer_SubAt(&enemy->callbacks.timer, 1, GameTime_GetSpeed());
        M_FinishUpdate(enemy, hit);
        return;
    }
    bool by_bomb = false;
    if (!M_UpdateLiving(enemy, &hit, &by_bomb)) {
        return;
    }
    if (enemy->flags.has_died && enemy->life > 0) {
        enemy->flags.has_died = false;
    }
    if (enemy->life <= 0 && !enemy->flags.has_died && !enemy->flags.undying) {
        M_Die(enemy, slot, by_bomb);
    }
    M_FinishUpdate(enemy, hit);
}

static void M_AddRankOverTime(void)
{
    if (Gui_IsMsgRunning()) {
        return;
    }
    const int32_t lives = (int32_t)g_Session->player.lives;
    const int32_t period = M_RANK_PERIOD - lives * M_RANK_PERIOD_PER_LIFE;
    if (Timer_HasTicked(&m_Enemies.frames)
        && m_Enemies.frames.current % period == 0) {
        Session_AddRank(M_RANK_STEP);
    }
}

// Lets the shots hit bosses[0] anywhere in the play area, while
// boss_hit_anywhere is set: the hits only fill its time orb damage.
static void M_HitAnywhere(void)
{
    ENEMY *const boss = m_Enemies.bosses[0];
    if (!g_Session->fight.boss_hit_anywhere || boss == nullptr) {
        return;
    }
    const VEC3 size = { M_PLAY_AREA_WIDTH, M_PLAY_AREA_HEIGHT, 0.0f };
    const VEC3 center = Vec3_Scale(size, 0.5f);
    bool by_bomb = false;
    Player_CalcDamage(center, size, &boss->time_orb_damage, &by_bomb);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (!Gui_IsMsgRunning()) {
        Session_AddProgressFrames(1);
    }
    if (g_Session->fight.deathbomb_freeze) {
        return CHAIN_CONTINUE;
    }
    M_HitAnywhere();
    M_AddRankOverTime();
    for (int32_t i = 0; i < ENEMY_DRAW_LIST_COUNT; i++) {
        m_Enemies.draw_lists[i] = nullptr;
    }
    const int32_t timelines = EnemyEcl_GetTimelineCount();
    ASSERT(timelines <= ECL_TIMELINE_COUNT);
    for (int32_t i = 0; i < timelines; i++) {
        M_RunTimeline(i);
    }
    m_Enemies.active_count = 0;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.enemies[i];
        if (enemy->flags.active) {
            M_UpdateEnemy(enemy, i);
        } else if (g_Player->homing_enemy == enemy) {
            Player_SetHomingEnemy(nullptr);
        }
    }
    Timer_TickAt(&m_Enemies.frames, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

// Returns the lower of angles a and b plus the fraction t of the shorter of
// their direct and wrapped distances.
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

// Moves vm to pos plus offset in the play area, at depth z.
static void M_Place(
    ANM_VM *const vm, const VEC3 pos, const VEC3 offset, const float z)
{
    vm->pos = Vec3_Add(pos, offset);
    vm->pos.z = z;
    vm->pos.x = g_Playfield->area.x + vm->pos.x;
    vm->pos.y = g_Playfield->area.y + vm->pos.y;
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
    M_Place(vm, enemy->move.abs_pos, offset, 0.3f);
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
        M_Place(vm, box->pos, vm->pos_offset, 0.3f);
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
    // The play area's corner is fixed at 32, 16, whatever the shake does.
    out[0] = (ANM_STRIP_VERTEX) {
        {
            cosine * width - sine * height + 32.0f + pos.x,
            sine * width + cosine * height + 16.0f + pos.y,
            pos.z,
        },
        pair_color,
        { u, sprite->v0 + vm->uv_scroll_y },
    };
    out[1] = (ANM_STRIP_VERTEX) {
        {
            cosine * width + sine * height + 32.0f + pos.x,
            sine * width - cosine * height + 16.0f + pos.y,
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
    M_Place(vm, enemy->move.abs_pos, vm->pos_offset, 0.25f);
    if (enemy->trail.flags != 0) {
        M_DrawTrail(enemy, draw);
    }
    if ((enemy->trail.flags & ENEMY_TRAIL_HIDE_HEAD) == 0
        && !enemy->flags.hidden_by_bomb) {
        Anm_Draw(vm, draw);
    }
    M_DrawExtraSprite(enemy, &enemy->vms[1], -enemy->move.angle, draw);
}

static void M_DrawLists(const int32_t first)
{
    ANM_DRAW draw = Playfield_GetDraw();
    for (int32_t i = first; i < first + 2; i++) {
        for (ENEMY *enemy = m_Enemies.draw_lists[i]; enemy != nullptr;
             enemy = enemy->next_drawn) {
            M_DrawEnemy(enemy, &draw);
        }
    }
}

static CHAIN_STATUS M_DrawLow(void *const arg)
{
    M_DrawLists(ENEMY_DRAW_LOW);
    return CHAIN_CONTINUE;
}

// Draws the high lists, in red during the deathbomb freeze.
static CHAIN_STATUS M_DrawHigh(void *const arg)
{
    const bool freeze = g_Session->fight.deathbomb_freeze;
    if (freeze) {
        Anm_SetColorModulation(M_FREEZE_MODULATION);
    }
    M_DrawLists(ENEMY_DRAW_HIGH);
    if (freeze) {
        Anm_ResetColorModulation();
    }
    return CHAIN_CONTINUE;
}

static void M_HideBossMarkers(void)
{
    for (int32_t i = 0; i < ASCII_BOSS_MARKER_COUNT; i++) {
        Ascii_MoveBossMarker(i, (VEC3) { M_NOWHERE, M_NOWHERE, M_NOWHERE });
    }
}

static const char *M_GetStageAnmPath(void)
{
    const int32_t stage = g_Session->run.stage;
    ASSERT(stage >= 0 && stage < STAGE_COUNT);
    const int32_t card = g_Session->run.practice_spell_card;
    if (g_Session->run.in_spell_card_practice
        && card >= SPELL_CARD_FIRST_LAST_WORD) {
        ASSERT(card < SPELL_CARD_COUNT);
        return m_LastWordAnmPaths[card - SPELL_CARD_FIRST_LAST_WORD];
    }
    return m_StageAnmPaths[stage];
}

static RESULT M_Added(void *const arg)
{
    MUST(Anm_Load(M_ANM_SLOT, "enemy.anm", ENEMY_FIRST_SCRIPT));
    MUST(Anm_Load(
        M_STAGE_ANM_SLOT, M_GetStageAnmPath(), ENEMY_STAGE_FIRST_SCRIPT));
    MUST(EnemyEcl_Load());
    m_Enemies.drops.counter = Random_U16InRange(3);
    m_Enemies.drops.index = Random_U16InRange(8);
    M_HideBossMarkers();
    return OK;
}

static void M_Deleted(void *const arg)
{
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        Enemy_FreeThreads(&m_Enemies.enemies[i]);
    }
    Anm_Free(M_STAGE_ANM_SLOT);
    Anm_Free(M_ANM_SLOT);
    EnemyEcl_Free();
    M_HideBossMarkers();
}

RESULT EnemyPool_Register(void)
{
    M_Reset();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawLowElem, M_DrawLow, nullptr);
    MUST(Chain_AddDraw(&m_DrawLowElem, M_DRAW_PRIORITY_LOW));
    Chain_InitElem(&m_DrawHighElem, M_DrawHigh, nullptr);
    return Chain_AddDraw(&m_DrawHighElem, M_DRAW_PRIORITY_HIGH);
}

void EnemyPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawLowElem);
    Chain_Remove(&m_DrawHighElem);
}

static void M_RenewPresentation(ENEMY *const enemy)
{
    Anm_RenewPresentation(&enemy->vm);
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        Anm_RenewPresentation(&enemy->vms[i]);
    }
}

// Takes the first free slot from the template, or nullptr when none is
// free.
static ENEMY *M_TakeSlot(void)
{
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.enemies[i];
        if (!enemy->flags.active) {
            *enemy = m_Template;
            enemy->index = i;
            enemy->time_orb_damage = g_Player->damage_per_time_orb;
            M_RenewPresentation(enemy);
            return enemy;
        }
    }
    return nullptr;
}

static ENEMY *M_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const bool mirrored, const ECL_VARS *const vars)
{
    ENEMY *const enemy = M_TakeSlot();
    m_Enemies.spawn_failed = enemy == nullptr;
    if (enemy == nullptr) {
        return &m_Spare;
    }
    enemy->flags.mirrored = mirrored;
    if (life >= 0) {
        enemy->life = life;
    }
    enemy->move.pos = pos;
    EnemyEcl_StartSub(&enemy->script.state, (int16_t)sub);
    if (vars != nullptr) {
        enemy->script.state.vars = *vars;
    }
    if (EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
        enemy->flags.active = false;
        m_Enemies.spawn_failed = true;
        return enemy;
    }
    enemy->color = enemy->vm.color;
    enemy->death.item = (int8_t)item;
    if (vars != nullptr && life >= 0) {
        enemy->life = life;
    }
    if (score >= 0) {
        enemy->score = score;
    }
    enemy->max_life = enemy->life;
    enemy->callbacks.phase_life = enemy->max_life;
    return enemy;
}

ENEMY *EnemyPool_Spawn(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const bool mirrored)
{
    return M_Spawn(sub, pos, life, item, score, mirrored, nullptr);
}

ENEMY *EnemyPool_SpawnWithVars(
    const int32_t sub, const VEC3 pos, const int32_t life, const int32_t item,
    const int32_t score, const ECL_VARS *const vars)
{
    ASSERT(vars != nullptr);
    return M_Spawn(sub, pos, life, item, score, false, vars);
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
    for (int32_t i = 0; i < enemy->orbits.count; i++) {
        if (enemy->orbits.effects[i] == nullptr) {
            continue;
        }
        enemy->orbits.effects[i]->fade_out = true;
        enemy->orbits.effects[i] = nullptr;
    }
    enemy->orbits.count = 0;
}

void Enemy_FreeThreads(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ECL_THREAD_COUNT; i++) {
        if (enemy->script.threads[i] != nullptr) {
            Mem_Free(enemy->script.threads[i]);
            enemy->script.threads[i] = nullptr;
        }
    }
}

void Enemy_Despawn(ENEMY *const enemy)
{
    Enemy_ReleaseFollowers(enemy, false);
    if (enemy->flags.death == ENEMY_DEATH_REMOVE) {
        enemy->flags.active = false;
    }
    if (enemy->flags.boss && enemy->boss_index < ASCII_BOSS_MARKER_COUNT) {
        Gui_HideBoss();
        Ascii_InterruptBossMarker(enemy->boss_index, 2);
        Ascii_MoveBossMarker(
            enemy->boss_index, (VEC3) { M_NOWHERE, M_NOWHERE, 0.0f });
    }
    if (enemy->orbits.count != 0) {
        Enemy_FadeOutOrbits(enemy);
    }
    if (enemy->flags.boss) {
        EnemyPool_AssignBoss(enemy->boss_index, nullptr);
        if (enemy->boss_index < ASCII_BOSS_MARKER_COUNT) {
            enemy->flags.boss = false;
        }
    }
    M_EndAttachedEffect(enemy);
    M_ClearCallbacks(enemy);
    Enemy_FreeThreads(enemy);
    if (g_Player->homing_enemy == enemy) {
        Player_SetHomingEnemy(nullptr);
    }
}

// Bursts the time orbs of a follower collected as its leader goes, count
// counting the followers.
static void M_CollectFollower(
    const ENEMY *const leader, ENEMY *const follower, int32_t *const count,
    const uint32_t tint, const int32_t k)
{
    int32_t orbs = 0;
    if (Session_IsSoloYoukai()) {
        orbs = *count >= 10 ? 26 : *count * 2 + 6;
    } else if (Session_IsSoloHuman()) {
        orbs = *count >= 4 ? 40 : *count * 6 + 16;
    } else {
        orbs = *count >= 8 ? 26 : *count * 2 + 10;
    }
    if (M_IsBombing()) {
        *count /= 3;
    }
    Ascii_AddNumberPopup(follower->move.abs_pos, *count, 0, tint);
    M_UpdateAbsPos(follower);
    const VEC3 pos = follower->move.abs_pos;
    const int32_t area =
        leader->flags.boss ? ITEM_TIME_ORB : ITEM_TWO_TIME_ORBS;
    Player_AddHitAreaCircle(pos, M_FOLLOWER_AREA_RADIUS, 2.0f, 8, area);
    for (int32_t i = 0; i < orbs; i++) {
        const VEC3 at = M_RandomAround(pos, (float)orbs * 2.0f);
        ItemPool_Spawn(at, ITEM_TIME_ORB, ITEM_RISING);
    }
    if (!M_AnyBoss() || M_InSpellCard()) {
        follower->death.item = ITEM_POWER_POINT;
        M_DropItems(follower, false);
    }
    Sound_PlayEffectAt(k % 2 + SOUND_EFFECT_ENEMY_DEATH_0, pos.x);
}

static uint32_t M_FollowerTint(const int32_t count)
{
    if (count < 2) {
        return COLOR_WHITE;
    }
    if (count < 6) {
        return COLOR_ARGB(0xff, 0xff, 0xff, 0xd0);
    }
    if (count < 10) {
        return COLOR_ARGB(0xff, 0xff, 0xff, 0xb0);
    }
    return COLOR_ARGB(0xff, 0xff, 0xff, 0x80);
}

// Lets the followers of leader go, collecting them with collect.
static void M_ReleaseList(ENEMY *const leader, const bool collect)
{
    int32_t count = M_CountFollowers(leader);
    if (count == 0) {
        return;
    }
    const uint32_t tint = M_FollowerTint(count);
    ENEMY *follower = leader->followers.next;
    for (int32_t k = 0; follower != nullptr; k++) {
        if (follower->flags.pos_relative_to_leader) {
            follower->move.origin = leader->move.pos;
        }
        ENEMY *const next = follower->followers.next;
        follower->flags.released = true;
        follower->followers.leader = nullptr;
        follower->followers.next = nullptr;
        follower->followers.prev = nullptr;
        if (collect) {
            M_CollectFollower(leader, follower, &count, tint, k);
        }
        follower->death.power_items = 0;
        follower->death.point_items = 0;
        follower->death.item = -2;
        follower = next;
    }
    if (!collect) {
        return;
    }
    const VEC3 pos = leader->move.abs_pos;
    Ascii_SetScale(2.0f, 2.0f);
    Ascii_AddNumberPopup(pos, leader->followers.count, 0, M_LEADER_POPUP_COLOR);
    Ascii_SetScale(1.0f, 1.0f);
    for (int32_t i = 0; i < leader->followers.count * 2; i++) {
        ItemPool_Spawn(M_RandomAround(pos, 128.0f), ITEM_TIME_ORB, ITEM_HOMING);
    }
    Player_AddHitAreaCircle(
        pos, M_FOLLOWER_AREA_RADIUS, 1.0f, 16, ITEM_TIME_ORB);
    ItemPool_HoldGauge(0);
}

void Enemy_ReleaseFollowers(ENEMY *const enemy, const bool collect)
{
    M_ReleaseList(enemy, collect);
    if (M_IsFollower(enemy) && collect) {
        Session_AddGauge(-g_Session->gauge.value / 12, false);
        Player_HoldGaugeDrift();
        ItemPool_HoldGauge(M_FOLLOWER_GAUGE_HOLD);
        M_UpdateAbsPos(enemy);
        Ascii_AddNumberPopup(enemy->move.abs_pos, 1, 0, COLOR_WHITE);
        ItemPool_Spawn(enemy->move.abs_pos, ITEM_TIME_ORB, ITEM_HOMING);
        enemy->death.power_items = 0;
        enemy->death.point_items = 0;
        enemy->death.item = -2;
    }
    Enemy_LeaveFollowers(enemy);
}

void Enemy_LeaveFollowers(ENEMY *const enemy)
{
    if (M_IsFollower(enemy)) {
        ENEMY *const next = enemy->followers.next;
        enemy->followers.prev->followers.next = next;
        if (next != nullptr) {
            next->followers.prev = enemy->followers.prev;
        }
        enemy->followers.leader = nullptr;
    }
    enemy->followers.next = nullptr;
    enemy->followers.prev = nullptr;
}

// Drops a homing ITEM_STAR at pos and pops *bonus, then grows it.
static int32_t M_PopBonus(
    const VEC3 pos, int32_t *const bonus, const int32_t max_bonus)
{
    const int32_t popped = *bonus;
    ItemPool_Spawn(pos, ITEM_STAR, ITEM_HOMING);
    Ascii_AddPopup(pos, popped, popped >= max_bonus ? M_YELLOW : COLOR_WHITE);
    *bonus += M_CLEAR_BONUS_STEP;
    if (*bonus > max_bonus) {
        *bonus = max_bonus;
    }
    return popped;
}

int32_t EnemyPool_ClearForBonus(const int32_t max_bonus, const int32_t start)
{
    int32_t total = start;
    // Starts at 2000 even when max_bonus is lower.
    int32_t bonus = M_CLEAR_BONUS_START;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.enemies[i];
        if (!enemy->flags.active || enemy->flags.boss || enemy->flags.undying) {
            continue;
        }
        enemy->life = 0;
        if (enemy->flags.grazeable) {
            M_UpdateAbsPos(enemy);
            total += M_PopBonus(enemy->move.abs_pos, &bonus, max_bonus);
            if (enemy->trail.flags != 0) {
                for (int32_t j = 0; j < enemy->trail.count;
                     j += M_GRAZE_PERIOD) {
                    total += M_PopBonus(
                        enemy->trail.boxes[j].pos, &bonus, max_bonus);
                }
            }
        }
        Enemy_LeaveFollowers(enemy);
        if (enemy->script.death_sub >= 0) {
            M_StartDeathSub(enemy);
        }
    }
    return total;
}

void EnemyPool_HoldSpawns(const bool hold)
{
    m_Enemies.hold_spawns = hold;
}

void EnemyPool_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    m_Enemies.bosses[index] = enemy;
    Session_SetBoss(M_AnyBoss());
}
