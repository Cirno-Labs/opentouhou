#include "replay/th06/native_state.h"

#include "replay/harness/state.h"
#include "th06/bullet.h"
#include "th06/buttons.h"
#include "th06/enemy.h"
#include "th06/game_manager.h"
#include "th06/game_time.h"
#include "th06/item.h"
#include "th06/player.h"
#include "th06/scene.h"
#include "th06/scenes/pause.h"
#include "th06/session.h"

#include "core/base/utils.h"
#include "stg/random.h"

static uint32_t M_HashShots(const PLAYER *player, uint32_t *count)
{
    uint32_t hash = STATE_HASH_INIT;
    *count = 0;
    for (uint32_t i = 0; i < ARRAY_SIZE(player->shots.bullets); i++) {
        const PLAYER_BULLET *const bullet = &player->shots.bullets[i];
        if (bullet->state == 0) {
            continue;
        }
        (*count)++;
        hash = State_Hash(hash, i);
        hash = State_Hash(
            hash,
            (uint32_t)(uint16_t)bullet->state
                | (uint32_t)(uint16_t)bullet->damage << 16);
        hash = State_Hash(hash, State_F32(bullet->pos.x));
        hash = State_Hash(hash, State_F32(bullet->pos.y));
        hash = State_Hash(hash, State_F32(bullet->pos.z));
    }
    return hash;
}

static uint32_t M_HashBullets(const BULLET_MANAGER *bullets, uint32_t *count)
{
    uint32_t hash = STATE_HASH_INIT;
    *count = 0;
    for (uint32_t i = 0; i < ARRAY_SIZE(bullets->bullets); i++) {
        const BULLET *const bullet = &bullets->bullets[i];
        if (bullet->state == 0) {
            continue;
        }
        (*count)++;
        hash = State_Hash(hash, i);
        hash = State_Hash(
            hash, (uint32_t)bullet->state | (uint32_t)bullet->flags << 16);
        hash = State_Hash(hash, State_F32(bullet->pos.x));
        hash = State_Hash(hash, State_F32(bullet->pos.y));
        hash = State_Hash(hash, State_F32(bullet->pos.z));
        hash = State_Hash(hash, State_F32(bullet->velocity.x));
        hash = State_Hash(hash, State_F32(bullet->velocity.y));
        hash = State_Hash(hash, State_F32(bullet->velocity.z));
        hash = State_Hash(hash, State_F32(bullet->speed));
        hash = State_Hash(hash, State_F32(bullet->angle));
        hash = State_Hash(hash, (uint32_t)bullet->timer.current);
        hash = State_Hash(hash, bullet->grazed);
    }
    return hash;
}

static uint32_t M_HashLasers(const BULLET_MANAGER *bullets, uint32_t *count)
{
    uint32_t hash = STATE_HASH_INIT;
    *count = 0;
    for (uint32_t i = 0; i < ARRAY_SIZE(bullets->lasers); i++) {
        const LASER *const laser = &bullets->lasers[i];
        if (!laser->active) {
            continue;
        }
        (*count)++;
        hash = State_Hash(hash, i);
        hash = State_Hash(hash, (uint32_t)laser->state);
        hash = State_Hash(hash, State_F32(laser->pos.x));
        hash = State_Hash(hash, State_F32(laser->pos.y));
        hash = State_Hash(hash, State_F32(laser->pos.z));
        hash = State_Hash(hash, State_F32(laser->angle));
        hash = State_Hash(hash, State_F32(laser->start_offset));
        hash = State_Hash(hash, State_F32(laser->end_offset));
        hash = State_Hash(hash, (uint32_t)laser->timer.current);
    }
    return hash;
}

static uint32_t M_HashEnemies(const ENEMY_MANAGER *enemies, uint32_t *count)
{
    uint32_t hash = STATE_HASH_INIT;
    *count = 0;
    for (uint32_t i = 0; i < ARRAY_SIZE(enemies->enemies); i++) {
        const ENEMY *const enemy = &enemies->enemies[i];
        if (!enemy->flags.active) {
            continue;
        }
        (*count)++;
        hash = State_Hash(hash, i);
        hash = State_Hash(hash, State_F32(enemy->move.pos.x));
        hash = State_Hash(hash, State_F32(enemy->move.pos.y));
        hash = State_Hash(hash, State_F32(enemy->move.pos.z));
        hash = State_Hash(hash, (uint32_t)enemy->life);
    }
    return hash;
}

