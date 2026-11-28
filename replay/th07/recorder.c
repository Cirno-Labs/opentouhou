#include "replay/bot/recorder.h"

#include "th07/bullet.h"
#include "th07/buttons.h"
#include "th07/enemy.h"
#include "th07/files.h"
#include "th07/game.h"
#include "th07/game_manager.h"
#include "th07/player.h"
#include "th07/replay/chain.h"
#include "th07/scene.h"
#include "th07/screens/result/saves.h"
#include "th07/screens/title.h"
#include "th07/settings.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/io/file.h"
#include "core/vfs.h"
#include "shell/game/files.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// Records a th07 practice stage as th07record. The start values
// difficulty, stage, character and shot choose it, as the title's
// practice menu does.
//
// The score is the stage progress, then the boss phases passed, the
// damage dealt to enemies since the last one, the margin to the nearest
// bullet or laser, and the pull towards the nearest enemy, as
// replay/th02/recorder.c scores a run but without the per-stage reset: a
// practice run plays one stage.

typedef enum {
    M_START_DIFFICULTY,
    M_START_STAGE,
    M_START_CHARACTER,
    M_START_SHOT,
    M_START_COUNT,
} M_START_INDEX;

// Names a start value and its values, in the order of their numbers.
typedef struct {
    const char *name;
    const char *const *values;
    int32_t count;
} M_START;

static const char *const m_Difficulties[] = {
    "easy", "normal", "hard", "lunatic", "extra", "phantasm",
};

static const char *const m_Stages[] = {
    "1", "2", "3", "4", "5", "6", "extra", "phantasm",
};

static const char *const m_Characters[] = { "reimu", "marisa", "sakuya" };
static const char *const m_ShotTypes[] = { "a", "b" };

static const M_START m_StartNames[M_START_COUNT] = {
    { "difficulty", m_Difficulties, ARRAY_SIZE(m_Difficulties) },
    { "stage", m_Stages, ARRAY_SIZE(m_Stages) },
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
    { "shot", m_ShotTypes, ARRAY_SIZE(m_ShotTypes) },
};

// Holds each start value as its index among the names of its choice, or -1
// while it is unset.
static int32_t m_Starts[M_START_COUNT] = { -1, -1, -1, -1 };
static bool m_Started;
static int32_t m_Lives;
static int32_t m_Setbacks;
static int32_t m_BossPhases;
static int32_t m_Damage;
static bool m_EnemyActive[ENEMY_COUNT];
static int32_t m_EnemyLife[ENEMY_COUNT];
static int32_t m_EnemyMaxLife[ENEMY_COUNT];

static RESULT M_SetStart(const char *const name, const char *const value)
{
    for (int32_t i = 0; i < M_START_COUNT; i++) {
        const M_START *const start = &m_StartNames[i];
        if (strcmp(start->name, name) != 0) {
            continue;
        }
        char names[128] = "";
        for (int32_t j = 0; j < start->count; j++) {
            if (Str_EqualIgnoreCase(start->values[j], value)) {
                m_Starts[i] = j;
                return OK;
            }
            snprintf(
                names + strlen(names), sizeof(names) - strlen(names), "%s%s",
                j > 0 ? ", " : "", start->values[j]);
        }
        return FAIL("%s takes one of %s, not %s", name, names, value);
    }
    return FAIL(
        "there is no start value %s: give difficulty, stage, character "
        "and shot",
        name);
}

static RESULT M_Start(void)
{
    for (int32_t i = 0; i < M_START_COUNT; i++) {
        FAIL_IF(
            m_Starts[i] < 0, "the start value %s is missing",
            m_StartNames[i].name);
    }
    MUST(Files_Mount());
    Config_SetDefaults(&g_SettingsSchema, &g_Settings);
    Rng_SetSeed(&g_Rng, 0);
    GameManager_Create(&g_GameManager);
    m_Started = true;
    MUST(Game_Init());
    const TH07_INPUT none = {};
    const CHAIN_RUN warmup = Game_Warmup(&none);
    FAIL_IF(warmup == CHAIN_RUN_QUIT, "the game quit while booting");
    FAIL_IF(Scene_Get() != SCENE_TITLE, "the game did not reach the title");
    // Sets practice up as the title's practice menu does.
    GAME_MANAGER *const gm = &g_GameManager;
    gm->run.character = (uint8_t)m_Starts[M_START_CHARACTER];
    gm->run.shot_type = (uint8_t)m_Starts[M_START_SHOT];
    gm->run.difficulty = m_Starts[M_START_DIFFICULTY];
    gm->run.stage = m_Starts[M_START_STAGE];
    gm->mode.in_practice = true;
    TitleScene_Remove();
    Scene_Request(SCENE_GAMEPLAY);
    m_Lives = (int32_t)g_GameManager.player.lives;
    m_Setbacks = 0;
    m_BossPhases = 0;
    m_Damage = 0;
    memset(m_EnemyActive, 0, sizeof(m_EnemyActive));
    memset(m_EnemyLife, 0, sizeof(m_EnemyLife));
    memset(m_EnemyMaxLife, 0, sizeof(m_EnemyMaxLife));
    return OK;
}

static bool M_ScriptInput(const int32_t frame, void *const input)
{
    return false;
}

