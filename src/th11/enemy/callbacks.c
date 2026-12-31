#include "th11/enemy/callbacks.h"

#include "th11/angle.h"
#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/d3dx.h"
#include "th11/enemy/ecl/file.h"
#include "th11/laser_pool.h"
#include "th11/player/character.h"
#include "th11/player/movement.h"
#include "th11/playfield.h"
#include "th11/render.h"

#include "core/base/log.h"
#include "core/math/common.h"
#include "core/math/vec.h"
#include "core/math/x87.h"

#include <string.h>

// Deals enough damage to kill any marked enemy.
#define M_MARKED_DAMAGE 99999

// Names the I variable (ecl/vars.h) that tells a marked enemy's script to
// start its attack.
#define M_ACTIVATED_VAR 1

// Names the I variable that makes the reversal field pull the player in
// when it is 1.
#define M_REVERSE_PULL_VAR 0

// Names the F variable that holds the reversal field's diameter.
#define M_REVERSE_DIAMETER_VAR 0

// Names the F variable that holds the reversal field's speed.
#define M_REVERSE_SPEED_VAR 3

// Names the bullet.anm script of the bullets that hatch enemies.
#define M_HATCH_SCRIPT 64

// Names the subroutine of the enemies that hatch from bullets.
#define M_HATCH_SUB "MBossCard2_at2"

// Holds the life of the enemies that hatch from bullets.
#define M_HATCH_LIFE 10

// Holds the score of the enemies that hatch from bullets.
#define M_HATCH_SCORE 10

// Holds the main drop of the enemies that hatch from bullets, which names
// no ITEM_TYPE.
#define M_HATCH_ITEM -2

// Names the I variable that holds the color of the bullets a beam clears.
#define M_BEAM_COLOR_VAR 0

// Names the I variable that holds the frames between a beam's shots.
#define M_BEAM_PERIOD_VAR 1

// Names the F variable that holds the beam's angle.
#define M_BEAM_ANGLE_VAR 0

// Names the F variable that holds the beam's length.
#define M_BEAM_LENGTH_VAR 1

// Holds the squared distance, 24 pixels, within which the player makes the
// beam fire more often.
#define M_BEAM_NEAR_DISTANCE_SQUARED 576.0f

// Names the frame of the period on which the beam first fires again
// while the player is near its end.
#define M_BEAM_NEAR_PHASE_1 3

// Names the frame of the period on which it fires the second time.
#define M_BEAM_NEAR_PHASE_2 6

// Names the bullet.anm script of the bullets that relay shots.
#define M_RELAY_SCRIPT 191

// Names the I variable that holds the frames between relayed shots.
#define M_RELAY_PERIOD_VAR 1

// Names the primary composite's interrupt that the bullet field queues.
#define M_CONVERT_QUEUED_INTERRUPT 3

// Names the primary composite's interrupt that the bullet field runs.
#define M_CONVERT_RUN_INTERRUPT 2

// Names the F variable that holds the angle of the field bullets of
// colors 1 and 6.
#define M_CONVERT_PAIRED_ANGLE_VAR 0

// Names the F variable that holds the angle of the other field bullets.
#define M_CONVERT_OTHER_ANGLE_VAR 1

// Names the F variable that holds how far from its angle a bullet turns
// into a field bullet.
#define M_CONVERT_WIDTH_VAR 2

// Splits the arc into this many steps; a sample sits in the middle of
// each.
#define M_ARC_STEPS 32

// Counts the damage samples, which leave out the last step.
#define M_ARC_DAMAGE_SAMPLES 31

// Holds the arc's span at no life left.
#define M_ARC_MIN_SPAN MATH_PI_RATIO(1, 8)

// Holds what a full life adds to the arc's span.
#define M_ARC_LIFE_SPAN MATH_PI_RATIO(15, 8)

// Holds the size of the box that each damage sample tests.
#define M_ARC_DAMAGE_SIZE 16.0f

// Holds the width of each contact box across the arc.
#define M_ARC_CONTACT_WIDTH 12.0f

// Holds the length of each contact box along the arc at no life left.
#define M_ARC_CONTACT_MIN_LENGTH 4.0

// Holds what a full life adds to that length.
#define M_ARC_CONTACT_LIFE_LENGTH 16.0

