#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/bomb.h"
#include "th08/buttons.h"
#include "th08/data.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_START_X 192.0f
#define M_START_Y 384.0f
#define M_SHOOT 0x1
#define M_BOMB 0x2
#define M_FOCUS 0x4
#define M_UP 0x10
#define M_DOWN 0x20
#define M_LEFT 0x40
#define M_RIGHT 0x80
#define M_FIRST_SCRIPT 0x300
#define M_EFFECT_BOMB_AURA ((EFFECT_TYPE)23)
#define M_EFFECT_DEATH ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_EFFECT_GRAZE ((EFFECT_TYPE)(EFFECT_PARTICLE + 4))
#define M_EFFECT_FOCUS ((EFFECT_TYPE)29)
#define M_EFFECT_LAST_WORD ((EFFECT_TYPE)(EFFECT_RING + 24))
#define M_SLOT_BOMB_AURA 0
#define M_SLOT_FOCUS 2
#define M_SLOT_GAUGE_FULL 8
#define M_SLOT_LAST_WORD 0xb

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static char *m_Directory;
static PLAYER_RESULT m_Result; // what the update asked for, all frames merged

// Runs the player and keeps its result, as the game manager does.
static CHAIN_STATUS M_CalcPlayer(void *const arg)
{
    const PLAYER_RESULT result = Player_UpdateState();
    if (result.out_of_lives) {
        Session_SetOutOfLives(true);
        m_Result.out_of_lives = true;
    }
    Player_UpdateMove();
    return CHAIN_CONTINUE;
}

// Writes a player ANM file: the human's and the youkai's still and turning
// scripts, the shots' and the options', each showing a 16 by 16 sprite.
static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const uint32_t sprite = 0;
    for (int32_t i = 0; i < 0x20; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Writes a shot type: the focused files move at 1.5 focused, the others at
// 2, so a test tells which file a speed came from.
static void M_WriteSht(const char *const name, const bool focused_file)
{
    static const TH08_SHT_SHOT shot = {
        .interval = 4,
        .size_x = 12.0f,
        .size_y = 12.0f,
        .angle = -MATH_HALF_PI,
        .speed = 10.0f,
        .damage = 10,
        .script = 0,
        .sound = -1,
    };
    static const TH08_SHT_TABLE table = { 999, 1, &shot };
    const TH08_SHT sht = {
        .bombs = 3.0f,
        .bomb_window = 8,
        // The boxes, the item reach and line, the unused word, the speeds
        // and the item speed.
        .floats = {
            4.0f, 40.0f, 8.0f, 32.0f, 128.0f, 0.0f, 4.0f,
            focused_file ? 1.5f : 2.0f, 3.0f, focused_file ? 1.0f : 1.25f,
            1.0f,
        },
        .table_count = 1,
        .tables = &table,
    };
    size_t size;
    uint8_t *const bytes = Th08Data_BuildSht(&sht, &size);
    Th08Data_WriteFile(m_Directory, name, bytes, size);
    Mem_Free(bytes);
}

static void M_Reset(void)
{
    Ascii_SetSummaryInterrupt(0);
    Buttons_Clear();
    Buttons_ClearPlay();
    GameTime_Resume();
    memset(&fake_Bomb, 0, sizeof(fake_Bomb));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
    fake_Bomb.result.speed_scale = 1.0f;
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&m_Result, 0, sizeof(m_Result));
    Sound_Reset();
}

static void M_SetUp(const char *const case_name, const uint8_t character)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    for (int32_t i = 0; i < 4; i++) {
        char *const plain = Str_Format("ply0%da.sht", i);
        char *const focused = Str_Format("ply0%das.sht", i);
        char *const anm = Str_Format("player0%d.anm", i);
        M_WriteSht(plain, false);
        M_WriteSht(focused, true);
        M_WriteAnm(anm);
        Mem_Free(plain);
        Mem_Free(focused);
        Mem_Free(anm);
    }
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_Seed(99);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_Reset();
    Session_Reset();
    Session_SetCharacter(character);
    Session_SetStageFrames(100);
    Session_SetLives(2.0f);
    Session_SetBombs(3.0f);
    SESSION session = *g_Session;
    session.night.time_orbs_needed = 100;
    Session_Restore(&session);
    M_Reset();
    CHECK(Result_Log(Player_Register(M_CalcPlayer), LOG_LEVEL_ERROR));
}

