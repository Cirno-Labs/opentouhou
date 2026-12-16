#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/bullet_pool.h"
#include "th08/effect_pool.h"
#include "th08/enemy/ecl/vm.h"
#include "th08/enemy/pool.h"
#include "th08/game_time.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/screen_effect.h"
#include "th08/session.h"
#include "th08/spell_card.h"
#include "th08/stage.h"
#include "th08/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/timer.h"

#include <math.h>

#define M_PLAY_WIDTH 384.0f
#define M_TWIN_SLOT 9
#define M_TWIN_SLOT2 10
#define M_TWIN_SPELL_BACKGROUNDS 2
#define M_TWIN_HALF_SIDE 0.70710683f
#define M_TWIN_MASK_VERTICES 10
#define M_TWIN_MASK_Z 0.8f
#define M_TWIN_MIRRORED_Z 0.7f
#define M_TWIN_TURNED_Z 0.6f
#define M_TWIN_MASK_COLOR COLOR_ARGB(0xff, 0x00, 0x00, 0x00)
#define M_TWIN_TINT COLOR_ARGB(0xff, 0xe0, 0xc0, 0xc0)
#define M_PLAY_LEFT 32.0f
#define M_PLAY_TOP 16.0f
#define M_PLAY_RIGHT 416.0f
#define M_PLAY_BOTTOM 464.0f
#define M_BEAM_LENGTH 590.0f
#define M_BEAM_GRAZE_INTERVAL 12
#define M_FORMATION_PULL 0.02f
#define M_NEAR_BULLET_DISTANCE_SQ 4096.0f
#define M_NEAR_BULLET_FRAMES 60
#define M_SPAWN_LIFE 800
#define M_SPAWN_ITEM (-2)
#define M_SPAWN_SCORE 10

// Hold the squares of the three zone bounces: the play area's center,
// with the second variant's squares wider and the third's lower and
// wider still.
static const BULLET_ZONES m_Zones = {
    .inner_min = { 124.117744f, 140.11774f },
    .inner_max = { 259.88226f, 275.88226f },
    .outer_min = { 56.23549f, 72.23549f },
    .outer_max = { 327.76453f, 343.76453f },
    .prev_outer_min_x = 56.23549f,
    .inner_half = 67.882256f,
    .outer_half = 135.76451f,
    .center = { 192.0f, 208.0f },
};

static const BULLET_ZONES m_Zones2 = {
    .inner_min = { 112.80403f, 128.80403f },
    .inner_max = { 271.19595f, 287.19595f },
    .outer_min = { 33.60807f, 49.60807f },
    .outer_max = { 350.39194f, 366.39194f },
    .prev_outer_min_x = 33.60807f,
    .inner_half = 79.19597f,
    .outer_half = 158.39194f,
    .center = { 192.0f, 208.0f },
};

// The original tests the previous position against a left edge of
// -31.100006 instead of -32.
static const BULLET_ZONES m_Zones3 = {
    .inner_min = { 56.23549f, 88.23549f },
    .inner_max = { 327.76453f, 359.76453f },
    .outer_min = { -32.0f, 0.0f },
    .outer_max = { 416.0f, 448.0f },
    .prev_outer_min_x = -31.100006f,
    .inner_half = 135.76451f,
    .outer_half = 224.0f,
    .center = { 192.0f, 224.0f },
};

static ECL_VARS *M_Vars(ENEMY *const enemy)
{
    return &enemy->script.current->vars;
}

static void M_SetRing(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    Ascii_SetRing(vars->ints[0], vars->floats[0]);
}

static void M_Flash(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ScreenEffect_Flash(60, 1, COLOR_WHITE);
}