// Runs action on every enemy with ENEMY_FLAG_MARKED.
static void M_ForMarked(void (*const action)(ENEMY *enemy))
{
    for (ENEMY *enemy = g_EnemyPool->first; enemy != nullptr;
         enemy = enemy->next) {
        if ((enemy->flags & ENEMY_FLAG_MARKED) != 0) {
            action(enemy);
        }
    }
}

static void M_KillOne(ENEMY *const enemy)
{
    Enemy_Damage(enemy, M_MARKED_DAMAGE);
}

static void M_ActivateOne(ENEMY *const enemy)
{
    enemy->int_vars[M_ACTIVATED_VAR] = 1;
}

// Hands enemy over to EnemyPool_KillAll, which ENEMY_FLAG_SWEPT lets kill
// it.
static void M_ReleaseOne(ENEMY *const enemy)
{
    enemy->flags =
        (enemy->flags & ~(uint32_t)ENEMY_FLAG_MARKED) | ENEMY_FLAG_SWEPT;
}

// Turns the waiting beams by the step in enemy's first F variable.
static bool M_AimWaitingLasers(ENEMY *const enemy)
{
    LaserPool_AdjustWaitingAim(enemy->float_vars[0]);
    return false;
}

// Kills every marked enemy through its life.
static bool M_DamageMarked([[maybe_unused]] ENEMY *const enemy)
{
    M_ForMarked(M_KillOne);
    return false;
}

// Starts the attack of every marked enemy.
static bool M_ActivateMarked([[maybe_unused]] ENEMY *const enemy)
{
    M_ForMarked(M_ActivateOne);
    return false;
}

// Lets the next sweep kill every marked enemy.
static bool M_ReleaseMarked([[maybe_unused]] ENEMY *const enemy)
{
    M_ForMarked(M_ReleaseOne);
    return false;
}

// Pulls the player toward enemy at the field's speed if asked, then sends
// the field's bullets back and cancels those inside it.
static bool M_ReverseBullets(ENEMY *const enemy)
{
    const float speed = enemy->float_vars[M_REVERSE_SPEED_VAR];
    if (enemy->int_vars[M_REVERSE_PULL_VAR] == 1) {
        PLAYER_MOVEMENT *const movement = Player_GetMovement();
        const VEC3 player = movement->pos;
        VEC3 direction = Vec3_Sub(enemy->final.pos, player);
        direction.z = 0.0f;
        direction = Vec3_Scale(D3dx_Vec3Normalize(direction), speed);
        Player_PlaceMovement(movement, Vec3_Add(direction, player));
    }
    BulletPool_Reverse(
        enemy->final.pos, speed, enemy->float_vars[M_REVERSE_DIAMETER_VAR]);
    return false;
}

// Spawns an enemy running M_HATCH_SUB on each flying harmful bullet that
// M_HATCH_SCRIPT draws, handing it enemy's variables. Without that
// subroutine nothing hatches, as a call to a missing one runs nothing.
static bool M_SpawnFromBullets(ENEMY *const enemy)
{
    const int32_t sub = EnemyEcl_FindSub(M_HATCH_SUB);
    if (sub < 0) {
        return false;
    }
    ENEMY_SPAWN spawn = {
        .life = M_HATCH_LIFE,
        .score = M_HATCH_SCORE,
        .item = M_HATCH_ITEM,
    };
    memcpy(spawn.int_vars, enemy->int_vars, sizeof(spawn.int_vars));
    memcpy(spawn.float_vars, enemy->float_vars, sizeof(spawn.float_vars));
    const BULLET *bullet = BulletPool_NextOfScript(nullptr, M_HATCH_SCRIPT);
    while (bullet != nullptr) {
        spawn.pos = bullet->pos;
        EnemyPool_Spawn(&spawn, sub);
        bullet = BulletPool_NextOfScript(bullet, M_HATCH_SCRIPT);
    }
    return false;
}

// Fires enemy's shooter as ECL's shots do, within its shot range.
static void M_Fire(ENEMY *const enemy, const int32_t shooter)
{
    BulletPool_SetSpawnDistanceSquared(enemy->shot_range_squared);
    BulletPool_FirePattern(&enemy->shooters[shooter]);
    BulletPool_SetSpawnDistanceSquared(0.0f);
}

