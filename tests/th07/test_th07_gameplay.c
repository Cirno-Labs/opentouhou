#include "tests/host_fake.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "th07/buttons.h"
#include "th07/effect_pool.h"
#include "th07/enemy.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/scenes/gameplay.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "stg/chain.h"
#include "stg/random.h"
#include "stg/scene_strategy.h"

#include <string.h>

static char m_SongPath[] = "bgm/th07_02.mid";

static char m_Events[128];
static int32_t m_EventCount;
static char m_Fail;
static bool m_ReplayFails;
static int32_t m_PlayerGenerated;
static int32_t m_StageGenerated;
static uint16_t m_StageSeed;
static int32_t m_ReplayGenerated;
static uint16_t m_ReplaySeed;
static char m_EventAtItemReset; // the last event before ItemPool_Reset
static int32_t m_AfterCalls;
static SCENE_EVENT_START_ARGS m_Start;
static CHAIN_ELEM m_AfterElem;

// Holds the buttons of word and releases the others, as a calc reads them.
static void M_HoldButtons(const uint16_t word)
{
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(word);
    Buttons_Latch(&held);
    Buttons_Update();
}

static void M_Event(const char event)
{
    m_Events[m_EventCount++] = event;
    m_Events[m_EventCount] = '\0';
}

static RESULT M_Register(const char event)
{
    M_Event(event);
    return m_Fail == event ? FAIL("test setup failure") : OK;
}

static RESULT M_PlayerRegister(void)
{
    m_PlayerGenerated = g_Random->generated;
    return M_Register('P');
}

static RESULT M_StageRegister(void)
{
    m_StageGenerated = g_Random->generated;
    m_StageSeed = g_Random->seed;
    return M_Register('S');
}

static RESULT M_BulletRegister(void)
{
    return M_Register('B');
}

static void M_ItemReset(void)
{
    m_EventAtItemReset = m_EventCount > 0 ? m_Events[m_EventCount - 1] : '\0';
}

static void M_ItemUpdate(void)
{
    M_Event('i');
}

static void M_ItemSpawnDrops(void)
{
    M_Event('n');
}

static void M_ItemDraw(void)
{
    M_Event('y');
}

static void M_BulletUpdate(void)
{
    M_Event('u');
}

static void M_BulletClearToItems(void)
{
    M_Event('c');
}

static void M_BulletDrawLasers(void)
{
    M_Event('z');
}

static void M_BulletDrawBullets(void)
{
    M_Event('x');
}

static RESULT M_EnemyRegister(void)
{
    return M_Register('E');
}

static RESULT M_EnemyLoad(void)
{
    return M_Register('L');
}

static RESULT M_EffectRegister(void)
{
    return M_Register('F');
}

static RESULT M_GuiRegister(void)
{
    return M_Register('G');
}

static void M_StageRemove(void)
{
    M_Event('s');
}

static void M_BulletRemove(void)
{
    M_Event('b');
}

static void M_PlayerRemove(void)
{
    M_Event('p');
}

static void M_EnemyRemove(void)
{
    M_Event('e');
}

static void M_EnemyFree(void)
{
    M_Event('l');
}

static void M_EffectRemove(void)
{
    M_Event('f');
}

static void M_GuiRemove(void)
{
    M_Event('g');
}

static void M_ReplayEndStage(void)
{
    M_Event('r');
}

static RESULT M_ReplayRegister(const REPLAY_MODE mode, const char *const path)
{
    M_Event(mode == REPLAY_PLAY ? 'R' : 'W');
    if (mode == REPLAY_PLAY) {
        CHECK_EQ_STR(path, g_Gameplay->replay_path);
        Random_Seed(0x9876);
        m_ReplayGenerated = g_Random->generated;
        m_ReplaySeed = g_Random->seed;
    } else {
        CHECK_EQ_STR(path, "replay/th7_00.rpy");
    }
    return m_ReplayFails ? FAIL("test replay failure") : OK;
}

static void M_LoadScoreLists(void)
{
    M_Event('D');
}

static uint32_t M_GetHighScore(uint8_t *const continues)
{
    M_Event('H');
    *continues = 2;
    return 1234567;
}

static void M_QueueSound(const int32_t sound)
{
    M_Event(sound == SOUND_EFFECT_PAUSE ? 'Q' : '?');
}

static void M_PlayMusic(const char *const path)
{
    CHECK_EQ_STR(path, m_SongPath);
    M_Event('M');
}

static void M_StopMusic(void)
{
    M_Event('m');
}