static void M_BounceOffSides(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    bool bounced = false;
    if (enemy->move.pos.x <= 0.0f || enemy->move.pos.x >= M_PLAY_WIDTH) {
        enemy->move.velocity.x = -enemy->move.velocity.x;
        bounced = true;
    }
    if (enemy->move.velocity.y < vars->floats[7]) {
        enemy->move.velocity.y += vars->floats[6];
        bounced = true;
    }
    if (enemy->move.pos.y < -64.0f) {
        enemy->move.velocity.y = -enemy->move.velocity.y;
        bounced = true;
    } else if (enemy->move.pos.y >= 480.0f) {
        enemy->flags.stays_off_screen = false;
    }
    if (bounced) {
        enemy->move.angle =
            X87_Atan2(enemy->move.velocity.y, enemy->move.velocity.x);
    }
}

// Draws the band between the twin effects' squares, whose half sides are
// their radii over the square root of 2, with the first two spell
// backgrounds again behind a depth mask: the first mirrored both ways, the
// second turning the other way, both tinted.
static void M_DrawTwinEffects(const ANM_DRAW *const draw)
{
    const EFFECT *const first = EffectPool_GetReserved(M_TWIN_SLOT);
    const EFFECT *const second = EffectPool_GetReserved(M_TWIN_SLOT2);
    const float r1 = first->vm.pos.x * M_TWIN_HALF_SIDE;
    const float r2 = second->vm.pos.x * M_TWIN_HALF_SIDE;
    const float x = M_PLAY_LEFT + first->pos.x;
    const float y = M_PLAY_TOP + first->pos.y;
    const VEC2 corners[M_TWIN_MASK_VERTICES] = {
        { x - r1, y - r1 }, { x - r2, y - r2 }, { x + r1, y - r1 },
        { x + r2, y - r2 }, { x + r1, y + r1 }, { x + r2, y + r2 },
        { x - r1, y + r1 }, { x - r2, y + r2 }, { x - r1, y - r1 },
        { x - r2, y - r2 },
    };
    ANM_FAN_VERTEX mask[M_TWIN_MASK_VERTICES];
    for (int32_t i = 0; i < M_TWIN_MASK_VERTICES; i++) {
        mask[i] = (ANM_FAN_VERTEX) {
            .pos = { corners[i].x, corners[i].y, M_TWIN_MASK_Z },
            .color = M_TWIN_MASK_COLOR,
        };
    }
    Anm_DrawColoredStrip(mask, M_TWIN_MASK_VERTICES, draw);

    ANM_DRAW behind = *draw;
    behind.depth_test = GFX_DEPTH_LESS_EQUAL;
    ANM_VM mirrored = g_Stage->spell_background.sprites[0];
    mirrored.scale_x = -mirrored.scale_x;
    mirrored.scale_y = -mirrored.scale_y;
    mirrored.pos = (VEC3) { M_PLAY_RIGHT, M_PLAY_BOTTOM, M_TWIN_MIRRORED_Z };
    mirrored.color = M_TWIN_TINT;
    behind.part = M_TWIN_SPELL_BACKGROUNDS;
    Anm_Draw(&mirrored, &behind);
    ANM_VM turned = g_Stage->spell_background.sprites[1];
    turned.rotation.z = -turned.rotation.z;
    turned.pos.z = M_TWIN_TURNED_Z;
    turned.color = M_TWIN_TINT;
    behind.part = M_TWIN_SPELL_BACKGROUNDS + 1;
    Anm_Draw(&turned, &behind);
}

// Spawns the two effects of type in the reserved slots of the twin
// effects, the second on script, and draws the band between them over the
// spell card background.
static void M_StartTwinEffects(
    const ENEMY *const enemy, const EFFECT_TYPE type, const int32_t script)
{
    EffectPool_SpawnReserved(type, enemy->move.pos, M_TWIN_SLOT, COLOR_WHITE);
    EFFECT *const effect = EffectPool_SpawnReserved(
        type, enemy->move.pos, M_TWIN_SLOT2, COLOR_WHITE);
    Anm_StartScript(&effect->vm, script + EFFECT_FIRST_SCRIPT);
    Stage_SetSpellBackgroundDraw(M_DrawTwinEffects);
}

static void M_StartTwinEffectsA(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_StartTwinEffects(enemy, EFFECT_RING_FULL_NEAR, 0x61);
}

static void M_StartTwinEffectsB(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_StartTwinEffects(enemy, EFFECT_RING_FULL_NEAR + 2, 0x65);
}

