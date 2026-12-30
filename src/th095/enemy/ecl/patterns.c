#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/laser_pool.h"
#include "th095/photo/score.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/screen_effect.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/stage.h"

#include "core/math/vec.h"
#include "core/math/x87.h"
#include "stg/random.h"

#define M_SCRIPT_DEATH_PARTICLE 0x122
#define M_SCRIPT_DEATH_BURST 0x123
#define M_DEATH_PARTICLES 32
#define M_DEATH_SPEED 0.25f

#define M_WIDE_BULLET_WIDTH 64.0f
#define M_WIDE_BULLET_SUB 0
#define M_WIDE_BULLET_LIFE 1

#define M_SPELL_BACKGROUND_CHANGE 2
#define M_SPELL_BACKGROUND_RESTORE 3

#define M_BULLET_TAG_VAR 2
#define M_BULLET_ANGLE_VAR 2
#define M_BULLET_SPEED_VAR 3

// Squared distances from Aya.
#define M_SLOW_DIST_SQ 1024.0
#define M_EASE_DIST_SQ 4096.0
#define M_EASE_DIST_SPAN 3072.0
#define M_SLOWEST_MOVE 0.25
#define M_MOVE_EASE_SPAN 0.75

#define M_MARKER_DISTANCE 24.0f
// Where the play area starts on the screen.
#define M_PLAY_AREA_LEFT 128.0f
#define M_PLAY_AREA_TOP 16.0f

#define M_COPY_SCRIPT_VAR 2

#define M_SPEED_VAR 7

#define M_BEAM_ANGLE_VAR 2
#define M_BEAM_LENGTH_VAR 3
#define M_BEAM_SCRIPT_VAR 2
#define M_BEAM_SPEED 8.0f
#define M_BEAM_WIDTH 16.0f
#define M_BEAM_WAIT 1
#define M_BEAM_GROW 15
#define M_BEAM_SHRINK 6

#define M_TRANSITION_VAR 2
#define M_TRANSITION_FRAMES 120
#define M_TRANSITION_END 60 // the frames left as the transition ends
#define M_TRANSITION_MOVE 60
// The enemy's goal lies this share of the viewfinder's width inward of
// its middle.
#define M_TRANSITION_INSET 0.6f
#define M_TRANSITION_SCATTER_Y 64.0f
#define M_TRANSITION_START_SOUND SOUND_EFFECT_SLASH
#define M_TRANSITION_END_SOUND SOUND_EFFECT_SHOT_0_ALT

#define M_RESET_TAG_VAR 2

static void M_RunDeath(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const VEC3 pos = Player_ToScreen(enemy->pos);
    Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_DEATH_BURST, pos);
    for (int32_t i = 0; i < M_DEATH_PARTICLES; i++) {
        Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_DEATH_PARTICLE, pos);
    }
    Sound_PlayEffect(SOUND_EFFECT_ENEMY_DEATH_BIG);
    GameTime_SlowDown(M_DEATH_SPEED);
}

static void M_SpawnAtWideBullets(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
        if (bullet->state == BULLET_FREE || sprite == nullptr
            || sprite->width < M_WIDE_BULLET_WIDTH) {
            continue;
        }
        const VEC3 pos = bullet->pos;
        EnemyPool_Spawn(
            M_WIDE_BULLET_SUB, pos, M_WIDE_BULLET_LIFE, 0, 0, false);
    }
}

// The differences, their squares and the eased scale round once each.
static void M_RedirectBullets(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    BulletPool_RedirectTagged(
        vars->extra_ints[M_BULLET_TAG_VAR],
        vars->extra_floats[M_BULLET_ANGLE_VAR],
        vars->extra_floats[M_BULLET_SPEED_VAR], false);
    Stage_InterruptSpellBackground(M_SPELL_BACKGROUND_CHANGE);
    Render_SetClearColor(0);
}

static void M_RestoreBullets(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    BulletPool_RestoreAll();
    Stage_InterruptSpellBackground(M_SPELL_BACKGROUND_RESTORE);
}

static void M_TurnBullets(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    BulletPool_RedirectTagged(
        vars->extra_ints[M_BULLET_TAG_VAR],
        vars->extra_floats[M_BULLET_ANGLE_VAR],
        vars->extra_floats[M_BULLET_SPEED_VAR], true);
    Stage_InterruptSpellBackground(M_SPELL_BACKGROUND_CHANGE);
    Render_SetClearColor(0);
}

static void M_FadeInBullets(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    BulletPool_FadeInTagged(vars->extra_ints[M_BULLET_TAG_VAR]);
}