static void M_PauseMusic(void)
{
    M_Event('Z');
}

// Checks that every fade out is to black, and returns the frames of the
// last one, or 0.
static int32_t M_FadeFrames(void)
{
    int32_t frames = 0;
    for (int32_t i = 0; i < fake_ScreenEffect.call_count; i++) {
        const FAKE_SCREEN_CALL *const call = &fake_ScreenEffect.calls[i];
        if (call->kind == FAKE_FADE_OUT) {
            CHECK_EQ_INT(call->color, 0);
            frames = call->duration;
        }
    }
    return frames;
}

static CHAIN_STATUS M_After(void *const arg)
{
    m_AfterCalls++;
    return CHAIN_CONTINUE;
}

static void M_Setup(void)
{
    Chain_Shutdown();
    Chain_Init();
    Playfield_Reset();
    static const SCENE_STRATEGY *const gameplay[] = { &g_SceneGameplay };
    CHECK(Result_Ignore(SceneStrategy_InitAll(gameplay, 1)));
    Gameplay_Reset();
    Progress_Reset();
    Session_Reset();
    Random_Seed(1234);
    Buttons_Clear();
    Buttons_ClearPlay();
    GameTime_SlowDown(0.5f);
    const SETTINGS settings = { .lives = 3 };
    Settings_Set(&settings);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.shot_type.bombs = 3.0f;
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_Item, 0, sizeof(fake_Item));
    m_EventAtItemReset = '\0';
    memset(&fake_EclFile, 0, sizeof(fake_EclFile));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Enemy, 0, sizeof(fake_Enemy));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Player, 0, sizeof(fake_Player));
    g_FakeHost.wall_clock = 0;
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&fake_Saves, 0, sizeof(fake_Saves));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    memset(&fake_ScreenEffect, 0, sizeof(fake_ScreenEffect));
    memset(&fake_Sound, 0, sizeof(fake_Sound));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    fake_Bullet.on_register = M_BulletRegister;
    fake_Bullet.on_remove = M_BulletRemove;
    fake_Item.on_reset = M_ItemReset;
    fake_Effect.on_register = M_EffectRegister;
    fake_Effect.on_remove = M_EffectRemove;
    fake_Enemy.on_register = M_EnemyRegister;
    fake_Enemy.on_remove = M_EnemyRemove;
    fake_Enemy.on_load = M_EnemyLoad;
    fake_Enemy.on_free = M_EnemyFree;
    fake_Gui.on_register = M_GuiRegister;
    fake_Gui.on_remove = M_GuiRemove;
    fake_Player.on_register = M_PlayerRegister;
    fake_Player.on_remove = M_PlayerRemove;
    fake_Replay.on_register = M_ReplayRegister;
    fake_Replay.on_end_stage = M_ReplayEndStage;
    fake_Saves.on_load_score_lists = M_LoadScoreLists;
    fake_Saves.on_get_high_score = M_GetHighScore;
    fake_Sound.on_queue = M_QueueSound;
    fake_Sound.on_play_music = M_PlayMusic;
    fake_Sound.on_stop_music = M_StopMusic;
    fake_Sound.on_pause_music = M_PauseMusic;
    fake_Stage.on_register = M_StageRegister;
    fake_Stage.on_remove = M_StageRemove;
    Session_SetDifficulty(1);
    Session_SetCharacter(1);
    Session_SetShotType(1);
    memset(&m_Start, 0, sizeof(m_Start));
    strcpy(m_Start.replay_path, "replay/test.rpy");
    Session_SetStageCleared(false);
    Session_SetRetried(false);
    m_EventCount = 0;
    m_Events[0] = '\0';
    m_Fail = '\0';
    m_ReplayFails = false;
    m_AfterCalls = 0;
    fake_Stage.state.data.song_paths[0] = m_SongPath;
}

// Begins gameplay as the scene driver does: on the event that the
// session's stage_cleared and retried stand for, starting a run of the
// session's kind from m_Start.
static RESULT M_Begin(void)
{
    if (g_Session->run.retried) {
        fake_Scene.stack.event = SCENE_EVENT_RETRY;
    } else if (g_Session->run.stage_cleared) {
        fake_Scene.stack.event = SCENE_EVENT_NEXT_STAGE;
    }
    if (g_Session->run.in_demo) {
        m_Start.kind = SCENE_EVENT_START_DEMO;
    } else if (g_Session->run.in_replay) {
        m_Start.kind = SCENE_EVENT_START_REPLAY;
    } else {
        m_Start.kind = SCENE_EVENT_START_GAME;
    }
    fake_Scene.stack.payload = &m_Start;
    fake_Scene.stack.payload_size = sizeof(m_Start);
    const RESULT result = SceneStrategy_Begin(&g_SceneGameplay, SCENE_TITLE);
    fake_Scene.stack.payload = nullptr;
    fake_Scene.stack.payload_size = 0;
    return result;
}