static void M_TearDown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Chain_RunCalc();
    }
}

// Sets the player up past its start and its invulnerability, alive.
static void M_SetUpAlive(const char *const case_name, const uint8_t character)
{
    M_SetUp(case_name, character);
    M_Frames(240);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    M_Reset();
}

static VEC3 M_At(const float x, const float y)
{
    return (VEC3) { x, y, 0.0f };
}

static const VEC3 m_Small = { 2.0f, 2.0f, 0.0f };

static int32_t M_CountEffects(const EFFECT_TYPE type)
{
    int32_t count = 0;
    for (int32_t i = 0; i < fake_Effect.spawn_count && i < FAKE_MAX_CALLS;
         i++) {
        count += fake_Effect.spawns[i].type == type;
    }
    return count;
}

static bool M_Queued(const int32_t sound)
{
    for (int32_t i = 0; i < SOUND_QUEUE_SIZE; i++) {
        if (g_SoundEvents->queue[i] == sound) {
            return true;
        }
    }
    return false;
}

static void M_Hit(void)
{
    CHECK(
        Player_CheckHit(M_At(M_START_X, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
}

// Registration and the state

TEST(register_reads_the_shot_types_and_places_the_player_respawning)
{
    M_SetUp("register", SHOT_TYPE_BARRIER_TEAM);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    CHECK_EQ_INT(g_Player->state.timer.current, 120);
    CHECK(g_Player->pos.x == M_START_X && g_Player->pos.y == M_START_Y);
    CHECK(g_Player->box.hitbox_size.x == 2.0f);
    CHECK(g_Player->box.graze_size.x == 20.0f);
    CHECK(g_Player->box.collect_size.x == 16.0f);
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);
    CHECK_EQ_INT(g_Player->move.focused, 2);
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, -1);
    CHECK_EQ_INT(g_Player->damage_per_time_orb, 40);
    CHECK_EQ_INT(g_Player->vm.script_index, M_FIRST_SCRIPT);
    CHECK_EQ_INT(g_Session->gauge.max, 10000);
    CHECK_EQ_INT(g_Player->hit_areas[0].damage_interval, 1);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 1);
    M_TearDown();
}

TEST(a_youkai_alone_starts_in_front_with_its_own_sprite)
{
    M_SetUp("solo_youkai", SHOT_TYPE_YUKARI);
    CHECK_EQ_INT(g_Player->vm.script_index, M_FIRST_SCRIPT + 5);
    M_Frames(1);
    CHECK(Player_IsYoukai());
    M_TearDown();
}

TEST(a_human_alone_releases_a_time_orb_every_27_damage)
{
    M_SetUp("solo_human", SHOT_TYPE_REIMU);
    CHECK_EQ_INT(g_Player->damage_per_time_orb, 27);
    M_TearDown();
}

TEST(a_spell_card_practice_starts_after_10_frames_and_stays_vulnerable)
{
    M_SetUp("practice", SHOT_TYPE_BARRIER_TEAM);
    Player_Remove();
    Session_SetSpellCardPractice(true);
    CHECK(Result_Log(Player_Register(M_CalcPlayer), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Player->state.timer.current, 10);
    M_Frames(20);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    // The timer keeps the 30 of the respawn.
    M_Frames(1);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 29);
    M_Frames(29);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    M_TearDown();
}

TEST(invulnerability_blinks_and_ends_after_240_frames)
{
    M_SetUp("invulnerable", SHOT_TYPE_BARRIER_TEAM);
    M_Frames(1);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 239);
    CHECK(g_Player->vm.color == COLOR_WHITE);
    M_Frames(7);
    CHECK_EQ_INT(g_Player->state.timer.current, 232);
    CHECK(g_Player->vm.color == COLOR_ARGB(0xff, 0xf0, 0x20, 0x20));
    M_Frames(232);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    CHECK(g_Player->vm.color == COLOR_WHITE);
    M_TearDown();
}

TEST(a_respawn_clears_the_bullets_for_60_frames)
{
    M_SetUp("respawn_clear", SHOT_TYPE_BARRIER_TEAM);
    M_Frames(1);
    CHECK(Player_CheckHit(M_At(0.0f, 0.0f), m_Small) == PLAYER_CONTACT_CLEARED);
    CHECK_EQ_INT(g_Player->clear_item, -1);
    M_Frames(59);
    CHECK(Player_CheckHit(M_At(0.0f, 0.0f), m_Small) == PLAYER_CONTACT_CLEARED);
    M_Frames(1);
    CHECK(Player_CheckHit(M_At(0.0f, 0.0f), m_Small) == PLAYER_CONTACT_NONE);
    CHECK_EQ_INT(g_Player->clear_item, 6);
    M_TearDown();
}