static void M_SlowAyaNear(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const double dx = (double)g_Player->pos.x - enemy->pos.x;
    const double dy = (double)g_Player->pos.y - enemy->pos.y;
    const float dist_sq = (float)(dy * dy + dx * dx);
    if (dist_sq < M_SLOW_DIST_SQ) {
        Player_SetMoveScale((float)M_SLOWEST_MOVE);
    } else if (dist_sq < M_EASE_DIST_SQ) {
        const double eased = (dist_sq - M_SLOW_DIST_SQ) / M_EASE_DIST_SPAN;
        Player_SetMoveScale((float)(eased * M_MOVE_EASE_SPAN + M_SLOWEST_MOVE));
    }
    ANM_VM *const vm = Anm_Find(enemy->effects[0]);
    if (vm != nullptr) {
        vm->pos_offset = Player_ToScreen(enemy->pos);
    }
}

static void M_PlaceMarkers(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    ANM_VM *const first = Anm_Find(enemy->effects[0]);
    if (first == nullptr) {
        return;
    }
    VEC3 ahead = {};
    X87_SinCosScale(enemy->angle, M_MARKER_DISTANCE, &ahead.x, &ahead.y);
    VEC3 pos = Player_ToScreen(Vec3_Add(enemy->pos, ahead));
    pos.x -= M_PLAY_AREA_LEFT;
    pos.y -= M_PLAY_AREA_TOP;
    first->pos_offset = pos;
    first->rotation.z = enemy->angle;
    ANM_VM *const second = Anm_Find(enemy->effects[1]);
    if (second != nullptr) {
        second->pos_offset = pos;
        second->rotation.z = enemy->angle;
    }
}

static void M_CopySprite(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t script =
        enemy->script.state->vars.extra_ints[M_COPY_SCRIPT_VAR];
    const ANM_ID id = Anm_SpawnAt(
        ENEMY_POOL_ANM_SLOT, script, Player_ToScreen(enemy->world_pos));
    ANM_VM *const vm = Anm_Find(id);
    if (vm == nullptr) {
        return;
    }
    Anm_SetSprite(vm, enemy->vm.sprite);
    vm->flip_x = enemy->vm.flip_x;
    vm->flip_y = enemy->vm.flip_y;
    vm->rotation = enemy->vm.rotation;
}

static void M_Shake(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t *const ints = enemy->script.state->vars.ints;
    ScreenEffect_ShakeRamp(ints[0], ints[1], ints[2], ints[3]);
}

static void M_SetSpeed(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    GameTime_SlowDown(enemy->script.state->vars.floats[M_SPEED_VAR]);
}

static void M_ChangeSpellBackground(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Stage_InterruptSpellBackground(M_SPELL_BACKGROUND_CHANGE);
}

static void M_RestoreSpellBackground(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Stage_InterruptSpellBackground(M_SPELL_BACKGROUND_RESTORE);
    GameTime_Resume();
}

// Fires the enemy's beam, held for hold frames.
static void M_FireBeam(ENEMY *const enemy, const int32_t hold)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    // The beam takes the shot position in the play area as its position
    // on the screen, unconverted.
    const LASER_SPAWN spawn = {
        .kind = LASER_BEAM,
        .pos = Vec3_Add(enemy->world_pos, enemy->shot_offset),
        .speed = M_BEAM_SPEED,
        .angle = vars->extra_floats[M_BEAM_ANGLE_VAR],
        .max_length = vars->extra_floats[M_BEAM_LENGTH_VAR],
        .length = vars->extra_floats[M_BEAM_LENGTH_VAR],
        .width = M_BEAM_WIDTH,
        .wait_frames = M_BEAM_WAIT,
        .grow_frames = M_BEAM_GROW,
        .hold_frames = hold,
        .shrink_frames = M_BEAM_SHRINK,
    };
    const int32_t id = LaserPool_Spawn(&spawn);
    LaserPool_SetSprite(
        id, ENEMY_POOL_ANM_SLOT, vars->extra_ints[M_BEAM_SCRIPT_VAR]);
}

static void M_FireBeam40(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_FireBeam(enemy, 40);
}

static void M_FireBeam300(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_FireBeam(enemy, 300);
}

static void M_FireBeam120(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_FireBeam(enemy, 120);
}

static void M_StartPhotoTransition(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Stage_SetPhotoTransition(true);
    Sound_PlayEffect(M_TRANSITION_START_SOUND);
    GameTime_Resume();
}

static void M_EndPhotoTransition(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Stage_SetPhotoTransition(false);
    Sound_PlayEffect(M_TRANSITION_END_SOUND);
}