// Ends gameplay with no scene after it.
static void M_End(void)
{
    SceneStrategy_End(SCENE_NONE);
}

static void M_Start(void)
{
    CHECK(Result_Ignore(M_Begin()));
    Chain_InitElem(&m_AfterElem, M_After, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&m_AfterElem, 3)));
    m_EventCount = 0;
    m_Events[0] = '\0';
}

// Returns the generator after count draws of Rng_U32InRange.
static RANDOM_STATE M_After32(const RANDOM_STATE start, const int32_t count)
{
    RANDOM_STATE rng = start;
    for (int32_t i = 0; i < count; i++) {
        RandomReference_U32InRange(&rng, 100000);
    }
    return rng;
}

// Returns the cherry offset that a new game draws from start.
static int32_t M_CherryOffset(const RANDOM_STATE start)
{
    RANDOM_STATE rng = start;
    RandomReference_U32InRange(&rng, 0xffff);
    return (int32_t)RandomReference_U32InRange(&rng, 100000) + 6543;
}

TEST(new_game_registers_in_original_order)
{
    M_Setup();
    g_FakeHost.wall_clock = 1000;
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_STR(m_Events, "PDHSBELFGWM");
    CHECK(GameTime_GetSpeed() == 1.0f);
    g_FakeHost.wall_clock = 1300;
    Progress_AddPlayTime();
    CHECK_EQ_INT(g_Progress->play_stats.play_milliseconds, 300);
    CHECK_EQ_INT(g_Session->run.stage, 1);
    CHECK_EQ_INT(g_Session->run.shot_index, 3);
    CHECK(g_Session->run.playing);
}

TEST(registering_removes_the_items_after_the_bullets)
{
    M_Setup();
    M_Start();
    CHECK_EQ_INT(m_EventAtItemReset, 'B');
}

TEST(the_bullet_slot_runs_the_item_clears_then_the_bullets)
{
    M_Setup();
    M_Start();
    fake_Item.on_update = M_ItemUpdate;
    fake_Item.on_spawn_drops = M_ItemSpawnDrops;
    fake_Item.on_draw = M_ItemDraw;
    fake_Bullet.on_update = M_BulletUpdate;
    fake_Bullet.on_clear_to_items = M_BulletClearToItems;
    fake_Bullet.on_draw_lasers = M_BulletDrawLasers;
    fake_Bullet.on_draw_bullets = M_BulletDrawBullets;
    fake_Item.clears_to_ask = 2;
    fake_Bullet.calc(nullptr);
    CHECK_EQ_STR(m_Events, "icnicniun");
    m_EventCount = 0;
    m_Events[0] = '\0';
    fake_Bullet.draw(nullptr);
    CHECK_EQ_STR(m_Events, "zyx");
}

TEST(new_game_takes_the_checksum_numbers_in_order)
{
    M_Setup();
    const RANDOM_STATE start = *g_Random;
    CHECK(Result_Ignore(M_Begin()));
    // The block size and the 30 keys come before the player; the lives,
    // power, deaths and bombs used take two each after it.
    CHECK_EQ_INT(m_PlayerGenerated, 62);
    CHECK_EQ_INT(m_StageGenerated, 78);
    CHECK_EQ_INT(m_StageSeed, M_After32(start, 39).seed);
    CHECK_EQ_INT(g_Session->run.rng_seed, m_StageSeed);
    CHECK_EQ_INT(g_Session->cherry.offset, M_CherryOffset(start));
}

TEST(a_practice_past_stage_1_takes_two_more_for_the_power)
{
    M_Setup();
    Session_SetPractice(true);
    Session_SetStage(2);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(m_StageGenerated, 82);
    CHECK(g_Session->player.power == 128.0f);
    M_Setup();
    Session_SetPractice(true);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(m_StageGenerated, 78);
    CHECK(g_Session->player.power == 0.0f);
}