static void M_StartTwinEffectsC(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_StartTwinEffects(enemy, EFFECT_RING_FULL_NEAR + 9, 0x63);
}

static void M_EndTwinEffects(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    EffectPool_EndReserved(M_TWIN_SLOT);
    EffectPool_EndReserved(M_TWIN_SLOT2);
    Stage_UseSpellBackgrounds(
        g_Stage->spell_background.offset, M_TWIN_SPELL_BACKGROUNDS);
}

static void M_BounceBullets(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    BulletPool_BounceAtZones(&m_Zones);
}

static void M_BounceBullets2(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    BulletPool_BounceAtZones(&m_Zones2);
}

static void M_BounceBullets3(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    BulletPool_BounceAtZones(&m_Zones3);
}

// Numbers the followers of the leader of enemy that share its ints2[2] in
// their ints2[1], and pulls enemy's circle angle towards its share of the
// circle behind the first of them. ints[5] tells that the count changed,
// ints[6] holds it and ints[7] counts the calls.
static void M_KeepFormation(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ECL_VARS *const vars = M_Vars(enemy);
    const int32_t key = vars->ints2[2];
    ENEMY *member = enemy->followers.leader;
    if (member == nullptr) {
        return;
    }
    const ENEMY *first = nullptr;
    int32_t count = 0;
    while (member->followers.next != nullptr) {
        member = member->followers.next;
        ECL_VARS *const member_vars = &member->script.current->vars;
        if (member_vars->ints2[2] == key) {
            member_vars->ints2[1] = count;
            if (count == 0) {
                first = member;
            }
            count++;
        }
    }
    vars->ints[5] = 0;
    if (vars->ints[6] != count) {
        if (vars->ints[6] != 0) {
            vars->ints[5] = 1;
        }
        vars->ints[6] = count;
    }
    const int32_t place = vars->ints2[1];
    vars->ints[7]++;
    if (place == 0) {
        return;
    }
    // The original reads an unset leader when no follower shares the key.
    ASSERT(first != nullptr);
    float target = Angle_AddNormalize(
        first->move.circle.angle, (float)place * MATH_TWO_PI / (float)count);
    if (first->script.current->vars.ints[7] != vars->ints[7]) {
        target =
            Angle_AddNormalize(target, first->move.circle.angular_velocity);
    }
    float diff = Angle_AddNormalize(
        enemy->move.circle.angle, enemy->move.circle.angular_velocity);
    diff = target - diff;
    if (fabsf(diff) > MATH_PI) {
        diff = diff > 0.0f ? -MATH_TWO_PI + diff : MATH_TWO_PI + diff;
    }
    diff = diff * M_FORMATION_PULL;
    enemy->move.circle.angle =
        Angle_AddNormalize(enemy->move.circle.angle, diff);
}

// Tests the player against a beam of height from origin, floats 0 and 1
// back from from, along the sprite's angle; and every 12 frames of the
// callbacks' timer, a narrower one of graze_height that grazes.
static void M_Beam(
    const ENEMY *const enemy, const VEC3 from, const float height,
    const float graze_height)
{
    const ECL_VARS *const vars = &enemy->script.current->vars;
    const float x = from.x - vars->floats[0];
    const float y = from.y - vars->floats[1];
    const VEC3 origin = { x, y, 0.0f };
    const VEC3 size = { M_BEAM_LENGTH, height, 0.0f };
    const VEC3 graze_size = { M_BEAM_LENGTH, graze_height, 0.0f };
    const VEC3 center = { size.x / 2.0f + origin.x, origin.y, 0.0f };
    const float angle = enemy->vm.rotation.z;
    const TIMER *const timer = &enemy->callbacks.timer;
    if (Timer_HasTicked(timer) && timer->current % M_BEAM_GRAZE_INTERVAL == 0) {
        Player_CheckLaserHit(center, graze_size, origin, angle, true);
    }
    Player_CheckLaserHit(center, size, origin, angle, false);
}