// Moves the enemy over M_TRANSITION_MOVE frames to beside the viewfinder,
// up to M_TRANSITION_SCATTER_Y from its height on the side away from Aya.
static void M_MoveBesideFinder(ENEMY *const enemy)
{
    const VEC3 finder = g_PlayerCamera->finder_pos;
    const double inset =
        (double)g_PlayerCamera->finder_size.x * M_TRANSITION_INSET;
    const float goal_x =
        finder.x < 0.0f ? (float)(inset + finder.x) : (float)(finder.x - inset);
    float goal_y;
    if (g_Player->pos.y < enemy->pos.y) {
        goal_y = (float)((double)Random_F32() * M_TRANSITION_SCATTER_Y
                         + enemy->pos.y);
    } else {
        goal_y = (float)(enemy->pos.y
                         - (double)Random_F32() * M_TRANSITION_SCATTER_Y);
    }
    enemy->move_delta = (VEC3) {
        goal_x - enemy->world_pos.x,
        goal_y - enemy->world_pos.y,
        0.0f - enemy->world_pos.z,
    };
    enemy->move_origin = enemy->pos;
    enemy->move_duration = M_TRANSITION_MOVE;
    FrameTimer_Set(&enemy->move_timer, M_TRANSITION_MOVE);
    enemy->flags.move_ease = ECL_EASE_OUT_QUADRATIC;
    enemy->flags.move = ENEMY_MOVE_TO;
    enemy->velocity = (VEC3) {};
}

static void M_RunPhotoTransition(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    int32_t *const frames =
        &enemy->script.state->vars.extra_ints[M_TRANSITION_VAR];
    if (*frames != 0) {
        (*frames)--;
        if (*frames == M_TRANSITION_END) {
            M_EndPhotoTransition(enemy, instr);
        }
    }
    if (Anm_IsPhotoTransition() || *frames != 0
        || g_PlayerCamera->state != PLAYER_CAMERA_CHARGING) {
        return;
    }
    const VEC3 finder = g_PlayerCamera->finder_pos;
    if (PhotoScore_CountTargets(finder, g_PlayerCamera->finder_size) == 0) {
        return;
    }
    M_StartPhotoTransition(enemy, instr);
    *frames = M_TRANSITION_FRAMES;
    M_MoveBesideFinder(enemy);
}

static void M_ResetBullets(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = &enemy->script.state->vars;
    BulletPool_ResetTagged(vars->extra_ints[M_RESET_TAG_VAR]);
}

static void M_Mute(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Session_SetSoundsMuted(true);
}

static void M_Unmute(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    Session_SetSoundsMuted(false);
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_DEATH] = { .run = M_RunDeath },
    [ECL_FUNC_WIDE_BULLET_ENEMIES] = { .run = M_SpawnAtWideBullets },
    [ECL_FUNC_REDIRECT_BULLETS] = { .run = M_RedirectBullets },
    [ECL_FUNC_RESTORE_BULLETS] = { .run = M_RestoreBullets },
    [ECL_FUNC_TURN_BULLETS] = { .run = M_TurnBullets },
    [ECL_FUNC_FADE_IN_BULLETS] = { .run = M_FadeInBullets },
    [ECL_FUNC_SLOW_AYA_NEAR] = { .run = M_SlowAyaNear },
    [ECL_FUNC_PLACE_MARKERS] = { .run = M_PlaceMarkers },
    [ECL_FUNC_COPY_SPRITE] = { .run = M_CopySprite },
    [ECL_FUNC_SHAKE] = { .run = M_Shake },
    [ECL_FUNC_BEAM_40] = { .run = M_FireBeam40 },
    [ECL_FUNC_SET_SPEED] = { .run = M_SetSpeed },
    [ECL_FUNC_SPELL_BACKGROUND_CHANGE] = { .run = M_ChangeSpellBackground },
    [ECL_FUNC_SPELL_BACKGROUND_RESTORE] = { .run = M_RestoreSpellBackground },
    [ECL_FUNC_BEAM_300] = { .run = M_FireBeam300 },
    [ECL_FUNC_MUTE] = { .run = M_Mute },
    [ECL_FUNC_UNMUTE] = { .run = M_Unmute },
    [ECL_FUNC_BEAM_120] = { .run = M_FireBeam120 },
    [ECL_FUNC_PHOTO_TRANSITION_START] = { .run = M_StartPhotoTransition },
    [ECL_FUNC_PHOTO_TRANSITION_END] = { .run = M_EndPhotoTransition },
    [ECL_FUNC_PHOTO_TRANSITION] = { .run = M_RunPhotoTransition },
    [ECL_FUNC_RESET_BULLETS] = { .run = M_ResetBullets },
};