TEST(a_replay_takes_its_numbers_and_keeps_the_replay_seed)
{
    M_Setup();
    Session_SetReplay(true);
    Session_SetLives(5.0f);
    Session_SetRank(3);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_STR(m_Events, "PDHRSBELFGM");
    CHECK_EQ_INT(m_PlayerGenerated, 62);
    CHECK(g_Session->player.lives == 5.0f);
    CHECK_EQ_INT(m_ReplayGenerated, 0);
    CHECK_EQ_INT(m_StageSeed, m_ReplaySeed);
    CHECK_EQ_INT(m_StageGenerated, 4);
    CHECK_EQ_INT(g_Session->rank.value, 16);
}

TEST(a_failed_replay_returns_to_the_title)
{
    M_Setup();
    Session_SetReplay(true);
    m_ReplayFails = true;
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_EVENT_ABORT_GAME);
}

TEST(a_failed_replay_keeps_a_stage_that_begins_again)
{
    const SCENE_EVENT events[] = { SCENE_EVENT_NEXT_STAGE, SCENE_EVENT_RETRY };
    for (size_t i = 0; i < 2; i++) {
        M_Setup();
        fake_Scene.stack.event = events[i];
        Session_SetReplay(true);
        m_ReplayFails = true;
        CHECK(Result_Ignore(M_Begin()));
        CHECK_EQ_INT(fake_Scene.request_count, 0);
    }
}

TEST(new_game_sets_the_starting_counts)
{
    M_Setup();
    SETTINGS settings = *g_Settings;
    settings.slowdown = true;
    Settings_Set(&settings);
    SESSION session = *g_Session;
    session.score.value = 500;
    session.stats.deaths = 4.0f;
    session.stats.continues_used = 2;
    Session_Restore(&session);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Session->run.start_lives, 3);
    CHECK(g_Session->run.score_disabled);
    CHECK(g_Session->player.lives == 3.0f);
    CHECK(g_Session->player.bombs == 3.0f);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->score.high, 1234567);
    CHECK_EQ_INT(g_Session->score.high_continues, 2);
    CHECK_EQ_INT(g_Session->stats.continues_used, 0);
    CHECK(g_Session->stats.deaths == 0.0f);
    CHECK_EQ_INT(g_Session->player.next_extend_items, 50);
    CHECK_EQ_INT(g_Session->rank.min, 10);
    CHECK_EQ_INT(g_Session->rank.max, 32);
    CHECK(g_Playfield->player_area.width == 368.0f);
}

TEST(extra_and_practice_set_their_lives)
{
    M_Setup();
    SETTINGS settings = *g_Settings;
    settings.slowdown = true;
    Settings_Set(&settings);
    Session_SetDifficulty(4);
    Session_SetStage(6);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Session->run.start_lives, 2);
    CHECK(!g_Session->run.score_disabled);
    CHECK_EQ_INT(g_Session->player.next_extend_items, 200);
    CHECK_EQ_INT(g_Session->rank.min, 15);
    CHECK_EQ_INT(g_Session->rank.max, 16);
    M_Setup();
    Session_SetPractice(true);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Session->run.start_lives, 8);
    CHECK(g_Session->player.lives == 8.0f);
}

TEST(the_cherry_starts_by_difficulty)
{
    const int32_t maxes[] = { 200000, 200000, 250000, 300000, 400000, 400000 };
    const int32_t values[] = { 0, 0, 0, 0, 200000, 300000 };
    for (int32_t difficulty = 0; difficulty < 6; difficulty++) {
        M_Setup();
        Session_SetDifficulty(difficulty);
        SESSION session = *g_Session;
        session.cherry.value = 5;
        session.cherry.plus = 5;
        Session_Restore(&session);
        const int32_t offset = M_CherryOffset(*g_Random);
        CHECK(Result_Ignore(M_Begin()));
        CHECK_EQ_INT(g_Session->cherry.offset, offset);
        CHECK_EQ_INT(g_Session->cherry.max, offset + maxes[difficulty]);
        CHECK_EQ_INT(g_Session->cherry.value, offset + values[difficulty]);
        CHECK_EQ_INT(g_Session->cherry.plus, offset);
    }
}

TEST(a_practice_cherry_starts_full_past_stage_1)
{
    const int32_t maxes[] = { 250000, 250000, 300000, 350000, 400000, 450000 };
    for (int32_t stage = 0; stage < 6; stage++) {
        M_Setup();
        Session_SetPractice(true);
        Session_SetDifficulty(2);
        Session_SetStage(stage);
        const int32_t offset = M_CherryOffset(*g_Random);
        CHECK(Result_Ignore(M_Begin()));
        CHECK_EQ_INT(g_Session->cherry.max, offset + maxes[stage]);
        CHECK_EQ_INT(
            g_Session->cherry.value, offset + (stage == 0 ? 0 : maxes[stage]));
    }
}