// Movement and focus

TEST(the_player_moves_at_the_speeds_of_both_shot_types)
{
    M_SetUpAlive("speeds", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_LEFT);
    M_Frames(1);
    CHECK(g_Player->pos.x == M_START_X - 4.0f);
    Buttons_Play(M_UP | M_RIGHT);
    M_Frames(1);
    CHECK(g_Player->pos.x == M_START_X - 1.0f);
    CHECK(g_Player->pos.y == M_START_Y - 3.0f);
    // Focused speeds come from the focused file.
    Buttons_Play(M_FOCUS | M_DOWN);
    M_Frames(1);
    CHECK(g_Player->pos.y == M_START_Y - 1.5f);
    Buttons_Play(M_FOCUS | M_DOWN | M_LEFT);
    M_Frames(1);
    CHECK(g_Player->pos.x == M_START_X - 2.0f);
    CHECK(g_Player->pos.y == M_START_Y - 0.5f);
    M_TearDown();
}

TEST(down_wins_over_up_and_left_over_right)
{
    M_SetUpAlive("priority", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_UP | M_DOWN);
    M_Frames(1);
    CHECK(g_Player->pos.y == M_START_Y + 4.0f);
    CHECK_EQ_INT(g_Player->move.direction, 2);
    Buttons_Play(M_LEFT | M_RIGHT);
    M_Frames(1);
    CHECK(g_Player->pos.x == M_START_X - 4.0f);
    // A diagonal wins over both: up and left first.
    Buttons_Play(M_UP | M_DOWN | M_LEFT);
    M_Frames(1);
    CHECK_EQ_INT(g_Player->move.direction, 5);
    M_TearDown();
}

TEST(the_player_stays_in_the_player_area_with_its_boxes)
{
    M_SetUpAlive("area", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_DOWN | M_RIGHT);
    M_Frames(100);
    CHECK(g_Player->pos.x == 376.0f && g_Player->pos.y == 432.0f);
    CHECK(g_Player->box.hitbox_min.x == 374.0f);
    CHECK(g_Player->box.graze_max.y == 452.0f);
    CHECK(g_Player->box.collect_min.x == 360.0f);
    CHECK(g_Player->history[0].x == 376.0f);
    M_TearDown();
}

TEST(holding_focus_seven_frames_puts_the_youkai_in_front)
{
    M_SetUpAlive("switch", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_FOCUS);
    M_Frames(7);
    CHECK(!Player_IsYoukai());
    CHECK_EQ_INT(g_Player->move.focus_frames, 6);
    M_Frames(1);
    CHECK(Player_IsYoukai());
    CHECK_EQ_INT(g_Player->vm.script_index, M_FIRST_SCRIPT + 5);
    Buttons_Play(0);
    M_Frames(7);
    CHECK(Player_IsYoukai());
    M_Frames(1);
    CHECK(!Player_IsYoukai());
    CHECK_EQ_INT(g_Player->vm.script_index, M_FIRST_SCRIPT);
    M_TearDown();
}

TEST(a_switch_after_four_frames_sparks_and_the_aura_follows_focus)
{
    M_SetUpAlive("spark", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_FOCUS);
    M_Frames(1);
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_FOCUS), 1);
    CHECK(g_Player->effects.focus == &fake_Effect.reserved[M_SLOT_FOCUS]);
    CHECK(fake_Effect.reserved_types[M_SLOT_FOCUS] == EFFECT_PLAYER_AURA);
    Buttons_Play(0);
    M_Frames(1);
    CHECK(g_Player->effects.focus == nullptr);
    CHECK_EQ_INT(fake_Effect.reserved[M_SLOT_FOCUS].vm.pending_interrupt, 1);
    // Focus that held under 4 frames switches without a spark.
    Buttons_Play(M_FOCUS);
    M_Frames(1);
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_FOCUS), 1);
    M_TearDown();
}

TEST(a_character_alone_keeps_its_place_whatever_focus_does)
{
    M_SetUpAlive("solo", SHOT_TYPE_REIMU);
    Buttons_Play(M_FOCUS);
    M_Frames(10);
    CHECK(!Player_IsYoukai());
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_FOCUS), 0);
    M_TearDown();
}