static void M_Beam160(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_Beam(enemy, enemy->move.abs_pos, 160.0f, 128.0f);
}

// The original measures this beam from pos, the others from abs_pos.
static void M_Beam240(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_Beam(enemy, enemy->move.pos, 240.0f, 192.0f);
}

static void M_Beam288(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_Beam(enemy, enemy->move.abs_pos, 288.0f, 224.0f);
}

static void M_FlashAndShake(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ScreenEffect_Flash(30, 5, COLOR_ARGB(0x40, 0xff, 0xff, 0xff));
    ScreenEffect_ShakeRamp(4, 120, 190, 60);
}

// Sets halted on every follower after enemy and sends interrupt to the
// first two spell backgrounds.
static void M_HaltFollowers(
    ENEMY *const enemy, const bool halted, const int16_t interrupt)
{
    for (ENEMY *follower = enemy->followers.next; follower != nullptr;
         follower = follower->followers.next) {
        follower->flags.halted = halted;
    }
    Stage_InterruptSpellBackgrounds(interrupt);
}

static void M_ToggleMarkedBullets(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    BulletPool_ToggleMarked(
        (uint32_t)vars->ints[0], vars->floats[0], vars->floats[1]);
    if (vars->ints[1] == 0) {
        M_HaltFollowers(enemy, true, 2);
    } else {
        M_HaltFollowers(enemy, false, 1);
    }
}

static void M_TintStageRed(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Stage_SetTint(COLOR_ARGB(0xff, 0xc0, 0x30, 0x30));
}

static void M_CycleMarkedBullets(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    BulletPool_CycleMarked((uint32_t)vars->ints[0], vars->floats[1]);
}

static void M_Shake(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ScreenEffect_ShakeRamp(16, 20, 20, 20);
}

// Starts 60 frames in ints2[2] of each follower after enemy that has none
// and is within 64 pixels of a marked bullet, giving it enemy's ints[7].
static void M_MarkNearFollowers(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE
            || (bullet->flags & BULLET_FLAG_MARKED) == 0) {
            continue;
        }
        for (ENEMY *member = enemy->followers.next; member != nullptr;
             member = member->followers.next) {
            ECL_VARS *const member_vars = &member->script.current->vars;
            if (member_vars->ints2[2] != 0) {
                continue;
            }
            const float dx = bullet->pos.x - member->move.pos.x;
            const float dy = bullet->pos.y - member->move.pos.y;
            const float dz = bullet->pos.z - member->move.pos.z;
            if (dx * dx + dy * dy + dz * dz < M_NEAR_BULLET_DISTANCE_SQ) {
                member_vars->ints2[2] = M_NEAR_BULLET_FRAMES;
                member_vars->ints[7] = vars->ints[7];
            }
        }
    }
}

static void M_FlashLong(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ScreenEffect_Flash(180, 1, COLOR_WHITE);
}

static void M_SetGameSpeed(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    GameTime_SlowDown(1.0f / (float)instr->args[1].i);
}

static void M_GetPracticeCard(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_Vars(enemy)->ints[0] = g_Session->run.practice_spell_card;
}

static void M_StartResurrection(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    SpellCard_StartNameOnly(g_Strings[STRING_SPELL_RESURRECTION]);
}

static void M_EndSpellCardName(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    SpellCard_EndName();
}

static void M_GetCaptures(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_Vars(enemy)->ints[0] = g_Session->stats.spell_cards_captured;
}

static void M_SetFrozen(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const bool frozen = instr->args[1].i != 0;
    Session_SetFrozen(frozen);
    Stage_InterruptSpellBackgrounds(frozen ? 2 : 1);
}

// Spawns subroutine ints2[2] at each marked bullet, with floats[0] set to
// its angle, and unmarks it.
static void M_BulletsToEnemies(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ECL_VARS *const vars = M_Vars(enemy);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FREE
            || (bullet->flags & BULLET_FLAG_MARKED) == 0) {
            continue;
        }
        vars->floats[0] = bullet->angle;
        EnemyPool_SpawnWithVars(
            vars->ints2[2], bullet->pos, M_SPAWN_LIFE, M_SPAWN_ITEM,
            M_SPAWN_SCORE, vars);
        Bullet_ClearFlags(bullet, BULLET_FLAG_MARKED);
    }
}