static uint32_t M_HashItems(const ITEM *items, uint32_t *count)
{
    uint32_t hash = STATE_HASH_INIT;
    *count = 0;
    for (uint32_t i = 0; i < ITEM_COUNT; i++) {
        const ITEM *const item = &items[i];
        if (!item->active) {
            continue;
        }
        (*count)++;
        hash = State_Hash(hash, i);
        hash = State_Hash(
            hash,
            (uint32_t)(uint8_t)item->type
                | (uint32_t)(uint8_t)item->state << 8);
        hash = State_Hash(hash, State_F32(item->pos.x));
        hash = State_Hash(hash, State_F32(item->pos.y));
        hash = State_Hash(hash, State_F32(item->pos.z));
    }
    return hash;
}

void Th06Native_Sample(void *const context, uint32_t *const row)
{
    const GAME_MANAGER *const game = g_GameManager;
    // The original counts the pause as opening until the menu has drawn.
    const uint32_t pause =
        Scene_IsOpen(SCENE_PAUSE) ? (Pause_IsDrawn() ? 2 : 1) : 0;
    const uint32_t flags = game->mode.playing | pause << 8
        | (uint32_t)g_Session->run.out_of_lives << 16
        | (uint32_t)(uint8_t)GameTime_IsFrozen() << 24;
    row[TH06_COLUMN_buttons] = g_Buttons->word;
    row[TH06_COLUMN_stage] = (uint32_t)g_Session->run.stage;
    row[TH06_COLUMN_stage_frames] = (uint32_t)game->stage_frames;
    row[TH06_COLUMN_flags] = flags;
    row[TH06_COLUMN_score] = g_Session->score.value;
    row[TH06_COLUMN_gui_score] = g_Session->score.shown;
    row[TH06_COLUMN_lives] = (uint32_t)g_Session->player.lives;
    row[TH06_COLUMN_bombs] = (uint32_t)g_Session->player.bombs;
    row[TH06_COLUMN_power] = g_Session->player.power;
    row[TH06_COLUMN_graze] = (uint32_t)g_Session->player.graze;
    row[TH06_COLUMN_point_items] = g_Session->player.point_items;
    row[TH06_COLUMN_rank] = (uint32_t)g_Session->rank.value;
    row[TH06_COLUMN_sub_rank] = (uint32_t)g_Session->rank.sub;
    row[TH06_COLUMN_next_extend] = (uint8_t)g_Session->score.next_extend;
    row[TH06_COLUMN_rng_seed] = g_Random->seed;
    row[TH06_COLUMN_rng_generated] = (uint32_t)g_Random->generated;

    const PLAYER *const player = &g_Player;
    uint32_t shot_count;
    const uint32_t shot_hash = M_HashShots(player, &shot_count);
    row[TH06_COLUMN_player_x] = State_F32(player->pos.x);
    row[TH06_COLUMN_player_y] = State_F32(player->pos.y);
    row[TH06_COLUMN_player_state] = (uint8_t)player->state.value;
    row[TH06_COLUMN_shot_count] = shot_count;
    row[TH06_COLUMN_shot_hash] = shot_hash;

    const BULLET_MANAGER *const bullets = g_Bullets;
    uint32_t bullet_count;
    row[TH06_COLUMN_bullet_hash] = M_HashBullets(bullets, &bullet_count);
    row[TH06_COLUMN_bullet_count] = bullet_count;
    uint32_t laser_count;
    row[TH06_COLUMN_laser_hash] = M_HashLasers(bullets, &laser_count);
    row[TH06_COLUMN_laser_count] = laser_count;

    const ENEMY_MANAGER *const enemies = g_Enemies;
    row[TH06_COLUMN_spell_card] = (uint8_t)enemies->spell_card.state
        | (uint8_t)enemies->spell_card.capturable << 8
        | (uint32_t)(uint16_t)enemies->spell_card.index << 16;
    row[TH06_COLUMN_spell_card_bonus] = (uint32_t)enemies->spell_card.bonus;
    uint32_t enemy_count;
    row[TH06_COLUMN_enemy_hash] = M_HashEnemies(enemies, &enemy_count);
    row[TH06_COLUMN_enemy_count] = enemy_count;

    const ITEM *const items = Item_GetSlots();
    uint32_t item_count;
    row[TH06_COLUMN_item_hash] = M_HashItems(items, &item_count);
    row[TH06_COLUMN_item_count] = item_count;
    row[TH06_COLUMN_difficulty] = (uint32_t)g_Session->run.difficulty;
    row[TH06_COLUMN_character] = g_Session->run.character;
    row[TH06_COLUMN_shot_type] = g_Session->run.shot_type;
}
