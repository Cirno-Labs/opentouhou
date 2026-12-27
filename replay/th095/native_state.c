#include "replay/th095/native_state.h"

#include "replay/harness/state.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/bullet_pool.h"
#include "th095/buttons.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/laser_pool.h"
#include "th095/menu.h"
#include "th095/player.h"
#include "th095/scene.h"
#include "th095/scenes/gameplay.h"
#include "th095/session.h"
#include "th095/settings.h"
#include "th095/stage.h"

#include "core/scene.h"
#include "stg/random.h"

#include <string.h>

// Fills the enemy columns: the count of active enemies and the first one's
// position and main context.
static void M_SampleEnemies(uint32_t *const row)
{
    row[TH095_COLUMN_enemy_x] = 0;
    row[TH095_COLUMN_enemy_y] = 0;
    row[TH095_COLUMN_enemy_time] = 0;
    row[TH095_COLUMN_enemy_sub] = 0;
    uint32_t count = 0;
    for (int32_t i = 0; i < ENEMY_POOL_COUNT; i++) {
        const ENEMY *const enemy = &g_EnemyPool->enemies[i];
        if (!enemy->flags.active) {
            continue;
        }
        if (count == 0) {
            row[TH095_COLUMN_enemy_x] = State_F32(enemy->pos.x);
            row[TH095_COLUMN_enemy_y] = State_F32(enemy->pos.y);
            const ECL_STATE *const main = &enemy->script.main;
            row[TH095_COLUMN_enemy_time] = (uint32_t)main->time.current;
            row[TH095_COLUMN_enemy_sub] = (uint32_t)main->sub;
        }
        count++;
    }
    row[TH095_COLUMN_enemy_count] = count;
}

// Fills the bullet columns: the count of the bullets in play and the
// first one's position.
static void M_SampleBullets(uint32_t *const row)
{
    row[TH095_COLUMN_bullet_count] = (uint32_t)g_BulletPool->count;
    row[TH095_COLUMN_bullet_x] = 0;
    row[TH095_COLUMN_bullet_y] = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state != BULLET_FREE) {
            row[TH095_COLUMN_bullet_x] = State_F32(bullet->pos.x);
            row[TH095_COLUMN_bullet_y] = State_F32(bullet->pos.y);
            return;
        }
    }
}

// Fills the laser columns: the count of the lasers in the list and the
// first one's position, angle and length.
static void M_SampleLasers(uint32_t *const row)
{
    row[TH095_COLUMN_laser_count] = (uint32_t)g_LaserPool->count;
    const LASER *const laser = g_LaserPool->first;
    if (laser == nullptr) {
        row[TH095_COLUMN_laser_x] = 0;
        row[TH095_COLUMN_laser_y] = 0;
        row[TH095_COLUMN_laser_angle] = 0;
        row[TH095_COLUMN_laser_length] = 0;
        return;
    }
    row[TH095_COLUMN_laser_x] = State_F32(laser->pos.x);
    row[TH095_COLUMN_laser_y] = State_F32(laser->pos.y);
    row[TH095_COLUMN_laser_angle] = State_F32(laser->angle);
    row[TH095_COLUMN_laser_length] = State_F32(laser->length);
}

void Th095Native_Sample(void *const context, uint32_t *const row)
{
    memset(row, 0, TH095_COLUMN_COUNT * sizeof(*row));
    row[TH095_COLUMN_buttons] = g_Buttons->word;
    const bool in_scene = Scene_IsOpen(SCENE_GAMEPLAY);
    row[TH095_COLUMN_screen] = in_scene ? 0 : (uint32_t)g_Menu->screen;
    row[TH095_COLUMN_phase] = in_scene ? 0 : (uint32_t)g_Menu->phase;
    row[TH095_COLUMN_cursor] =
        in_scene ? 0 : (uint32_t)g_Menu->cursor.selection;
    row[TH095_COLUMN_bgm_volume] = (uint32_t)g_Settings->bgm_volume;
    row[TH095_COLUMN_se_volume] = (uint32_t)g_Settings->se_volume;
    row[TH095_COLUMN_frame] = g_AsciiText->update_count;
    row[TH095_COLUMN_game_speed] = State_F32(GameTime_GetSpeed());
    row[TH095_COLUMN_rng_seed] = g_Random->seed;
    row[TH095_COLUMN_rng_generated] = (uint32_t)g_Random->generated;
    row[TH095_COLUMN_anm_rng_seed] = g_EffectRandom->seed;
    row[TH095_COLUMN_anm_rng_generated] = (uint32_t)g_EffectRandom->generated;
    row[TH095_COLUMN_stage_frame] =
        in_scene ? (uint32_t)g_Gameplay->timer.current : 0;
    if (in_scene) {
        row[TH095_COLUMN_scene_timer] = (uint32_t)g_Session->time_left.current;
        row[TH095_COLUMN_score] = (uint32_t)g_Session->score;
        row[TH095_COLUMN_aya_x] = State_F32(g_Player->pos.x);
        row[TH095_COLUMN_aya_y] = State_F32(g_Player->pos.y);
        row[TH095_COLUMN_aya_state] = (uint32_t)g_Player->state;
        row[TH095_COLUMN_aya_aim] = (uint32_t)g_Player->aim;
        row[TH095_COLUMN_aya_timer] = (uint32_t)g_Player->state_timer.current;
        row[TH095_COLUMN_photo_state] = (uint32_t)g_PlayerCamera->state;
        row[TH095_COLUMN_photo_charge] = State_F32(g_PlayerCamera->charge);
        row[TH095_COLUMN_photo_taken] = (uint32_t)g_PlayerCamera->photos_taken;
        row[TH095_COLUMN_photo_film] = (uint32_t)g_PlayerCamera->photos;
        row[TH095_COLUMN_photo_score] = (uint32_t)g_PlayerCamera->photo.score;
        row[TH095_COLUMN_photo_limit] = (uint32_t)g_PlayerCamera->photo_limit;
        row[TH095_COLUMN_finder_x] = State_F32(g_PlayerCamera->finder_pos.x);
        row[TH095_COLUMN_finder_y] = State_F32(g_PlayerCamera->finder_pos.y);
        M_SampleEnemies(row);
        M_SampleBullets(row);
        M_SampleLasers(row);
    }
    if (in_scene && g_Stage != nullptr) {
        row[TH095_COLUMN_camera_x] = State_F32(g_Stage->camera.position.x);
        row[TH095_COLUMN_camera_y] = State_F32(g_Stage->camera.position.y);
        row[TH095_COLUMN_camera_z] = State_F32(g_Stage->camera.position.z);
    }
}