TEST(the_shot_button_fires_for_20_frames_outside_a_dialogue)
{
    M_SetUpAlive("fire", SHOT_TYPE_BARRIER_TEAM);
    fake_Gui.msg_running = true;
    Buttons_Play(M_SHOOT);
    M_Frames(1);
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, -1);
    fake_Gui.msg_running = false;
    M_Frames(1);
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, 1);
    Buttons_Play(0);
    M_Frames(18);
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, 19);
    M_Frames(1);
    CHECK_EQ_INT(g_Player->shots.fire_timer.current, -1);
    M_TearDown();
}

// The gauge

TEST(firing_after_30_focused_frames_moves_the_gauge_to_the_front)
{
    M_SetUpAlive("drift", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_FOCUS);
    M_Frames(30);
    CHECK_EQ_INT(g_Player->gauge.idle.current, 30);
    // The idle frames pay out first, one a frame.
    Buttons_Play(M_FOCUS | M_SHOOT);
    M_Frames(30);
    CHECK_EQ_INT(g_Player->gauge.idle.current, 0);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    M_Frames(30);
    // A fifteenth of the frames shifted, rounded down: 0 + 0 + ... + 1.
    CHECK_EQ_INT(g_Player->gauge.shift.current, 30);
    CHECK_EQ_INT(g_Session->gauge.value, 15);
    M_TearDown();
}

TEST(the_gauge_drifts_back_after_30_frames_without_firing)
{
    M_SetUpAlive("drift_back", SHOT_TYPE_BARRIER_TEAM);
    Session_SetGauge(5000);
    Buttons_Play(M_FOCUS);
    M_Frames(30);
    CHECK_EQ_INT(g_Session->gauge.value, 5000);
    M_Frames(1);
    // Past high2, short of high1.
    CHECK_EQ_INT(g_Session->gauge.value, 4997);
    Session_SetGauge(-9);
    M_Frames(1);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    M_TearDown();
}

TEST(a_far_gauge_scores_100_a_frame_with_the_spell_circle)
{
    M_SetUpAlive("gauge_full", SHOT_TYPE_BARRIER_TEAM);
    Session_SetGauge(9000);
    const uint32_t score = g_Session->score.value;
    M_Frames(1);
    CHECK_EQ_INT((int32_t)(g_Session->score.value - score), 10);
    CHECK(
        g_Player->effects.gauge_full
        == &fake_Effect.reserved[M_SLOT_GAUGE_FULL]);
    Session_SetGauge(0);
    M_Frames(1);
    CHECK(g_Player->effects.gauge_full == nullptr);
    CHECK(!fake_Effect.reserved[M_SLOT_GAUGE_FULL].active);
    M_TearDown();
}

// Hits and grazes

TEST(a_bullet_on_the_hitbox_kills_and_opens_the_bomb_window)
{
    M_SetUpAlive("hit", SHOT_TYPE_MAGIC_TEAM);
    Session_SetGauge(3000);
    M_Hit();
    CHECK(g_Player->state.value == PLAYER_DYING);
    // 3 bombs: 18 frames, at most 15.
    CHECK_EQ_INT(g_Player->state.bomb_window, 15);
    CHECK_EQ_INT(g_Session->gauge.value, 0);
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_DEATH), 1);
    CHECK(M_Queued(SOUND_EFFECT_PLAYER_DEATH));
    CHECK(g_Player->vm.use_color2);
    CHECK(fake_Effect.reserved_types[M_SLOT_LAST_WORD] == M_EFFECT_LAST_WORD);
    const EFFECT *const ring = &fake_Effect.reserved[M_SLOT_LAST_WORD];
    CHECK(ring->always_updates);
    CHECK_EQ_INT(ring->vm.interp_length[ANM_INTERP_POS], 15);
    CHECK(!g_Session->fight.deathbomb_freeze);
    // Another hit only touches.
    M_Hit();
    CHECK_EQ_INT(g_Player->state.bomb_window, 15);
    M_TearDown();
}

TEST(a_bullet_past_the_hitbox_misses)
{
    M_SetUpAlive("miss", SHOT_TYPE_BARRIER_TEAM);
    CHECK(
        Player_CheckHit(M_At(M_START_X + 4.0f, M_START_Y), m_Small)
        == PLAYER_CONTACT_NONE);
    CHECK(g_Player->state.value == PLAYER_ALIVE);
    M_TearDown();
}