TEST(a_practice_takes_its_high_score_and_counts_its_play)
{
    M_Setup();
    Session_SetPractice(true);
    Session_SetDifficulty(3);
    Session_SetStage(4);
    Progress_KeepPracticeScore(3, 4, 3, 7654);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Session->score.high, 7654);
    CHECK_EQ_INT(g_Session->score.high_continues, 0);
    CHECK_EQ_INT(g_Progress->practice[3][4][3].play_count, 1);
}

TEST(new_game_counts_the_play_retry_and_practice)
{
    M_Setup();
    Session_SetRetried(true);
    Session_SetPractice(true);
    CHECK(Result_Ignore(M_Begin()));
    const PLAY_COUNTS *const counts = g_Progress->play_stats.counts;
    CHECK_EQ_INT(counts[1].plays[0], 1);
    CHECK_EQ_INT(counts[6].plays[0], 1);
    CHECK_EQ_INT(counts[1].plays[4], 1);
    CHECK_EQ_INT(counts[6].plays[4], 1);
    CHECK_EQ_INT(counts[1].retries, 1);
    CHECK_EQ_INT(counts[6].retries, 1);
    CHECK_EQ_INT(counts[1].practices, 1);
    CHECK_EQ_INT(counts[6].practices, 1);
}

TEST(slow_mode_and_replays_count_no_play)
{
    M_Setup();
    SETTINGS settings = *g_Settings;
    settings.slowdown = true;
    Settings_Set(&settings);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].plays[0], 0);
    M_Setup();
    Session_SetReplay(true);
    Session_SetScoreDisabled(true);
    settings = *g_Settings;
    settings.slowdown = true;
    Settings_Set(&settings);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].plays[0], 0);
    CHECK(!g_Session->run.score_disabled);
}

TEST(a_next_stage_keeps_the_game)
{
    M_Setup();
    Session_SetStageCleared(true);
    Session_SetStage(2);
    SESSION session = *g_Session;
    session.score.value = 4321;
    session.score.step = 9;
    Session_Restore(&session);
    Session_SetHighScore(99, g_Session->score.high_continues);
    session = *g_Session;
    session.player.graze = 30;
    session.player.point_items = 40;
    session.rank.sub = 50;
    Session_Restore(&session);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_STR(m_Events, "PSBELFGWM");
    CHECK_EQ_INT(m_StageGenerated, 0);
    CHECK_EQ_INT(g_Session->run.stage, 3);
    CHECK_EQ_INT(g_Session->score.shown, 4321);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->score.step, 0);
    CHECK_EQ_INT(g_Session->score.high, 99);
    CHECK_EQ_INT(g_Session->player.graze, 0);
    CHECK_EQ_INT(g_Session->player.point_items, 0);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
}

TEST(stage_6_stops_the_music)
{
    M_Setup();
    Session_SetStageCleared(true);
    Session_SetStage(5);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_STR(m_Events, "PSBELFGWm");
}

TEST(a_stage_records_the_stages_cleared)
{
    M_Setup();
    Session_SetStageCleared(true);
    Session_SetStage(3);
    SESSION session = *g_Session;
    session.stats.continues_used = 1;
    Session_Restore(&session);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[1], 0);
    CHECK_EQ_INT(g_Progress->clears[3].with_continues[1], 3);
    M_End();
    session = *g_Session;
    session.stats.continues_used = 0;
    Session_Restore(&session);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[1], 4);
    M_End();
    Session_SetReplay(true);
    CHECK(Result_Ignore(M_Begin()));
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[1], 4);
}

TEST(a_failed_setup_fails_the_register)
{
    const char steps[] = "PSBELFG";
    for (size_t i = 0; i < strlen(steps); i++) {
        M_Setup();
        m_Fail = steps[i];
        CHECK(!Result_Ignore(M_Begin()));
    }
}

TEST(score_counts_up_by_a_32nd_from_1_to_its_limit)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 31;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.shown, 1);
    session = *g_Session;
    session.score.value = 100000000;
    session.score.step = 0;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.step, 0x8d55e);
    CHECK_EQ_INT(g_Session->score.shown, 1 + 0x8d55e);
    CHECK_EQ_INT(g_Session->score.high, 1234567);
    session = *g_Session;
    session.score.value = 1000;
    session.score.shown = 990;
    session.score.step = 3;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.shown, 993);
    session = *g_Session;
    session.score.step = 50;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.shown, 1000);
    CHECK_EQ_INT(g_Session->score.step, 0);
}