// Returns the point length away from enemy at angle.
static VEC3 M_BeamEnd(
    const ENEMY *const enemy, const float angle, const float length)
{
    VEC3 offset = {};
    X87_SinCosScale(angle, length, &offset.x, &offset.y);
    return Vec3_Add(enemy->final.pos, offset);
}

// Returns extent over the cosine of reflected, as the original rounds it.
static float M_BeamReach(const double extent, const float reflected)
{
    return (float)(extent / X87_Cos(reflected));
}

// Returns end, or when it lies past an edge of the player area, the point
// on that edge where the beam from enemy at angle stops.
static VEC3 M_BeamClip(
    const ENEMY *const enemy, const float angle, const VEC3 end)
{
    // The original works out each length from a reflected angle and a
    // reach from the middle of the play area, wherever the enemy is.
    const PLAY_RECT *const area = &g_Playfield->player_area;
    const float middle = g_Playfield->area.height / 2.0f;
    const float right = area->x + area->width;
    const float bottom = area->y + area->height;
    if (end.x >= right) {
        return M_BeamEnd(enemy, angle, M_BeamReach(right, angle));
    }
    if (end.x <= area->x) {
        const double pi = MATH_PI;
        const float reflected =
            angle > 0.0f ? (float)(pi - angle) : (float)(pi + angle);
        return M_BeamEnd(enemy, angle, M_BeamReach(-area->x, reflected));
    }
    if (end.y <= area->y) {
        const float reflected = (float)(angle + (double)MATH_HALF_PI);
        const float reach = middle - area->y;
        return M_BeamEnd(enemy, angle, M_BeamReach(reach, reflected));
    }
    if (bottom <= end.y) {
        const float reflected = (float)(angle - (double)MATH_HALF_PI);
        const float reach = bottom - middle;
        return M_BeamEnd(enemy, angle, M_BeamReach(reach, reflected));
    }
    return end;
}

// Fires shooter 0 from the end of the beam every period frames, and twice
// more when the player is near that end, then clears the bullets of the
// beam's color on the beam.
static bool M_BeamField(ENEMY *const enemy)
{
    const float angle = enemy->float_vars[M_BEAM_ANGLE_VAR];
    const float length = enemy->float_vars[M_BEAM_LENGTH_VAR];
    const VEC3 end = M_BeamClip(enemy, angle, M_BeamEnd(enemy, angle, length));
    enemy->shooters[0].pos = end;

    const int32_t phase =
        enemy->timer.current % enemy->int_vars[M_BEAM_PERIOD_VAR];
    const VEC3 player = Player_GetMovement()->pos;
    const float dx = end.x - player.x;
    const float dy = end.y - player.y;
    const bool near = dx * dx + dy * dy < M_BEAM_NEAR_DISTANCE_SQUARED;
    const bool again =
        phase == M_BEAM_NEAR_PHASE_1 || phase == M_BEAM_NEAR_PHASE_2;
    if (phase == 0 || (near && again)) {
        M_Fire(enemy, 0);
    }

    const int16_t color = (int16_t)enemy->int_vars[M_BEAM_COLOR_VAR];
    BulletPool_ClearBeam(enemy->final.pos, angle, color);
    return false;
}

// Fires shooter 1 from each flying harmful bullet that M_RELAY_SCRIPT
// draws, every period frames.
static bool M_RelayField(ENEMY *const enemy)
{
    if (enemy->timer.current % enemy->int_vars[M_RELAY_PERIOD_VAR] != 0) {
        return false;
    }
    const VEC2 offset = enemy->shot_offsets[1];
    const BULLET *bullet = BulletPool_NextOfScript(nullptr, M_RELAY_SCRIPT);
    while (bullet != nullptr) {
        const VEC3 pos = bullet->pos;
        enemy->shooters[1].pos =
            (VEC3) { pos.x + offset.x, pos.y + offset.y, pos.z };
        M_Fire(enemy, 1);
        bullet = BulletPool_NextOfScript(bullet, M_RELAY_SCRIPT);
    }
    return false;
}