TEST(the_bomb_window_grows_in_a_spell_card_and_for_the_barrier_team)
{
    M_SetUpAlive("window", SHOT_TYPE_BARRIER_TEAM);
    Session_SetBombs(1.0f);
    M_Hit();
    // 6 frames, times 9 / 5.
    CHECK_EQ_INT(g_Player->state.bomb_window, 10);
    M_TearDown();

    M_SetUpAlive("window_card", SHOT_TYPE_MAGIC_TEAM);
    Session_SetBombs(2.0f);
    fake_SpellCard.state.active = true;
    M_Hit();
    CHECK_EQ_INT(g_Player->state.bomb_window, 24);
    CHECK(g_Session->fight.deathbomb_freeze);
    M_TearDown();

    M_SetUpAlive("window_none", SHOT_TYPE_MAGIC_TEAM);
    Session_SetBombs(0.0f);
    M_Hit();
    CHECK_EQ_INT(g_Player->state.bomb_window, 2);
    CHECK(fake_Effect.reserved_types[M_SLOT_LAST_WORD] == 0);
    M_TearDown();
}

TEST(the_life_goes_when_the_window_closes)
{
    M_SetUpAlive("window_close", SHOT_TYPE_MAGIC_TEAM);
    fake_SpellCard.state.active = true;
    Session_AddTimeOrbs(200);
    Session_SetPower(40.0f);
    M_Hit();
    M_Frames(29);
    CHECK(g_Player->state.last_word_ready);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    CHECK_EQ_INT(fake_Item.recycle_count, 1);
    M_Frames(1);
    CHECK_EQ_INT(fake_Item.spawn_count, 6);
    CHECK(fake_Item.spawns[0].type == ITEM_BIG_POWER);
    CHECK(fake_Item.spawns[0].state == ITEM_THROWN);
    CHECK(fake_Item.spawns[0].pos.x == M_START_X);
    CHECK(fake_Item.spawns[5].type == ITEM_POWER);
    CHECK_EQ_INT(fake_Item.recycle_count, 2);
    CHECK(!g_Player->state.last_word_ready);
    CHECK(!g_Session->fight.deathbomb_freeze);
    CHECK(!g_Player->vm.use_color2);
    CHECK(!fake_Effect.reserved[M_SLOT_LAST_WORD].active);
    CHECK(g_Session->stats.deaths == 1.0f);
    CHECK(g_Session->player.power == 24.0f);
    // 15 a frame through the window, then a tenth of what is left.
    CHECK_EQ_INT(g_Session->night.time_orbs, 0);
    M_TearDown();
}

TEST(a_death_drops_a_bomb_item_for_sakuya_with_a_bomb_left)
{
    M_SetUpAlive("window_close_bomb", SHOT_TYPE_SAKUYA);
    M_Hit();
    M_Frames(g_Player->state.bomb_window);
    CHECK_EQ_INT(fake_Item.spawn_count, 7);
    CHECK(fake_Item.spawns[6].type == ITEM_BOMB);
    M_TearDown();
}

TEST(the_player_shrinks_away_then_respawns_with_its_bombs)
{
    M_SetUpAlive("respawn", SHOT_TYPE_MAGIC_TEAM);
    Session_SetBombs(0.0f);
    M_Hit();
    M_Frames(2);
    Buttons_Play(M_LEFT);
    M_Frames(28);
    CHECK(g_Player->state.value == PLAYER_DYING);
    CHECK(g_Player->pos.x == M_START_X);
    M_Frames(1);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    CHECK(g_Player->pos.y == M_START_Y);
    CHECK(g_Session->player.lives == 1.0f);
    CHECK(g_Session->player.bombs == 3.0f);
    M_Frames(30);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);
    M_TearDown();
}

TEST(no_life_left_opens_the_continue_menu)
{
    M_SetUpAlive("continue", SHOT_TYPE_MAGIC_TEAM);
    Session_SetLives(0.0f);
    Session_SetBombs(0.0f);
    M_Hit();
    M_Frames(2);
    CHECK_EQ_INT(fake_Item.spawn_count, 5);
    CHECK(fake_Item.spawns[4].type == ITEM_FULL_POWER);
    CHECK(fake_Item.spawns[4].state == ITEM_THROWN);
    CHECK_EQ_INT(fake_Item.recycle_count, 1);
    M_Frames(29);
    CHECK(m_Result.out_of_lives);
    CHECK(g_Session->run.out_of_lives);
    CHECK(g_Player->state.value == PLAYER_RESPAWNING);
    M_TearDown();
}