TEST(score_drops_back_to_the_shown_score)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.shown = 500;
    session.score.value = 0;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.value, 500);
    CHECK_EQ_INT(g_Session->score.shown, 500);
}

TEST(a_shown_score_past_the_high_score_raises_it)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.stats.continues_used = 3;
    session.score.shown = 1234567;
    session.score.value = 1234567 + 32 * 5;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.high, 1234567 + 5);
    CHECK_EQ_INT(g_Session->score.high_continues, 3);
}

TEST(score_caps_at_999999999_tens)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 1000000000;
    session.score.shown = 999999999;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.value, 999999999);
    CHECK_EQ_INT(g_Session->score.shown, 999999999);
}

TEST(remove_caps_the_score_and_shows_it_in_full)
{
    M_Setup();
    g_FakeHost.wall_clock = 1000;
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 1500000000;
    session.score.shown = 10;
    Session_Restore(&session);
    g_FakeHost.wall_clock = 1250;
    M_End();
    CHECK_EQ_STR(m_Events, "msbpelfgr");
    CHECK_EQ_INT(g_Session->score.value, 999999999);
    CHECK_EQ_INT(g_Session->score.shown, 999999999);
    CHECK(!g_Session->run.playing);
    // The play time added 250 and stopped, so it measures 1250 more from
    // the wall clock's start.
    Progress_AddPlayTime();
    CHECK_EQ_INT(g_Progress->play_stats.play_milliseconds, 500);
    CHECK_EQ_INT(g_Progress->play_stats.play_seconds, 1);
    CHECK_EQ_INT(g_Session->run.stage_frames, 0);
}

TEST(the_menu_button_pauses_and_puts_the_play_area_back)
{
    M_Setup();
    g_FakeHost.wall_clock = 1000;
    M_Start();
    fake_Playfield.area.x = 40.0f;
    M_HoldButtons(0x8);
    g_FakeHost.wall_clock = 1400;
    Chain_RunCalc();
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK_EQ_INT(fake_Scene.push_count, 1);
    CHECK_EQ_INT(fake_Replay.pause_marks, 1);
    CHECK(g_Playfield->area.x == 32.0f);
    CHECK(g_Playfield->viewport.x == 32.0f);
    CHECK(g_Playfield->viewport.max_z == 1.0f);
    CHECK_EQ_STR(m_Events, "ZQ");
    CHECK_EQ_INT(g_Progress->play_stats.play_milliseconds, 400);
    CHECK(!g_Session->run.playing);
    CHECK_EQ_INT(m_AfterCalls, 0);
    CHECK_EQ_INT(g_Session->run.stage_frames, 0);
}

TEST(stage_6_pauses_without_the_music_early)
{
    M_Setup();
    Session_SetStageCleared(true);
    Session_SetStage(5);
    M_Start();
    fake_GuiState.frames = 299;
    M_HoldButtons(0x8);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Events, "Q");
}

TEST(no_pause_in_a_demo_menu_or_dropped_calc)
{
    M_Setup();
    M_Start();
    Session_SetScoreDisabled(true);
    fake_Bullet.count = 320;
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK(g_Gameplay->calc_dropped);
    M_HoldButtons(0x8);
    Chain_RunCalc();
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(!g_Gameplay->calc_dropped);
    Session_SetScoreDisabled(false);
    Session_SetOutOfLives(true);
    Chain_RunCalc();
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    Session_SetOutOfLives(false);
    Session_SetDemo(true);
    Chain_RunCalc();
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
}

TEST(a_running_game_counts_its_frames)
{
    M_Setup();
    M_Start();
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->run.stage_frames, 2);
    CHECK_EQ_INT(m_AfterCalls, 2);
    CHECK(g_Session->run.playing);
}

TEST(a_demo_fades_out_and_returns_at_its_fade_frame)
{
    M_Setup();
    Session_SetDemo(true);
    strcpy(m_Start.replay_path, "data/demo/demorpy0.rpy");
    m_Start.demo_fade_frame = 4;
    M_Start();
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_FadeFrames(), 0);
    Chain_RunCalc();
    CHECK_EQ_INT(M_FadeFrames(), 120);
    CHECK(fake_Sound.music_fade == 3.0f);
    for (int32_t i = 0; i < 119; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    CHECK_EQ_INT(m_AfterCalls, 123);
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Scene.done_count, 1);
    CHECK_EQ_INT(m_AfterCalls, 123);
}