// Queues M_CONVERT_QUEUED_INTERRUPT on the primary composite.
static bool M_QueueFieldEvent([[maybe_unused]] ENEMY *const enemy)
{
    Render_InterruptPrimary(M_CONVERT_QUEUED_INTERRUPT);
    return false;
}

// Steps the primary composite, then turns the bullets inside enemy's
// ripple into field bullets and those outside it back.
static bool M_RadialConversion(ENEMY *const enemy)
{
    Render_StepPrimary();
    BulletPool_ConvertRadial(enemy->final.pos, enemy->ripple.radius);
    return false;
}

// Sends M_CONVERT_RUN_INTERRUPT to the primary composite and steps it.
static bool M_RunFieldEvent([[maybe_unused]] ENEMY *const enemy)
{
    Render_InterruptPrimary(M_CONVERT_RUN_INTERRUPT);
    Render_StepPrimary();
    return false;
}

// Steps the primary composite, then turns the bullets flying near the
// field's angles into field bullets and the others back.
static bool M_AngularConversion(ENEMY *const enemy)
{
    Render_StepPrimary();
    BulletPool_ConvertAngular(
        enemy->float_vars[M_CONVERT_PAIRED_ANGLE_VAR],
        enemy->float_vars[M_CONVERT_OTHER_ANGLE_VAR],
        enemy->float_vars[M_CONVERT_WIDTH_VAR]);
    return false;
}

// Holds the update hooks that ECL names, by ENEMY_UPDATE_HOOK_ID.
static const ENEMY_UPDATE_HOOK m_UpdateHooks[ENEMY_UPDATE_HOOK_COUNT] = {
    [ENEMY_UPDATE_NONE] = nullptr,
    [ENEMY_UPDATE_AIM_WAITING_LASERS] = M_AimWaitingLasers,
    [ENEMY_UPDATE_DAMAGE_MARKED] = M_DamageMarked,
    [ENEMY_UPDATE_ACTIVATE_MARKED] = M_ActivateMarked,
    [ENEMY_UPDATE_RELEASE_MARKED] = M_ReleaseMarked,
    [ENEMY_UPDATE_REVERSE_BULLETS] = M_ReverseBullets,
    [ENEMY_UPDATE_SPAWN_FROM_BULLETS] = M_SpawnFromBullets,
    [ENEMY_UPDATE_BEAM_FIELD] = M_BeamField,
    [ENEMY_UPDATE_RELAY_FIELD] = M_RelayField,
    [ENEMY_UPDATE_QUEUE_FIELD_EVENT] = M_QueueFieldEvent,
    [ENEMY_UPDATE_RADIAL_CONVERSION] = M_RadialConversion,
    [ENEMY_UPDATE_RUN_FIELD_EVENT] = M_RunFieldEvent,
    [ENEMY_UPDATE_ANGULAR_CONVERSION] = M_AngularConversion,
};

// Returns the angle of the first sample, half of one step past the start
// of the arc. Sprite 0's rotation holds the arc: z its middle and x its span.
static float M_ArcStart(const ANM_VM *const vm)
{
    const double span = vm->rotation.x;
    return Angle_Normalize(
        (float)(vm->rotation.z - span / 2 + span / (2 * M_ARC_STEPS)));
}

// Returns the angle one step past angle.
static float M_ArcNext(const ANM_VM *const vm, const float angle)
{
    const float step = (float)(vm->rotation.x / M_ARC_STEPS);
    return Angle_Normalize(angle + step);
}

// Returns the point at angle on the arc of radius scale_y around the enemy.
static VEC3 M_ArcPoint(
    const ENEMY *const enemy, const ANM_VM *const vm, const float angle)
{
    VEC3 offset = { 0.0f, 0.0f, 0.0f };
    X87_SinCosScale(angle, vm->scale_y, &offset.x, &offset.y);
    return Vec3_Add(enemy->final.pos, offset);
}

