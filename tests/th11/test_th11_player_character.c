#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/pool.h"
#include "th11/game_time.h"
#include "th11/gui/state.h"
#include "th11/hint.h"
#include "th11/item_pool.h"
#include "th11/player/character.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/gfx/draw.h"
#include "core/math/common.h"

#include <string.h>

#define M_LIST_COUNT 2
#define M_LISTS_OFFSET 0x268
#define M_SHOT_SIZE 0x34
// Gives bullet.anm the scripts and sprites that the bullet and item pools
// check for.
#define M_BULLET_SCRIPT_COUNT 194
// Names the hit's spark script in bullet.anm, of which a hit spawns 32.
#define M_HIT_SPARK_SCRIPT 0x4d
#define M_BULLET_SPRITE_COUNT 363
#define M_ENEMY_LIFE 100
// Places the enemy that the setup spawns above the player.
#define M_ENEMY_X 0.0f
#define M_ENEMY_Y 100.0f
#define M_START_INVULNERABLE_FRAMES 120

static ANM_BUILDER m_Builder;
static uint8_t m_Sht[1024];
static size_t m_ShtSize;
static char *m_Directory;
// Holds the update callback, a SHOT_MOVE, that M_BuildShotType gives
// every shot.
static uint32_t m_ShotUpdate;

static void M_Put(const size_t offset, const void *const value, size_t size)
{
    memcpy(&m_Sht[offset], value, size);
}

static void M_PutU32(const size_t offset, const uint32_t value)
{
    M_Put(offset, &value, sizeof(value));
}

static void M_PutF32(const size_t offset, const float value)
{
    M_Put(offset, &value, sizeof(value));
}

// Writes a shot type with two lists of one straight shot each.
static void M_BuildShotType(void)
{
    memset(m_Sht, 0, sizeof(m_Sht));
    const uint16_t list_count = M_LIST_COUNT;
    M_Put(2, &list_count, sizeof(list_count));
    M_PutF32(4, 2.0f);
    M_PutF32(8, 16.0f);
    M_PutF32(12, 48.0f);
    M_PutF32(0x10, 4.5f);
    M_PutF32(0x14, 2.0f);
    M_PutF32(0x18, 3.125f);
    M_PutF32(0x1c, 1.375f);
    M_PutU32(0x24, 20);
    m_ShtSize = M_LISTS_OFFSET + M_LIST_COUNT * 8;
    for (int32_t i = 0; i < M_LIST_COUNT; i++) {
        const size_t at = m_ShtSize;
        M_PutU32(M_LISTS_OFFSET + (size_t)i * 8, (uint32_t)at);
        m_Sht[at] = 1;
        M_PutF32(at + 12, 4.0f);
        M_PutF32(at + 16, 8.0f);
        M_PutF32(at + 20, -(float)MATH_HALF_PI);
        M_PutF32(at + 24, 4.0f);
        const int16_t scripts[] = { 1, 2, -1 };
        M_Put(at + 30, scripts, sizeof(scripts));
        M_PutU32(at + 40, m_ShotUpdate);
        m_ShtSize += M_SHOT_SIZE;
        m_Sht[m_ShtSize++] = 0xff;
    }
}