// Counts a boss phase (and resets the damage) at each life bar that a
// boss-flagged enemy gets, and the damage dealt to any enemy since then,
// including the life left on an enemy that just died.
static void M_TrackEnemies(void)
{
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &g_Enemies.enemies[i];
        if (!enemy->flags.active) {
            if (m_EnemyActive[i]) {
                m_Damage += m_EnemyLife[i] > 0 ? m_EnemyLife[i] : 0;
                m_EnemyActive[i] = false;
            }
            continue;
        }
        if (!m_EnemyActive[i]) {
            m_EnemyActive[i] = true;
            m_EnemyLife[i] = enemy->life;
            m_EnemyMaxLife[i] = enemy->max_life;
            continue;
        }
        if (enemy->flags.boss && enemy->max_life != m_EnemyMaxLife[i]) {
            m_BossPhases++;
            m_Damage = 0;
        } else if (enemy->life < m_EnemyLife[i]) {
            m_Damage += m_EnemyLife[i] - enemy->life;
        }
        m_EnemyLife[i] = enemy->life;
        m_EnemyMaxLife[i] = enemy->max_life;
    }
}

// Counts each life lost as a setback.
static bool M_Tick(const void *const input)
{
    const bool running = Game_Tick(input);
    const int32_t lives = (int32_t)g_GameManager.player.lives;
    m_Setbacks += lives < m_Lives ? m_Lives - lives : 0;
    m_Lives = lives;
    M_TrackEnemies();
    return running;
}

static int32_t M_Setbacks(void)
{
    return m_Setbacks;
}

// Gives the squared distance in pixels from the player's hitbox to the
// nearest live bullet or laser, capped at 128 pixels, so that among runs
// that got as far a run that ends clear of bullets ranks higher.
static int64_t M_BulletMargin(void)
{
    const VEC3 pos = g_Player.pos;
    int64_t nearest = 128 * 128;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING) {
            continue;
        }
        const float dx = bullet->pos.x - pos.x;
        const float dy = bullet->pos.y - pos.y;
        const int64_t distance = (int64_t)(dx * dx + dy * dy);
        if (distance < nearest) {
            nearest = distance;
        }
    }
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        const LASER *const laser = &g_Bullets.lasers[i];
        if (!laser->active) {
            continue;
        }
        const float dir_x = cosf(laser->angle);
        const float dir_y = sinf(laser->angle);
        const float along =
            (pos.x - laser->pos.x) * dir_x + (pos.y - laser->pos.y) * dir_y;
        const float lo = fminf(laser->start_offset, laser->end_offset);
        const float hi = fmaxf(laser->start_offset, laser->end_offset);
        const float t = fmaxf(lo, fminf(hi, along));
        const float dx = pos.x - (laser->pos.x + dir_x * t);
        const float dy = pos.y - (laser->pos.y + dir_y * t);
        const int64_t distance = (int64_t)(dx * dx + dy * dy);
        if (distance < nearest) {
            nearest = distance;
        }
    }
    return nearest;
}

// Gives minus the horizontal distance to the nearest active enemy or
// boss, so that lining the player's shots up under one scores higher.
static int64_t M_EnemyPull(void)
{
    const float px = g_Player.pos.x;
    float nearest = -1.0f;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &g_Enemies.enemies[i];
        if (!enemy->flags.active) {
            continue;
        }
        const float distance = fabsf(enemy->move.pos.x - px);
        if (nearest < 0.0f || distance < nearest) {
            nearest = distance;
        }
    }
    return nearest < 0.0f ? 0 : -(int64_t)nearest;
}

// Gives the stage progress (the stage's frames, with a clear worth more
// than any number of them), the boss phases passed so far, the damage
// dealt since the last one, the margin to the nearest bullet or laser,
// and the pull towards the nearest enemy.
static RECORDER_SCORE M_Score(void)
{
    return (RECORDER_SCORE) {
        .values = {
            g_GameManager.run.stage_frames
                + (g_GameManager.mode.game_cleared ? 1000000 : 0),
            m_BossPhases,
            m_Damage,
            M_BulletMargin(),
            M_EnemyPull(),
        },
        .count = 5,
    };
}

// Ends the run at the result scene, which practice reaches both after a
// clear and after the last life.
static bool M_HasEnded(void)
{
    return Scene_Get() == SCENE_GAME_RESULT;
}

// Saves the run at path. th07 writes a replay through Shell_GetUserFiles,
// to a path under "replay/", so this mounts path's own directory as the
// user files and moves the file it writes there to path itself. Drops the
// score save that play queues first, since nothing mounts score.dat.
static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    ResultScreen_CloseSaves();
    const char *const slash = strrchr(path, '/');
    const char *const name = slash != nullptr ? slash + 1 : path;
    char dir[1024];
    snprintf(
        dir, sizeof(dir), "%.*s", slash != nullptr ? (int)(slash - path) : 1,
        slash != nullptr ? path : ".");
    MUST(Vfs_MountDir(Shell_GetUserFiles(), "", dir, 0, true));
    char *const vfs_path = Str_Format("replay/%s", name);
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01/01" };
    Replay_Save(vfs_path, &info);
    const RESULT written = ResultScreen_WriteSaves();
    char *const temp_path = Str_Format("%s/replay/%s", dir, name);
    char *const temp_dir = Str_Format("%s/replay", dir);
    const RESULT result =
        IS_OK(written) ? File_Rename(temp_path, path) : written;
    Result_Ignore(File_Remove(temp_dir));
    Mem_Free(vfs_path);
    Mem_Free(temp_path);
    Mem_Free(temp_dir);
    return result;
}

static void M_Stop(void)
{
    if (m_Started) {
        Game_Shutdown();
        m_Started = false;
    }
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th07record",
        .input_schema = &g_InputSchema,
        .bot_ini = "replay/th07/bot.ini",
        .max_frames = 216000,
        .set_start = M_SetStart,
        .start = M_Start,
        .script_input = M_ScriptInput,
        .tick = M_Tick,
        .setbacks = M_Setbacks,
        .score = M_Score,
        .has_ended = M_HasEnded,
        .save = M_Save,
        .stop = M_Stop,
    };
    return Recorder_Main(&game, argc, argv);
}