static void M_SlowDown(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    GameTime_SlowDown(1.0f / (float)instr->args[1].i);
    Stage_InterruptSpellBackgrounds(2);
    BulletPool_SlowDown();
}

static void M_EndSlowDown(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    BulletPool_EndSlowDown();
    GameTime_Resume();
    Stage_InterruptSpellBackgrounds(1);
}

static void M_SetEffectHold(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ScreenEffect_StopFor(instr->args[1].i);
}

static void M_DropBombOrLife(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ITEM_TYPE type = g_Session->fight.bomb ? ITEM_BOMB : ITEM_LIFE;
    ItemPool_Spawn(enemy->move.pos, type, ITEM_FALLING);
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_SET_RING] = { .run = M_SetRing },
    [ECL_FUNC_FLASH] = { .run = M_Flash },
    [ECL_FUNC_BOUNCE_OFF_SIDES] = { .run = M_BounceOffSides },
    [ECL_FUNC_START_TWIN_EFFECTS_A] = { .run = M_StartTwinEffectsA },
    [ECL_FUNC_BOUNCE_BULLETS] = { .run = M_BounceBullets },
    [ECL_FUNC_END_TWIN_EFFECTS] = { .run = M_EndTwinEffects },
    [ECL_FUNC_START_TWIN_EFFECTS_B] = { .run = M_StartTwinEffectsB },
    [ECL_FUNC_BOUNCE_BULLETS_3] = { .run = M_BounceBullets3 },
    [ECL_FUNC_KEEP_FORMATION] = { .run = M_KeepFormation },
    [ECL_FUNC_BEAM_160] = { .run = M_Beam160 },
    [ECL_FUNC_FLASH_AND_SHAKE] = { .run = M_FlashAndShake },
    [ECL_FUNC_BEAM_240] = { .run = M_Beam240 },
    [ECL_FUNC_TOGGLE_MARKED_BULLETS] = { .run = M_ToggleMarkedBullets },
    [ECL_FUNC_TINT_STAGE_RED] = { .run = M_TintStageRed },
    [ECL_FUNC_CYCLE_MARKED_BULLETS] = { .run = M_CycleMarkedBullets },
    [ECL_FUNC_SHAKE] = { .run = M_Shake },
    [ECL_FUNC_MARK_FOLLOWERS_NEAR_BULLETS] = { .run = M_MarkNearFollowers },
    [ECL_FUNC_FLASH_LONG] = { .run = M_FlashLong },
    [ECL_FUNC_SET_GAME_SPEED] = { .run = M_SetGameSpeed },
    [ECL_FUNC_GET_PRACTICE_CARD] = { .run = M_GetPracticeCard },
    [ECL_FUNC_START_TWIN_EFFECTS_C] = { .run = M_StartTwinEffectsC },
    [ECL_FUNC_BOUNCE_BULLETS_2] = { .run = M_BounceBullets2 },
    [ECL_FUNC_START_RESURRECTION] = { .run = M_StartResurrection },
    [ECL_FUNC_END_SPELL_CARD_NAME] = { .run = M_EndSpellCardName },
    [ECL_FUNC_GET_CAPTURES] = { .run = M_GetCaptures },
    [ECL_FUNC_BEAM_288] = { .run = M_Beam288 },
    [ECL_FUNC_SET_FROZEN] = { .run = M_SetFrozen },
    [ECL_FUNC_BULLETS_TO_ENEMIES] = { .run = M_BulletsToEnemies },
    [ECL_FUNC_SLOW_DOWN] = { .run = M_SlowDown },
    [ECL_FUNC_END_SLOW_DOWN] = { .run = M_EndSlowDown },
    [ECL_FUNC_SET_EFFECT_HOLD] = { .run = M_SetEffectHold },
    [ECL_FUNC_DROP_BOMB_OR_LIFE] = { .run = M_DropBombOrLife },
};