// Widens the arc with the life left, then sums the damage of boxes along
// it.
static int32_t M_ArcDamage(ENEMY *const enemy)
{
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    if (vm == nullptr) {
        enemy->sprites[0] = 0;
        return 0;
    }
    const double span = enemy->life * (double)M_ARC_LIFE_SPAN / enemy->max_life;
    vm->rotation.x = (float)(span + (double)M_ARC_MIN_SPAN);
    vm->rotation_changed = true;
    const VEC2 size = { M_ARC_DAMAGE_SIZE, M_ARC_DAMAGE_SIZE };
    float angle = M_ArcStart(vm);
    int32_t damage = 0;
    for (int32_t i = 0; i < M_ARC_DAMAGE_SAMPLES; i++) {
        const int32_t sample =
            Enemy_SampleDamage(M_ArcPoint(enemy, vm, angle), size);
        // Huge sums wrap around 32 bits instead of overflowing.
        damage = (int32_t)((uint32_t)damage + (uint32_t)sample);
        angle = M_ArcNext(vm, angle);
    }
    return Player_CapDamage(damage);
}

// Returns whether the box of half at center misses the box centered on
// the origin, width across the arc in x and length along it in y.
static bool M_Separated(
    const VEC3 center, const VEC3 half, const float width, const float length)
{
    return center.x - half.x > width * 0.5 || center.y - half.y > length * 0.5
        || center.x + half.x < -width * 0.5
        || center.y + half.y < -length * 0.5;
}

// Hits the player if its hitbox overlaps the box centered on the arc's
// point at angle, width across the arc and length along it.
static void M_HitPlayer(
    const VEC3 pos, const float angle, const float width, const float length)
{
    const VEC3 delta = Vec3_Sub(g_Player->movement.pos, pos);
    float sine = 0.0f;
    float cosine = 0.0f;
    X87_SinCos(-angle, &sine, &cosine);
    const VEC3 center = {
        delta.x * cosine - sine * delta.y,
        delta.x * sine + delta.y * cosine,
        0.0f,
    };
    if (!M_Separated(center, g_Player->half_size, width, length)) {
        Player_TakeHit();
    }
}

// Tests boxes along the arc against the player. The more life the enemy
// has left, the longer each box is along the arc.
static void M_ArcContact(ENEMY *const enemy)
{
    const ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    if (vm == nullptr) {
        enemy->sprites[0] = 0;
        return;
    }
    const double life_length =
        enemy->life * M_ARC_CONTACT_LIFE_LENGTH / enemy->max_life;
    const float length = (float)(life_length + M_ARC_CONTACT_MIN_LENGTH);
    float angle = M_ArcStart(vm);
    for (int32_t i = 0; i < M_ARC_STEPS; i++) {
        M_HitPlayer(
            M_ArcPoint(enemy, vm, angle), angle, M_ARC_CONTACT_WIDTH, length);
        angle = M_ArcNext(vm, angle);
    }
}

// Holds the damage hooks that ECL names, by ENEMY_DAMAGE_HOOK_ID.
static const ENEMY_DAMAGE_HOOK m_DamageHooks[ENEMY_DAMAGE_HOOK_COUNT] = {
    [ENEMY_DAMAGE_NONE] = nullptr,
    [ENEMY_DAMAGE_ARC] = M_ArcDamage,
};

// Holds the contact hooks that ECL names, by ENEMY_CONTACT_HOOK_ID.
static const ENEMY_CONTACT_HOOK m_ContactHooks[ENEMY_CONTACT_HOOK_COUNT] = {
    [ENEMY_CONTACT_NONE] = nullptr,
    [ENEMY_CONTACT_ARC] = M_ArcContact,
};

// Fails when index names none of the count hooks of kind.
static void M_CheckIndex(
    const char *const kind, const int32_t index, const int32_t count)
{
    if (index < 0 || index >= count) {
        LOG_FATAL("TH11 enemy %s hook %d does not exist", kind, index);
    }
}

ENEMY_UPDATE_HOOK EnemyCallbacks_GetUpdate(const int32_t index)
{
    M_CheckIndex("update", index, ENEMY_UPDATE_HOOK_COUNT);
    return m_UpdateHooks[index];
}

ENEMY_DAMAGE_HOOK EnemyCallbacks_GetDamage(const int32_t index)
{
    M_CheckIndex("damage", index, ENEMY_DAMAGE_HOOK_COUNT);
    return m_DamageHooks[index];
}

ENEMY_CONTACT_HOOK EnemyCallbacks_GetContact(const int32_t index)
{
    M_CheckIndex("contact", index, ENEMY_CONTACT_HOOK_COUNT);
    return m_ContactHooks[index];
}