TEST(a_graze_reaches_20_past_the_bullet_and_counts_by_the_gauge)
{
    M_SetUpAlive("graze", SHOT_TYPE_BARRIER_TEAM);
    CHECK(
        Player_CheckGraze(M_At(M_START_X + 40.0f, M_START_Y), m_Small)
        == PLAYER_CONTACT_BOX);
    CHECK_EQ_INT(g_Session->player.graze, 1);
    CHECK_EQ_INT(M_CountEffects(M_EFFECT_GRAZE), 1);
    CHECK(M_Queued(SOUND_EFFECT_GRAZE));
    CHECK(
        Player_CheckGraze(M_At(M_START_X + 42.0f, M_START_Y), m_Small)
        == PLAYER_CONTACT_NONE);
    Session_SetGauge(-9000);
    Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small);
    CHECK_EQ_INT(g_Session->player.graze, 4);
    M_TearDown();
}

TEST(a_graze_against_a_boss_at_the_high_gauge_drops_time_orbs)
{
    M_SetUpAlive("graze_orbs", SHOT_TYPE_BARRIER_TEAM);
    const VEC3 pos = M_At(M_START_X, M_START_Y);
    Session_SetGauge(g_Session->gauge.high1);
    Player_CheckGraze(pos, m_Small);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    Session_SetBoss(true);
    Player_CheckGraze(pos, m_Small);
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    CHECK(fake_Item.spawns[0].type == ITEM_GRAZE_TIME_ORB);
    CHECK(fake_Item.spawns[0].state == ITEM_HOMING);
    fake_SpellCard.state.active = true;
    Player_CheckGraze(pos, m_Small);
    CHECK_EQ_INT(fake_Item.spawn_count, 4);
    M_TearDown();
}

TEST(a_graze_with_the_youkai_in_front_moves_the_gauge)
{
    M_SetUpAlive("graze_youkai", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_FOCUS);
    M_Frames(8);
    Player_CheckGraze(M_At(M_START_X, M_START_Y), m_Small);
    CHECK_EQ_INT(g_Session->gauge.value, 100);
    M_TearDown();
}

TEST(a_laser_test_turns_the_player_into_the_laser)
{
    M_SetUpAlive("laser", SHOT_TYPE_BARRIER_TEAM);
    // The player sits 32 below the origin; a laser turned a quarter round
    // runs down from there.
    const VEC3 origin = M_At(M_START_X, M_START_Y - 32.0f);
    const VEC3 size = { 64.0f, 4.0f, 0.0f };
    Player_CheckLaserHit(
        M_At(M_START_X + 32.0f, M_START_Y - 32.0f), size, origin, MATH_HALF_PI,
        false);
    CHECK(g_Player->state.value == PLAYER_DYING);
    M_TearDown();
}

// Hit areas

TEST(hit_areas_clear_by_box_circle_and_turned_box)
{
    M_SetUpAlive("areas", SHOT_TYPE_BARRIER_TEAM);
    PLAYER_AREA *const circle =
        Player_AddHitAreaCircle(M_At(100.0f, 100.0f), 10.0f, 1.0f, 3, 2);
    CHECK(
        Player_CheckHit(M_At(109.0f, 100.0f), m_Small)
        == PLAYER_CONTACT_CLEARED);
    CHECK_EQ_INT(g_Player->clear_item, 2);
    CHECK_EQ_INT(circle->hits, 1);
    PLAYER_AREA *const turned =
        Player_AddHitArea(M_At(200.0f, 100.0f), 40.0f, 4.0f, 3, -1);
    turned->angle = MATH_HALF_PI;
    CHECK(
        Player_CheckHit(M_At(200.0f, 115.0f), m_Small)
        == PLAYER_CONTACT_CLEARED);
    CHECK(
        Player_CheckHit(M_At(215.0f, 100.0f), m_Small) == PLAYER_CONTACT_NONE);
    // The circle grows, and ends after its frames; the box never does.
    M_Frames(1);
    CHECK(circle->radius == 11.0f);
    M_Frames(2);
    CHECK(!circle->active);
    M_Frames(10);
    CHECK(turned->active);
    M_TearDown();
}