static void M_BuildAnm(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0, 0, 24, 6);
    for (int32_t i = 0; i <= 0x4a; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, 1, 1000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static void M_BuildBulletAnm(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 512, 64, "@");
    for (int32_t i = 0; i < M_BULLET_SPRITE_COUNT; i++) {
        AnmBuilder_AddSprite(anm, i, 0, 0, 8, 8);
    }
    for (int32_t i = 0; i < M_BULLET_SCRIPT_COUNT; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        if (i == M_HIT_SPARK_SCRIPT) {
            // Draws one number into the first integer variable.
            const uint32_t draw[] = { 10000, 4 };
            AnmBuilder_Instr(anm, script, 40, 0, 1, draw, 2);
        }
        AnmBuilder_Instr(anm, script, 1, 1000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
}

static bool m_SpellActive;
static int32_t m_SpellId;
static BULLET_INPUT m_BulletInput;

// Sets up the player as character with partner, whose shot type is the
// same for every character and partner.
static void M_SetupAs(const CHARACTER character, const int32_t partner)
{
    m_Directory = TestDir_Prepare("player-character");
    char *const directory = m_Directory;
    M_BuildAnm();
    AnmBuilder_WriteFile(&m_Builder, directory, "pl00.anm");
    AnmBuilder_WriteFile(&m_Builder, directory, "pl01.anm");
    M_BuildBulletAnm();
    AnmBuilder_WriteFile(&m_Builder, directory, "bullet.anm");
    M_BuildShotType();
    const char *const shot_types[] = { "pl00a.sht", "pl00b.sht", "pl01a.sht" };
    for (size_t i = 0; i < ARRAY_SIZE(shot_types); i++) {
        Th11Data_WriteFile(directory, shot_types[i], m_Sht, m_ShtSize);
    }
    Th11Data_OpenFiles(directory);
    GfxRecorder_Start();
    Chain_Init();
    Session_Reset();
    Session_SetCharacter(character);
    Session_SetPartner(partner);
    Sound_Reset();
    GameTime_Resume();
    Random_Seed(123);
    Anm_Init(&g_HeapAllocator);
    Buttons_Play(0, 0, 0);
    EnemyPool_Reset();
    CHECK(Result_Log(Player_Register(), LOG_LEVEL_ERROR));
    memset(&m_BulletInput, 0, sizeof(m_BulletInput));
    m_BulletInput.player_pos = &g_Player->movement.pos;
    m_BulletInput.check_rectangle = Player_CheckRectangle;
    m_BulletInput.check_circle = Player_CheckCircle;
    m_BulletInput.spell_active = &m_SpellActive;
    m_BulletInput.spell_id = &m_SpellId;
    CHECK(Result_Log(BulletPool_Register(&m_BulletInput), LOG_LEVEL_ERROR));
    // The player fires only while the stage has an enemy. With no ECL file
    // loaded, it runs no script.
    const ENEMY_SPAWN spawn = {
        .pos = { M_ENEMY_X, M_ENEMY_Y, 0.0f },
        .life = M_ENEMY_LIFE,
    };
    CHECK(EnemyPool_Spawn(&spawn, -1) != nullptr);
}

static void M_Setup(void)
{
    M_SetupAs(CHARACTER_REIMU, 0);
}

static void M_Teardown(void)
{
    EnemyPool_Reset();
    ItemPool_Remove();
    BulletPool_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_ShotUpdate = SHOT_MOVE_NONE;
    memset(&fake_BombState, 0, sizeof(fake_BombState));
    m_SpellActive = false;
    m_SpellId = 0;
}

static void M_Run(const int32_t frames, const uint16_t word)
{
    for (int32_t i = 0; i < frames; i++) {
        Buttons_Play(word, 0, 0);
        Player_Update();
    }
}

static int32_t M_CountBullets(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        count += g_Player->shots.bullets[i].state != PLAYER_BULLET_FREE;
    }
    return count;
}

TEST(the_player_glides_in_from_the_bottom_edge)
{
    M_Setup();
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    CHECK(g_Player->movement.pos.y == 400.0f);
    M_Run(1, 0);
    CHECK(g_Player->movement.pos.y == 480.0f);
    M_Run(30, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    CHECK(g_Player->movement.pos.y == 440.0f);
    M_Run(30, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    CHECK(g_Player->movement.pos.y == 400.0f);
    M_Teardown();
}

TEST(a_stage_starts_with_the_player_alive_where_it_stands)
{
    M_Setup();
    Player_StartStage();
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    CHECK_EQ_INT(g_Player->state_timer.current, 0);
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, -1);
    M_Run(1, BUTTONS_MASK_up);
    CHECK(g_Player->movement.pos.y == 395.5f);
    M_Teardown();
}

TEST(the_player_ignores_the_buttons_until_the_glide_ends)
{
    M_Setup();
    const float x = g_Player->movement.pos.x;
    M_Run(30, BUTTONS_MASK_left | BUTTONS_MASK_shoot);
    CHECK(g_Player->movement.pos.x == x);
    CHECK_EQ_INT(M_CountBullets(), 0);
    M_Teardown();
}

TEST(the_alive_player_moves_with_the_buttons)
{
    M_Setup();
    M_Run(61, 0);
    const float x = g_Player->movement.pos.x;
    M_Run(1, BUTTONS_MASK_left);
    CHECK(g_Player->movement.pos.x < x);
    const float y = g_Player->movement.pos.y;
    M_Run(1, BUTTONS_MASK_up);
    CHECK(g_Player->movement.pos.y < y);
    M_Teardown();
}

TEST(the_alive_player_fires_while_shoot_is_held)
{
    M_Setup();
    M_Run(61, 0);
    CHECK_EQ_INT(M_CountBullets(), 0);
    M_Run(5, BUTTONS_MASK_shoot);
    CHECK(M_CountBullets() > 0);
    M_Teardown();
}

TEST(the_player_holds_fire_while_the_stage_has_no_enemy)
{
    M_Setup();
    M_Run(61, 0);
    EnemyPool_Reset();
    M_Run(5, BUTTONS_MASK_shoot | BUTTONS_MASK_focus);
    CHECK_EQ_INT(M_CountBullets(), 0);
    CHECK(!g_Player->movement.focused);
    M_Teardown();
}

// Fires one gravity shot, with or without a special running, and returns
// its vertical velocity after 5 frames. Sets updates to its update count.
static float M_GravityVelocity(const bool bomb, int32_t *const updates)
{
    m_ShotUpdate = SHOT_MOVE_GRAVITY;
    M_Setup();
    fake_BombState.running = bomb;
    M_Run(61, 0);
    M_Run(1, BUTTONS_MASK_shoot);
    M_Run(4, 0);
    const PLAYER_BULLET *const bullet = &g_Player->shots.bullets[0];
    *updates = bullet->timer.current;
    const float velocity = bullet->motion.velocity.y;
    M_Teardown();
    return velocity;
}

TEST(gravity_shots_are_pulled_up_harder_while_a_special_runs)
{
    int32_t updates = 0;
    const float plain = M_GravityVelocity(false, &updates);
    const float bomb = M_GravityVelocity(true, &updates);
    CHECK(updates > 0);
    const float pull = (0.6f - 0.38f) * (float)updates;
    CHECK(Math_Abs(plain - bomb - pull) < 0.001f);
}

TEST(a_cleared_stage_pulls_in_the_options_until_the_next_stage)
{
    M_Setup();
    Player_ClearStage();
    CHECK((g_Player->flags & PLAYER_FLAG_CLEARED) != 0);
    Player_StartStage();
    CHECK((g_Player->flags & PLAYER_FLAG_CLEARED) == 0);
    M_Teardown();
}

TEST(a_stage_brings_back_the_options_that_the_clear_took_away)
{
    M_Setup();
    M_Run(61, 0);
    // One option's worth of power.
    Session_SetPower(g_Session->player.power_unit);
    Player_RefreshOptions(Player_GetMovement());
    CHECK_EQ_INT(g_Player->movement.option_count, 1);
    Player_ClearStage();
    M_Run(30, 0);
    CHECK_EQ_INT(g_Player->movement.option_count, 0);
    CHECK(!g_Player->movement.options[0].active);
    Player_StartStage();
    CHECK_EQ_INT(g_Player->movement.option_count, 1);
    CHECK(g_Player->movement.options[0].active);
    M_Teardown();
}

TEST(the_item_boxes_follow_the_player_at_the_characters_sizes)
{
    static const struct {
        CHARACTER character;
        float collect;
        float attract;
        float focused;
        float half_hit;
        float item_speed;
    } rows[] = {
        { CHARACTER_REIMU, 15.0f, 30.0f, 50.0f, 1.0f, 5.0f },
        { CHARACTER_MARISA, 17.5f, 35.0f, 59.0f, 1.75f, 7.0f },
    };
    for (size_t i = 0; i < ARRAY_SIZE(rows); i++) {
        M_SetupAs(rows[i].character, 0);
        M_Run(61, 0);
        const VEC3 pos = g_Player->movement.pos;
        CHECK(g_Player->collect_min.x == pos.x - rows[i].collect);
        CHECK(g_Player->collect_max.y == pos.y + rows[i].collect);
        CHECK(g_Player->attract_min.x == pos.x - rows[i].attract);
        CHECK(g_Player->attract_max.y == pos.y + rows[i].attract);
        CHECK(g_Player->focused_min.x == pos.x - rows[i].focused);
        CHECK(g_Player->focused_max.y == pos.y + rows[i].focused);
        CHECK(g_Player->half_size.x == rows[i].half_hit);
        CHECK(g_Player->sizes.item_speed == rows[i].item_speed);
        M_Teardown();
    }
}

static ITEM_PLAYER m_ItemPlayer;

// Adds the item pool, reading the player, and lets the player glide in.
static void M_AddItems(void)
{
    memset(&m_ItemPlayer, 0, sizeof(m_ItemPlayer));
    m_ItemPlayer.collect_min = &g_Player->collect_min;
    m_ItemPlayer.collect_max = &g_Player->collect_max;
    m_ItemPlayer.attract_min = &g_Player->attract_min;
    m_ItemPlayer.attract_max = &g_Player->attract_max;
    m_ItemPlayer.focused_min = &g_Player->focused_min;
    m_ItemPlayer.focused_max = &g_Player->focused_max;
    m_ItemPlayer.mode = &g_Player->mode;
    CHECK(Result_Log(
        ItemPool_Register(Player_GetMovement(), &m_ItemPlayer),
        LOG_LEVEL_ERROR));
    M_Run(61, 0);
}

// Gives the player lives, and the item pool that a death drops into.
static void M_SetupDeath(const int32_t lives)
{
    M_Setup();
    SESSION state = *g_Session;
    state.player.lives = lives;
    Session_Restore(&state);
    M_AddItems();
}

// Drops an item far above the player and runs frames without buttons.
static ITEM_STATE M_RunStill(const int32_t frames)
{
    ItemPool_Spawn((VEC3) { 0, 100, 0 }, ITEM_POINT, 0xffffffff, 0, 0);
    M_Run(frames, 0);
    return g_ItemPool->items[0].state;
}

TEST(suika_attracts_the_items_after_10_still_frames)
{
    M_SetupAs(CHARACTER_REIMU, 1);
    M_AddItems();
    CHECK_EQ_INT(M_RunStill(11), ITEM_SEEKING);
    M_Teardown();
}

TEST(other_partners_leave_the_items_falling_when_still)
{
    M_Setup();
    M_AddItems();
    CHECK_EQ_INT(M_RunStill(11), ITEM_FALLING);
    M_Teardown();
}

static VEC3 M_Near(const float dx)
{
    const VEC3 pos = g_Player->movement.pos;
    return (VEC3) { pos.x + dx, pos.y, pos.z };
}

TEST(a_box_on_the_hitbox_hits_the_player)
{
    M_Setup();
    M_Run(M_START_INVULNERABLE_FRAMES, 0);
    const int32_t contact =
        Player_CheckRectangle(M_Near(0.0f), (VEC2) { 4.0f, 4.0f });
    CHECK_EQ_INT(contact, PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_HIT);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 6);
    M_Teardown();
}

TEST(the_player_starts_invulnerable_for_120_frames)
{
    M_Setup();
    CHECK_EQ_INT(
        g_Player->invulnerable_timer.current, M_START_INVULNERABLE_FRAMES);
    // The invulnerable player flashes blue on every third frame.
    for (int32_t frame = 1; frame < M_START_INVULNERABLE_FRAMES; frame++) {
        M_Run(1, 0);
        CHECK_EQ_INT(g_Player->primary.use_color2, frame % 3 == 1);
    }
    CHECK_EQ_INT(Player_CheckCircle(M_Near(0.0f), 2.0f), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    M_Run(1, 0);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 0);
    CHECK_EQ_INT(Player_CheckCircle(M_Near(0.0f), 2.0f), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_HIT);
    M_Teardown();
}

TEST(a_box_within_24_pixels_grazes_the_player)
{
    M_Setup();
    M_Run(61, 0);
    const int32_t contact =
        Player_CheckRectangle(M_Near(20.0f), (VEC2) { 4.0f, 4.0f });
    CHECK_EQ_INT(contact, PLAYER_CONTACT_GRAZE);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    M_Teardown();
}

TEST(a_box_further_away_misses_the_player)
{
    M_Setup();
    M_Run(61, 0);
    const int32_t contact =
        Player_CheckRectangle(M_Near(30.0f), (VEC2) { 4.0f, 4.0f });
    CHECK_EQ_INT(contact, PLAYER_CONTACT_NONE);
    M_Teardown();
}

TEST(a_circle_hits_grazes_or_misses_by_its_distance)
{
    M_Setup();
    M_Run(M_START_INVULNERABLE_FRAMES, 0);
    // The hit circle has the shot type's hit width, 2, as its radius; a
    // graze reaches 40 further.
    CHECK_EQ_INT(Player_CheckCircle(M_Near(43.0f), 2.0f), PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(Player_CheckCircle(M_Near(41.0f), 2.0f), PLAYER_CONTACT_GRAZE);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    CHECK_EQ_INT(Player_CheckCircle(M_Near(2.5f), 2.0f), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_HIT);
    M_Teardown();
}

TEST(a_hit_player_is_neither_hit_nor_grazed_again)
{
    M_Setup();
    M_Run(61, 0);
    Player_BeginCollision();
    const int32_t contact =
        Player_CheckRectangle(M_Near(0.0f), (VEC2) { 4.0f, 4.0f });
    CHECK_EQ_INT(contact, PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(Player_CheckCircle(M_Near(0.0f), 2.0f), PLAYER_CONTACT_NONE);
    M_Teardown();
}

TEST(an_invulnerable_player_is_touched_but_not_hit)
{
    M_SetupDeath(2);
    Player_BeginCollision();
    M_Run(41, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    CHECK(g_Player->invulnerable_timer.current > 0);
    CHECK_EQ_INT(Player_CheckCircle(M_Near(0.0f), 2.0f), PLAYER_CONTACT_HIT);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    M_Teardown();
}

TEST(a_hit_takes_a_life_after_8_frames_and_the_player_respawns)
{
    M_SetupDeath(2);
    Player_BeginCollision();
    M_Run(8, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_HIT);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    M_Run(1, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    CHECK_EQ_INT(g_Session->player.lives, 1);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 179);
    M_Run(29, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    M_Run(1, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    CHECK(g_Player->movement.pos.x == 0.0f);
    CHECK(g_Player->movement.pos.y == 480.0f);
    CHECK(g_Player->death_pos.y == 400.0f);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 279);
    M_Teardown();
}

TEST(a_death_adds_a_caution_to_the_hint_record_where_the_player_was)
{
    M_SetupDeath(2);
    // Earlier deaths in this file leave their cautions behind.
    Hint_Remove();
    Player_BeginCollision();
    M_Run(9, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    CHECK_EQ_INT(g_Hint->records[STAGE_1].count, 1);
    const HINT_TIP *const tip = &g_Hint->records[STAGE_1].tips[0];
    CHECK_EQ_STR(tip->text, "Caution!");
    CHECK(tip->pos.x == g_Player->movement.pos.x);
    CHECK(tip->pos.y == g_Player->movement.pos.y);
    Hint_Remove();
    M_Teardown();
}

TEST(a_death_in_a_replay_adds_no_caution)
{
    M_SetupDeath(2);
    Hint_Remove();
    Session_SetReplay(true);
    Player_BeginCollision();
    M_Run(9, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    CHECK_EQ_INT(g_Hint->records[STAGE_1].count, 0);
    Hint_Remove();
    M_Teardown();
}

TEST(a_death_clear_takes_life_from_the_cancellable_enemies_around)
{
    M_SetupDeath(2);
    const ENEMY_SPAWN near_spawn = { .pos = { 0.0f, 330.0f, 0.0f } };
    const ENEMY_SPAWN far_spawn = { .pos = { 0.0f, 300.0f, 0.0f } };
    ENEMY *const near = EnemyPool_Spawn(&near_spawn, -1);
    ENEMY *const far = EnemyPool_Spawn(&far_spawn, -1);
    near->flags |= ENEMY_FLAG_CANCELLABLE;
    far->flags |= ENEMY_FLAG_CANCELLABLE;
    near->life = 100000;
    far->life = 100000;
    Player_BeginCollision();
    M_Run(40, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    CHECK(near->life <= 1);
    CHECK_EQ_INT(far->life, 100000);
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        CHECK_EQ_INT(g_ItemPool->cancel_items[i].state, ITEM_FREE);
    }
    M_Teardown();
}

TEST(a_restricted_spell_card_shrinks_the_respawn_clear_of_enemies)
{
    M_SetupDeath(2);
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 450.0f, 0.0f } };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, -1);
    enemy->flags |= ENEMY_FLAG_CANCELLABLE;
    enemy->life = 100000;
    m_SpellActive = true;
    m_SpellId = BULLET_RESTRICTED_SPELL_FIRST;
    Player_BeginCollision();
    // A third of the first circle, 64 + 512 / 30 pixels, and 16 more
    // fall short of the enemy 50 pixels away.
    M_Run(40, 0);
    CHECK_EQ_INT(enemy->life, 100000);
    m_SpellActive = false;
    M_Run(1, 0);
    CHECK(enemy->life <= 1);
    M_Teardown();
}

TEST(a_death_redraws_the_lives_in_the_side_panel)
{
    M_SetupDeath(2);
    Gui_RefreshLives();
    CHECK(g_Gui->lives[2].shown);
    Player_BeginCollision();
    M_Run(9, 0);
    CHECK_EQ_INT(g_Session->player.lives, 1);
    CHECK(g_Gui->lives[0].shown);
    CHECK_EQ_INT(g_Gui->lives[0].pending_interrupt, 2);
    // The star after the last life shows the fragments of the next one.
    CHECK(g_Gui->lives[1].shown);
    CHECK_EQ_INT(g_Gui->lives[1].pending_interrupt, 7);
    CHECK(!g_Gui->lives[2].shown);
    M_Teardown();
}

// Draws one frame of the play area and returns how many quads it drew.
static int32_t M_DrawQuads(void)
{
    Render_Reset();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    const int32_t quads = GfxRecorder_QuadCount();
    Render_Shutdown();
    return quads;
}

TEST(the_player_is_hidden_while_it_dies)
{
    M_SetupDeath(2);
    Player_BeginCollision();
    M_Run(1, 0);
    CHECK_EQ_INT(M_DrawQuads(), 1);
    M_Run(8, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    CHECK_EQ_INT(M_DrawQuads(), 0);
    M_Run(30, 0);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_RESPAWNING);
    // The glide starts below the playfield, out of sight.
    M_Run(30, 0);
    CHECK_EQ_INT(M_DrawQuads(), 1);
    M_Teardown();
}

TEST(the_gauge_stays_empty_from_a_hit_until_the_player_is_alive)
{
    M_SetupDeath(2);
    Session_AddGauge(5000);
    Player_BeginCollision();
    CHECK_EQ_INT(g_Session->gauge.value, 5000);
    M_Run(1, 0);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    for (int32_t i = 0; i < 200; i++) {
        Session_AddGauge(5000);
        M_Run(1, 0);
        if (g_Player->mode == PLAYER_MODE_ALIVE) {
            break;
        }
        CHECK_EQ_INT(g_Session->gauge.value, 0);
    }
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    Session_AddGauge(5000);
    M_Run(1, 0);
    CHECK_EQ_INT(g_Session->gauge.value, 5000);
    M_Teardown();
}

TEST(the_hit_sparks_draw_from_the_effect_generator)
{
    M_SetupDeath(2);
    const uint32_t generated = g_Random->generated;
    const uint32_t effects = g_EffectRandom->generated;
    Player_BeginCollision();
    Anm_UpdatePrimary();
    CHECK_EQ_INT(g_Random->generated, generated);
    // Each of the 32 sparks draws a 32-bit number, two 16-bit draws.
    CHECK_EQ_INT(g_EffectRandom->generated, effects + 64);
    M_Teardown();
}

static int32_t m_OutOfLives;

static void M_CountOutOfLives(void *const arg, void *const data)
{
    m_OutOfLives++;
}

TEST(a_death_with_no_lives_left_ends_the_run)
{
    M_SetupDeath(0);
    m_OutOfLives = 0;
    CHECK(IS_OK(
        Hook_Subscribe(PLAYER_EVENT_OUT_OF_LIVES, M_CountOutOfLives, nullptr)));
    Player_BeginCollision();
    M_Run(30, 0);
    CHECK_EQ_INT(m_OutOfLives, 0);
    M_Run(11, 0);
    Hook_Unsubscribe(PLAYER_EVENT_OUT_OF_LIVES, M_CountOutOfLives, nullptr);
    CHECK_EQ_INT(g_Session->player.lives, -1);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    CHECK(m_OutOfLives > 0);
    M_Teardown();
}

static BOMB_INPUT m_BombInput;

// Readies an alive player with power, and a registered fake special.
static void M_SetupBomb(const int32_t power)
{
    M_SetupDeath(2);
    memset(&fake_BombState, 0, sizeof(fake_BombState));
    fake_BombState.input = &m_BombInput;
    CHECK(Result_Log(Session_SetPowerLimits(400, 100), LOG_LEVEL_ERROR));
    Session_SetPower(power);
}

TEST(bomb_starts_the_special_for_one_power_level)
{
    M_SetupBomb(250);
    M_Run(1, BUTTONS_MASK_bomb);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(g_Session->player.power, 150);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    M_Run(1, BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Session->player.power, 150);
    M_Teardown();
}

TEST(bomb_needs_a_power_level_and_a_registered_special)
{
    M_SetupBomb(99);
    M_Run(1, BUTTONS_MASK_bomb);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Session->player.power, 99);
    Session_SetPower(100);
    fake_BombState.input = nullptr;
    M_Run(1, BUTTONS_MASK_bomb);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Session->player.power, 100);
    M_Teardown();
}

TEST(a_bomb_in_the_first_8_hit_frames_saves_the_player)
{
    M_SetupBomb(100);
    Player_BeginCollision();
    M_Run(7, 0);
    M_Run(1, BUTTONS_MASK_bomb);
    CHECK(g_Bomb->running);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_ALIVE);
    CHECK_EQ_INT(g_Player->state_timer.current, 61);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.power, 0);
    M_Teardown();
}