TEST(any_button_ends_a_demo)
{
    M_Setup();
    Session_SetDemo(true);
    M_Start();
    M_HoldButtons(0x100);
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Scene.done_count, 1);
    CHECK_EQ_INT(g_Gameplay->demo_frames, 1);
}

// Returns the calcs of the first calcs that slow playback drops at fps.
static int32_t M_SlowPlaybackDrops(const int16_t fps, const int32_t calcs)
{
    M_Setup();
    Session_SetReplay(true);
    Replay_SetSpeed(REPLAY_SPEED_SLOW);
    M_Start();
    fake_Replay.playback.fps = fps;
    for (int32_t i = 0; i < calcs; i++) {
        Chain_RunCalc();
    }
    return calcs - m_AfterCalls;
}

TEST(slow_playback_drops_calcs_by_the_frame_rate)
{
    CHECK_EQ_INT(M_SlowPlaybackDrops(19, 12), 8);
    CHECK_EQ_INT(M_SlowPlaybackDrops(19, 1), 1);
    CHECK_EQ_INT(M_SlowPlaybackDrops(20, 12), 6);
    CHECK_EQ_INT(M_SlowPlaybackDrops(29, 1), 1);
    CHECK_EQ_INT(M_SlowPlaybackDrops(30, 12), 4);
    CHECK_EQ_INT(M_SlowPlaybackDrops(39, 2), 0);
    CHECK_EQ_INT(M_SlowPlaybackDrops(40, 12), 2);
    CHECK_EQ_INT(M_SlowPlaybackDrops(49, 5), 0);
    CHECK_EQ_INT(M_SlowPlaybackDrops(50, 12), 0);
    CHECK_EQ_INT(g_Gameplay->drop_frames, 12);
}