TEST(a_full_set_of_areas_reuses_the_last)
{
    M_SetUpAlive("areas_full", SHOT_TYPE_BARRIER_TEAM);
    PLAYER_AREA *area = nullptr;
    for (int32_t i = 0; i < PLAYER_AREA_COUNT + 2; i++) {
        area = Player_AddBombHitbox(M_At(0.0f, 0.0f), 1.0f, 1.0f, i, -1);
    }
    CHECK(area == &g_Player->bomb_hitboxes[PLAYER_AREA_COUNT - 1]);
    CHECK_EQ_INT(area->damage, PLAYER_AREA_COUNT + 1);
    M_TearDown();
}

TEST(the_update_resets_the_targets)
{
    M_SetUpAlive("targets", SHOT_TYPE_BARRIER_TEAM);
    Player_SetHomingTarget(M_At(1.0f, 2.0f));
    Player_SetAimTarget(M_At(3.0f, 4.0f));
    Player_MarkTargetFound();
    M_Frames(1);
    CHECK(g_Player->homing_target.x == -999.0f);
    CHECK(g_Player->aim_target.y == -999.0f);
    CHECK(!g_Player->target_found);
    M_TearDown();
}

TEST(remove_releases_the_sprites_and_the_shot_types)
{
    M_SetUp("remove", SHOT_TYPE_BARRIER_TEAM);
    Player_Remove();
    CHECK(g_Player->shot_type.tables == nullptr);
    CHECK_EQ_INT(g_AsciiText->summary_interrupt, 99);
    M_TearDown();
}

// Bombs

TEST(a_bomb_starts_on_the_button_and_holds_the_player)
{
    M_SetUpAlive("bomb", SHOT_TYPE_BARRIER_TEAM);
    fake_Bomb.result.invulnerable_frames = 200;
    fake_Bomb.result.speed_scale = 0.5f;
    Buttons_Play(M_BOMB);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bomb.start_count, 1);
    CHECK(!g_Bomb->youkai);
    CHECK(!g_Bomb->last_word);
    CHECK(g_Session->player.bombs == 2.0f);
    CHECK(g_Session->stats.bombs_used == 1.0f);
    CHECK(g_Session->fight.bomb);
    CHECK(g_Player->state.bomb_started);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 199);
    CHECK(fake_Effect.reserved_types[M_SLOT_BOMB_AURA] == M_EFFECT_BOMB_AURA);
    CHECK(g_Player->move.speed_scale_x == 0.5f);
    // 6 more frames of window, up to the shot type's 8.
    CHECK_EQ_INT(g_Player->state.bomb_window, 8);

    Buttons_Play(0);
    fake_Bomb.stop_at = 3;
    M_Frames(2);
    CHECK_EQ_INT(fake_Bomb.update_count, 2);
    CHECK(g_Player->state.bomb_started);
    CHECK(g_Session->fight.bomb);
    M_Frames(1);
    CHECK(!g_Session->fight.bomb);
    CHECK(g_Player->move.speed_scale_x == 1.0f);
    CHECK(g_Player->state.bomb_started);
    M_Frames(1);
    CHECK(!g_Player->state.bomb_started);
    CHECK_EQ_INT(fake_Bomb.start_count, 1);
    M_TearDown();
}

TEST(the_youkai_bomb_holds_focus_through_the_bomb)
{
    M_SetUpAlive("bomb_youkai", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_FOCUS);
    M_Frames(1);
    Buttons_Play(M_FOCUS | M_BOMB);
    M_Frames(1);
    CHECK(g_Bomb->youkai);
    Buttons_Play(0);
    M_Frames(10);
    CHECK_EQ_INT(g_Player->move.focused, 1);
    CHECK(g_Player->youkai);
    M_TearDown();
}