TEST(a_bomb_on_the_9th_hit_frame_comes_too_late)
{
    M_SetupBomb(100);
    Player_BeginCollision();
    M_Run(8, 0);
    M_Run(1, BUTTONS_MASK_bomb);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_DYING);
    CHECK_EQ_INT(g_Session->player.lives, 1);
    M_Teardown();
}

TEST(the_player_leans_with_the_other_scripts_while_yukari_spares_it)
{
    M_Setup();
    M_Run(61, 0);
    M_Run(1, BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Player->primary.script_index, 3);
    M_Run(1, 0);
    Player_SetFlags(0, PLAYER_FLAG_SPARED);
    // 0x1d leans right in the other set; 0x1e returns from it.
    M_Run(1, BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Player->primary.script_index, 0x1d);
    M_Run(1, 0);
    CHECK_EQ_INT(g_Player->primary.script_index, 0x1e);
    M_Teardown();
}

TEST(the_special_sets_the_flags_mode_and_invulnerability)
{
    M_Setup();
    Player_SetFlags(0, PLAYER_FLAG_SPARED | PLAYER_FLAG_ARMED);
    Player_SetFlags(PLAYER_FLAG_ARMED, 0);
    CHECK_EQ_INT(g_Player->flags & PLAYER_FLAG_SPARED, PLAYER_FLAG_SPARED);
    CHECK_EQ_INT(g_Player->flags & PLAYER_FLAG_ARMED, 0);
    const int32_t frame = g_Player->state_timer.current;
    Player_SetMode(PLAYER_MODE_CLEARING);
    CHECK_EQ_INT(g_Player->mode, PLAYER_MODE_CLEARING);
    CHECK_EQ_INT(g_Player->state_timer.current, frame);
    Player_SetInvulnerableFrames(40);
    CHECK_EQ_INT(g_Player->invulnerable_timer.current, 40);
    CHECK_EQ_INT(g_Player->invulnerable_timer.previous, 39);
    M_Teardown();
}