TEST(slow_playback_drops_nothing_during_dialogue)
{
    M_Setup();
    Session_SetReplay(true);
    Replay_SetSpeed(REPLAY_SPEED_SLOW);
    fake_Gui.msg_running = true;
    M_Start();
    fake_Replay.playback.fps = 10;
    for (int32_t i = 0; i < 6; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(m_AfterCalls, 6);
    CHECK_EQ_INT(g_Gameplay->drop_frames, 0);
}

// Returns the calcs of 60 that slow mode drops with bullets in play.
static int32_t M_SlowModeDrops(const int32_t bullets)
{
    M_Setup();
    M_Start();
    Session_SetScoreDisabled(true);
    fake_Bullet.count = bullets;
    int32_t dropped = 0;
    for (int32_t i = 0; i < 60; i++) {
        Chain_RunCalc();
        dropped += g_Gameplay->calc_dropped;
    }
    CHECK_EQ_INT(dropped, 60 - m_AfterCalls);
    return dropped;
}

TEST(slow_mode_drops_calcs_by_the_bullet_count)
{
    CHECK_EQ_INT(M_SlowModeDrops(320), 20);
    CHECK_EQ_INT(M_SlowModeDrops(319), 15);
    CHECK_EQ_INT(M_SlowModeDrops(224), 15);
    CHECK_EQ_INT(M_SlowModeDrops(223), 12);
    CHECK_EQ_INT(M_SlowModeDrops(128), 12);
    CHECK_EQ_INT(M_SlowModeDrops(127), 0);
    CHECK_EQ_INT(g_Gameplay->drop_frames, 0);
}

TEST(a_dropped_calc_still_counts_the_score)
{
    M_Setup();
    M_Start();
    Session_SetScoreDisabled(true);
    fake_Bullet.count = 320;
    Chain_RunCalc();
    Chain_RunCalc();
    SESSION session = *g_Session;
    session.score.value = 64;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK(g_Gameplay->calc_dropped);
    CHECK_EQ_INT(g_Session->score.shown, 2);
    CHECK_EQ_INT(g_Session->run.stage_frames, 2);
}

// Ends the stage through the gui's slot at stage on difficulty, with shot
// index 3 and a score of 12345.
static void M_EndStage(const int32_t stage, const int32_t difficulty)
{
    Session_SetStage(stage);
    Session_SetDifficulty(difficulty);
    Session_SetShotIndex(3);
    SESSION session = *g_Session;
    session.score.value = 12345;
    Session_Restore(&session);
    fake_Scene.request_count = 0;
    fake_Scene.last_request = (SCENE_EVENT)-1;
    fake_Gui.result = (GUI_RESULT) { .stage_ended = true };
    fake_Gui.calc(nullptr);
    fake_Gui.result = (GUI_RESULT) {};
}

TEST(the_end_of_a_stage_goes_on_to_the_next_stage)
{
    M_Setup();
    M_Start();
    M_EndStage(3, 1);
    CHECK_EQ_INT(g_Session->score.shown, 12345);
    CHECK_EQ_INT(fake_Gui.next_stage_shown, 1);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    fake_Gui.result = (GUI_RESULT) { .next_stage = true };
    fake_Gui.calc(nullptr);
    CHECK_EQ_INT(fake_Scene.request_count, 1);
    CHECK(fake_Scene.last_request == SCENE_EVENT_NEXT_STAGE);
    M_End();
}

TEST(the_end_of_a_stage_picks_the_scene_by_mode)
{
    static const struct {
        int32_t stage;
        int32_t difficulty;
        bool practice;
        bool replay;
        SCENE_EVENT scene;
        bool cleared;
    } cases[] = {
        { 3, 1, true, false, SCENE_EVENT_ENTER_SCORE, false },
        { 3, 1, false, true, SCENE_EVENT_REPLAY_END, false },
        { 6, 1, false, false, SCENE_EVENT_GAME_CLEAR, true },
        { 6, 1, false, true, SCENE_EVENT_REPLAY_END, false },
        { 7, 4, false, false, SCENE_EVENT_ENTER_SCORE, true },
        { 8, 5, false, false, SCENE_EVENT_ENTER_SCORE, true },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_Setup();
        M_Start();
        Session_SetPractice(cases[i].practice);
        Session_SetReplay(cases[i].replay);
        M_EndStage(cases[i].stage, cases[i].difficulty);
        CHECK(fake_Scene.last_request == cases[i].scene);
        CHECK(g_Session->run.game_cleared == cases[i].cleared);
        CHECK_EQ_INT(g_Session->score.shown, 12345);
        CHECK_EQ_INT(fake_Gui.next_stage_shown, 0);
        M_End();
    }
}

TEST(a_replay_with_the_next_stage_goes_on)
{
    M_Setup();
    M_Start();
    Session_SetReplay(true);
    fake_Replay.has_stage[3] = true;
    M_EndStage(3, 1);
    CHECK(fake_Scene.last_request == SCENE_EVENT_REPLAY_END);
    fake_Replay.has_stage[4] = true;
    M_EndStage(3, 1);
    CHECK_EQ_INT(fake_Gui.next_stage_shown, 1);
    CHECK_EQ_INT(fake_Scene.request_count, 0);
    M_End();
}

TEST(clearing_extra_and_phantasm_counts_the_clear)
{
    M_Setup();
    M_Start();
    M_EndStage(7, 4);
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[4], 99);
    CHECK_EQ_INT(g_Progress->play_stats.counts[4].clears, 1);
    M_End();
    M_Setup();
    M_Start();
    M_EndStage(8, 5);
    CHECK_EQ_INT(g_Progress->clears[3].no_continues[4], 0);
    CHECK_EQ_INT(g_Progress->play_stats.counts[5].clears, 1);
    M_End();
    M_Setup();
    M_Start();
    M_EndStage(6, 3);
    CHECK_EQ_INT(g_Progress->play_stats.counts[3].clears, 0);
    M_End();
}

TEST(only_a_phantasm_replay_is_saved_again)
{
    M_Setup();
    M_Start();
    Session_SetReplay(true);
    M_EndStage(8, 5);
    CHECK_EQ_INT(fake_Replay.resave_count, 1);
    CHECK(fake_Scene.last_request == SCENE_EVENT_REPLAY_END);
    M_End();
    M_Setup();
    M_Start();
    Session_SetReplay(true);
    M_EndStage(7, 4);
    CHECK_EQ_INT(fake_Replay.resave_count, 0);
    CHECK_EQ_INT(g_Progress->play_stats.counts[4].clears, 0);
    M_End();
}

TEST(a_stage_clear_opens_the_bonus)
{
    M_Setup();
    M_Start();
    fake_Gui.result = (GUI_RESULT) { .stage_cleared = true };
    fake_Gui.calc(nullptr);
    CHECK_EQ_INT(fake_Scene.push_count, 1);
    CHECK_EQ_INT(fake_Scene.last_push, SCENE_EVENT_STAGE_CLEAR);
    M_End();
}