TEST(the_player_takes_the_place_and_sprite_that_the_bomb_asks)
{
    M_SetUpAlive("bomb_move", SHOT_TYPE_BARRIER_TEAM);
    Buttons_Play(M_FOCUS);
    M_Frames(8);
    CHECK_EQ_INT(g_Player->vm.script_index, M_FIRST_SCRIPT + 5);
    fake_Bomb.result.speed_scale = 0.0f;
    fake_Bomb.result.restarts_sprite = true;
    fake_Bomb.result.moves_player = true;
    fake_Bomb.result.player_pos = M_At(M_START_X, 400.0f);
    Buttons_Play(M_FOCUS | M_BOMB);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bomb.start_count, 1);
    CHECK_EQ_INT(g_Player->vm.script_index, M_FIRST_SCRIPT);
    CHECK(g_Player->pos.y == 400.0f);
    CHECK(g_Player->box.hitbox_min.y == 398.0f);

    fake_Bomb.result.restarts_sprite = false;
    fake_Bomb.result.player_pos = M_At(M_START_X, 100.0f);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bomb.update_count, 1);
    CHECK(g_Player->pos.y == 100.0f);
    fake_Bomb.result.moves_player = false;
    fake_Bomb.result.player_pos = M_At(M_START_X, 300.0f);
    M_Frames(1);
    CHECK(g_Player->pos.y == 100.0f);
    M_TearDown();
}

TEST(a_bomb_in_the_window_is_the_other_characters_last_word)
{
    M_SetUpAlive("last_word", SHOT_TYPE_BARRIER_TEAM);
    fake_Bomb.result.invulnerable_frames = 200;
    M_Hit();
    M_Frames(1);
    Buttons_Play(M_BOMB);
    M_Frames(1);
    CHECK(g_Bomb->last_word);
    CHECK(g_Bomb->youkai);
    // A Last Word takes two bombs.
    CHECK(g_Session->player.bombs == 1.0f);
    CHECK(g_Session->stats.bombs_used == 1.0f);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK(!g_Player->state.last_word_ready);
    CHECK(!g_Player->vm.use_color2);
    CHECK(!fake_Effect.reserved[M_SLOT_LAST_WORD].active);
    M_TearDown();

    M_SetUpAlive("last_word_one", SHOT_TYPE_BARRIER_TEAM);
    Session_SetBombs(1.0f);
    fake_SpellCard.state.active = true;
    M_Hit();
    CHECK(g_Session->fight.deathbomb_freeze);
    M_Frames(1);
    Buttons_Play(M_BOMB);
    M_Frames(1);
    CHECK(g_Bomb->last_word);
    CHECK(g_Session->player.bombs == 0.0f);
    CHECK(!g_Session->fight.deathbomb_freeze);
    M_TearDown();
}

TEST(spell_card_practice_buzzes_instead_of_bombing)
{
    M_SetUpAlive("bomb_practice", SHOT_TYPE_BARRIER_TEAM);
    Session_SetSpellCardPractice(true);
    Buttons_Play(M_BOMB);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bomb.start_count, 0);
    CHECK(g_Session->player.bombs == 3.0f);
    CHECK(M_Queued(SOUND_EFFECT_INVALID));
    M_TearDown();
}

TEST(a_hit_in_a_last_spell_forces_the_dissolve_bomb_two_frames_on)
{
    M_SetUpAlive("dissolve", SHOT_TYPE_MAGIC_TEAM);
    fake_Bomb.result.invulnerable_frames = 200;
    Session_SetLastSpell(SESSION_LAST_SPELL_RUNNING);
    Session_SetGauge(3000);
    M_Hit();
    CHECK(g_Player->state.value == PLAYER_DYING);
    CHECK_EQ_INT(g_Player->state.bomb_window, 2);
    CHECK(g_Player->state.dissolve_pending);
    CHECK_EQ_INT(g_Session->gauge.value, 3000);
    CHECK(!g_Player->vm.use_color2);
    // The Last Spell lets no bomb start on the button.
    Buttons_Play(M_BOMB);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bomb.start_count, 0);
    CHECK(M_Queued(SOUND_EFFECT_INVALID));
    CHECK_EQ_INT(g_Player->state.bomb_window, 1);
    Buttons_Play(0);
    M_Frames(1);
    CHECK_EQ_INT(fake_Bomb.start_count, 1);
    CHECK(g_Bomb->dissolve);
    CHECK(!g_Player->state.dissolve_pending);
    CHECK(g_Player->state.value == PLAYER_INVULNERABLE);
    CHECK_EQ_INT(g_Player->state.timer.current, 199);
    CHECK(g_Session->player.bombs == 3.0f);
    CHECK(g_Session->stats.bombs_used == 0.0f);
    CHECK(g_Session->player.lives == 2.0f);
    // 6 more frames of window, up to the shot type's 8.
    CHECK_EQ_INT(g_Player->state.bomb_window, 7);
    M_TearDown();
}
