#include "tests/chain_probe.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "th06/bullet_pool.h"
#include "th06/buttons.h"
#include "th06/effect_pool.h"
#include "th06/enemy.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/item_pool.h"
#include "th06/player.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/scenes/gameplay.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"

#include "core/base/color.h"
#include "stg/random.h"
#include "stg/scene_strategy.h"

#include <string.h>

static STAGE m_Stage;
const STAGE *const g_Stage = &m_Stage;

static char m_SongPath[] = "bgm/th06_02.mid";

static SCENE_EVENT m_Event;
static bool m_Paused;
static char m_Events[128];
static int32_t m_EventCount;
static char m_Fail;
static bool m_ReplayFailed;
static bool m_RestoreReplay;
static int32_t m_LoadGenerated;
static int32_t m_StageGenerated;
static int32_t m_ReplayGenerated;
static int32_t m_FadeFrames;
static uint32_t m_FadeColor;
static int32_t m_AfterCalls;
static int32_t m_FrameResets;
static CHAIN_ELEM m_AfterElem;
static CHAIN_STATUS (*m_BulletCalc)(void *arg);
static CHAIN_STATUS (*m_BulletDraw)(void *arg);
static int32_t m_ItemClears; // the item updates left that ask for a clear
static char m_EventAtItemReset; // the last event before ItemPool_Reset

// Holds or releases the buttons of mask, as a calc reads them.
static void M_SetButton(const uint16_t mask, const bool down)
{
    const uint16_t word =
        down ? g_Buttons->word | mask : g_Buttons->word & (uint16_t)~mask;
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(word);
    Buttons_Latch(&held);
    Buttons_Update();
}

static CHAIN_STATUS (*m_GuiCalc)(void *arg);
static GUI_RESULT m_GuiResult;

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

// Shows the event and the payload that the tests set to the gameplay
// scene; no driver runs.
static SCENE_STACK m_Stack;
const SCENE_STACK *const g_SceneStack = &m_Stack;

void Scene_NotifyWith(
    const SCENE_EVENT event, const void *const payload, const size_t size)
{
    m_Event = event;
    m_Paused |= event == SCENE_EVENT_PAUSE;
}

void Scene_Notify(const SCENE_EVENT event)
{
    Scene_NotifyWith(event, nullptr, 0);
}

bool Scene_IsOpen(const SCENE scene)
{
    return scene == SCENE_PAUSE && m_Paused;
}

RESULT Stage_Register(void)
{
    m_StageGenerated = g_Random->generated;
    return M_Register('S');
}

RESULT Player_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    return M_Register('P');
}

RESULT BulletPool_Register(
    CHAIN_STATUS (*const calc)(void *arg),
    CHAIN_STATUS (*const draw)(void *arg))
{
    m_BulletCalc = calc;
    m_BulletDraw = draw;
    return M_Register('B');
}

BULLET_DROPS BulletPool_Update(void)
{
    M_Event('u');
    return (BULLET_DROPS) {};
}

BULLET_DROPS BulletPool_ClearAllToItems(void)
{
    M_Event('c');
    return (BULLET_DROPS) {};
}

void BulletPool_DrawLasers(void)
{
    M_Event('z');
}

void BulletPool_DrawBullets(void)
{
    M_Event('x');
}

void ItemPool_Reset(void)
{
    m_EventAtItemReset = m_EventCount > 0 ? m_Events[m_EventCount - 1] : '\0';
}

ITEM_RESULT ItemPool_Update(void)
{
    M_Event('i');
    const bool clear = m_ItemClears > 0;
    m_ItemClears--;
    return (ITEM_RESULT) { .clear_bullets = clear };
}

void ItemPool_SpawnDrops(const ITEM_DROP *const drops, const int32_t count)
{
    M_Event('n');
}

void ItemPool_Draw(void)
{
    M_Event('y');
}

RESULT EnemyPool_Register(void)
{
    return M_Register('E');
}

RESULT EnemyPool_Load(void)
{
    return M_Register('L');
}

RESULT EffectPool_Register(void)
{
    return M_Register('F');
}

RESULT Gui_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    m_GuiCalc = calc;
    return M_Register('G');
}

GUI_RESULT Gui_Update(void)
{
    return m_GuiResult;
}

RESULT Gui_RegisterDraw(void)
{
    return OK;
}

void Gui_RedrawHud(void)
{
    M_Event('h');
}

void Stage_Remove(void)
{
    M_Event('s');
}

void BulletPool_Remove(void)
{
    M_Event('b');
}

void Player_Remove(void)
{
    M_Event('p');
}

PLAYER_RESULT Player_UpdateState(void)
{
    return (PLAYER_RESULT) {};
}

void Player_UpdateMove(void)
{
}

void ItemPool_DropDeathItems(const VEC3 pos, const bool last_life)
{
}

void BulletPool_ClearAll(void)
{
}

void EnemyPool_Remove(void)
{
    M_Event('e');
}

void EnemyPool_Free(void)
{
    M_Event('l');
}

void EffectPool_Remove(void)
{
    M_Event('f');
}

void Gui_Remove(void)
{
    M_Event('g');
}

void Gui_RemoveDraw(void)
{
}

void Replay_Discard(void)
{
}

// Keeps the text: the test loads no sprites.
void Ascii_Reset(void)
{
}

void Replay_EndStage(void)
{
    M_Event('r');
}

RESULT Replay_Register(const REPLAY_MODE mode, const char *const path)
{
    M_Event(mode == 1 ? 'R' : 'W');
    m_ReplayGenerated = g_Random->generated;
    if (m_RestoreReplay) {
        Random_Seed(0x9876);
        SESSION session = *g_Session;
        session.score.shown = 20000000;
        session.score.value = 20000000;
        Session_Restore(&session);
        Session_SetPower(80);
        Session_SetRank(19);
    }
    return m_ReplayFailed ? FAIL("test replay failure") : OK;
}

const SCORE_FILE *Saves_GetScoreFile(void)
{
    return nullptr;
}

uint32_t Saves_GetHighScore(
    const SCORE_FILE *const file, const int32_t shot, const int32_t difficulty)
{
    M_Event('D');
    m_LoadGenerated = g_Random->generated;
    return 1234567;
}

void Saves_LoadSpellCards(
    const SCORE_FILE *const file, SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT])
{
}

void Saves_LoadClears(
    const SCORE_FILE *const file, CLEARS clears[SCORE_SHOT_COUNT])
{
    for (int32_t i = 0; i < SCORE_SHOT_COUNT; i++) {
        memset(clears[i].without_continues, 1, 5);
        memset(clears[i].with_continues, 1, 5);
    }
}

void Saves_LoadPractice(
    const SCORE_FILE *const file,
    PRACTICE_SCORE practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                           [SCORE_PRACTICE_DIFFICULTY_COUNT])
{
    for (int32_t i = 0; i < SCORE_SHOT_COUNT; i++) {
        for (int32_t j = 0; j < SCORE_STAGE_COUNT; j++) {
            for (int32_t k = 0; k < SCORE_PRACTICE_DIFFICULTY_COUNT; k++) {
                practice[i][j][k].score = 555;
            }
        }
    }
}

void Saves_ResetFrames(void)
{
    m_FrameResets++;
}

void ScreenEffect_FadeOut(const int32_t duration, const uint32_t color)
{
    m_FadeFrames = duration;
    m_FadeColor = color;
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
    GameTime_Freeze(false);
    Playfield_Reset();
    memset(&m_Stack, 0, sizeof(m_Stack));
    static const SCENE_STRATEGY *const gameplay[] = { &g_SceneGameplay };
    CHECK(Result_Ignore(SceneStrategy_InitAll(gameplay, 1)));
    Session_Reset();
    Random_Seed(1234);
    Buttons_Clear();
    Session_SetDifficulty(1);
    Session_SetLives(3);
    Session_SetBombs(2);
    m_Event = SCENE_EVENT_START;
    m_Paused = false;
    Session_SetStageCleared(false);
    m_EventCount = 0;
    m_Events[0] = '\0';
    m_Fail = '\0';
    m_ReplayFailed = false;
    m_RestoreReplay = false;
    m_FadeFrames = 0;
    m_FadeColor = COLOR_WHITE;
    m_AfterCalls = 0;
    m_GuiCalc = nullptr;
    memset(&m_GuiResult, 0, sizeof(m_GuiResult));
    m_FrameResets = 0;
    m_ItemClears = 0;
    m_EventAtItemReset = '\0';
    m_Stage.data.song_paths[0] = m_SongPath;
    Sound_Reset();
}

static void M_Start(void)
{
    CHECK(Result_Ignore(SceneStrategy_Begin(&g_SceneGameplay, SCENE_TITLE)));
    Chain_InitElem(&m_AfterElem, M_After, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&m_AfterElem, 6)));
}

TEST(new_game_initializes_records_and_registers_in_original_order)
{
    M_Setup();
    RANDOM_STATE expected = *g_Random;
    uint16_t random_values[32];
    for (int32_t i = 0; i < 2048; i++) {
        const uint16_t value = RandomReference_U16(&expected);
        if (i < 32) {
            random_values[i] = value;
        }
    }
    M_Start();
    CHECK_EQ_STR(m_Events, "DSPBELFGW");
    CHECK_EQ_INT(m_LoadGenerated, 2048);
    CHECK_EQ_INT(m_StageGenerated, 0);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK_EQ_INT(g_Session->run.rng_seed, expected.seed);
    CHECK_EQ_INT(g_Session->run.stage, 1);
    CHECK_EQ_INT(g_Session->run.start_lives, 3);
    CHECK_EQ_INT(g_Session->run.start_bombs, 2);
    CHECK_EQ_INT(g_Session->score.high, 1234567);
    CHECK_EQ_INT(g_Session->rank.value, 16);
    CHECK_EQ_INT(g_Session->rank.min, 10);
    CHECK_EQ_INT(g_Session->rank.max, 32);
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[0];
    CHECK_EQ_INT(card->header.magic, 0x4b544143);
    CHECK_EQ_INT(card->header.reserved[0], random_values[4] >> 8);
    const uint32_t bonus =
        (uint32_t)random_values[6] | (uint32_t)random_values[7] << 16;
    CHECK_EQ_INT(card->bonus, (int32_t)bonus);
    CHECK_EQ_INT(card->checksum, random_values[9] & 0xff);
    CHECK_EQ_INT(card->history[0], random_values[9] >> 8);
    CHECK_EQ_INT(card->name_bytes[0], random_values[12] & 0xff);
    CHECK_EQ_INT(card->name[0], 0);
    CHECK_EQ_INT(card->attempts, 0);
    CHECK_EQ_INT(card->captures, 0);
    CHECK_EQ_INT(g_Progress->spell_cards[63].index, 63);
}

TEST(new_game_resets_the_frame_counts)
{
    M_Setup();
    M_Start();
    CHECK_EQ_INT(m_FrameResets, 1);
}

TEST(removal_uses_original_module_order_and_stops_playing)
{
    M_Setup();
    M_Start();
    m_EventCount = 0;
    SceneStrategy_End(SCENE_NONE);
    CHECK_EQ_STR(m_Events, "sbpelfgr");
    CHECK(!g_Session->run.playing);
}

TEST(next_stage_keeps_totals_and_score_before_final_reset)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 12345678;
    Session_Restore(&session);
    Session_SetPower(90);
    session = *g_Session;
    session.player.point_items_total = 30;
    session.player.graze_total = 77;
    session.stats.deaths = 2;
    session.rank.sub = 88;
    Session_Restore(&session);
    SceneStrategy_End(SCENE_NONE);
    m_Stack.event = SCENE_EVENT_NEXT_STAGE;
    Random_Seed(4321);
    m_EventCount = 0;
    CHECK(Result_Ignore(SceneStrategy_Begin(&g_SceneGameplay, SCENE_GAMEPLAY)));
    CHECK_EQ_STR(m_Events, "SPBELFGW");
    CHECK_EQ_INT(g_Session->run.stage, 2);
    CHECK_EQ_INT(g_Session->score.shown, 12345678);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->player.power, 90);
    CHECK_EQ_INT(g_Session->player.point_items_total, 30);
    CHECK_EQ_INT(g_Session->player.graze_total, 77);
    CHECK_EQ_INT(g_Session->stats.deaths, 2);
    CHECK_EQ_INT(g_Session->rank.sub, 0);
    CHECK_EQ_INT(g_Session->run.rng_seed, 4321);
    CHECK_EQ_INT(m_FrameResets, 1);
}

TEST(replay_restores_before_stage_rng_count_resets)
{
    M_Setup();
    Session_SetReplay(true);
    m_RestoreReplay = true;
    M_Start();
    CHECK_EQ_STR(m_Events, "DRSPBELFG");
    CHECK_EQ_INT(m_ReplayGenerated, 2048);
    CHECK_EQ_INT(g_Session->run.rng_seed, 0x9876);
    CHECK_EQ_INT(g_Session->score.next_extend, 2);
    CHECK_EQ_INT(g_Session->score.shown, 20000000);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->rank.value, 19);
    CHECK_EQ_INT(g_Session->player.power, 80);
}

TEST(replay_failure_finishes_setup_and_requests_title)
{
    M_Setup();
    Session_SetReplay(true);
    m_ReplayFailed = true;
    M_Start();
    CHECK_EQ_STR(m_Events, "DRSPBELFG");
    CHECK_EQ_INT(m_Event, SCENE_EVENT_ABORT_GAME);
}

TEST(module_failure_keeps_the_element_for_original_cleanup)
{
    M_Setup();
    m_Fail = 'E';
    CHECK(!Result_Ignore(SceneStrategy_Begin(&g_SceneGameplay, SCENE_TITLE)));
    CHECK_EQ_STR(m_Events, "DSPBE");
    CHECK(ChainProbe_GetCalc()->next != nullptr);
    SceneStrategy_End(SCENE_NONE);
    CHECK_EQ_STR(m_Events, "DSPBEsbpelfgr");
}

TEST(extra_forces_difficulty_and_disables_normal_extends)
{
    M_Setup();
    Session_SetStage(6);
    M_Start();
    CHECK_EQ_INT(g_Session->run.stage, 7);
    CHECK_EQ_INT(g_Session->run.difficulty, 4);
    CHECK_EQ_INT(g_Session->rank.min, 14);
    CHECK_EQ_INT(g_Session->rank.max, 18);
    CHECK_EQ_INT(g_Session->score.next_extend, 4);
}

TEST(practice_uses_preincrement_score_index_and_stage_power)
{
    M_Setup();
    Session_SetStage(1);
    Session_SetPractice(true);
    M_Start();
    CHECK_EQ_INT(g_Session->score.high, 555);
    CHECK_EQ_INT(g_Session->player.power, 64);
    CHECK_EQ_INT(g_Session->run.stage, 2);
}

TEST(the_bullet_slot_runs_the_item_clears_then_the_bullets)
{
    M_Setup();
    M_Start();
    m_EventCount = 0;
    m_ItemClears = 2;
    m_BulletCalc(nullptr);
    CHECK_EQ_STR(m_Events, "icnicniun");
    m_EventCount = 0;
    m_Events[0] = '\0';
    m_BulletDraw(nullptr);
    CHECK_EQ_STR(m_Events, "zyx");
}

TEST(a_frozen_game_stops_the_bullets_lasers_and_items)
{
    M_Setup();
    M_Start();
    m_EventCount = 0;
    m_Events[0] = '\0';
    m_ItemClears = 1;
    GameTime_Freeze(true);
    m_BulletCalc(nullptr);
    CHECK_EQ_STR(m_Events, "");
    GameTime_Freeze(false);
}

TEST(registering_removes_the_items_after_the_bullets)
{
    M_Setup();
    M_Start();
    CHECK_EQ_INT(m_EventAtItemReset, 'B');
}

TEST(pause_stops_later_calc)
{
    M_Setup();
    M_Start();
    M_SetButton(BUTTONS_MASK_menu, true);
    Playfield_SetArea((PLAY_RECT) { 44.0f, 16.0f, 384.0f, 448.0f });
    Chain_RunCalc();
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(strchr(m_Events, 'h') != nullptr);
    CHECK_EQ_INT(m_AfterCalls, 0);
    CHECK_EQ_INT(g_Session->run.stage_frames, 0);
    CHECK(!g_Session->run.playing);
    CHECK(g_Playfield->area.x == 32.0f);
}

TEST(continue_menu_stops_later_calc_and_score_changes)
{
    M_Setup();
    M_Start();
    Session_SetOutOfLives(true);
    SESSION session = *g_Session;
    session.score.value = 100;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(m_AfterCalls, 0);
    CHECK_EQ_INT(g_Session->score.shown, 0);
    CHECK_EQ_INT(g_Session->run.stage_frames, 0);
}

TEST(score_counts_up_in_tens_and_extends_at_most_once_per_calc)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 20000010;
    session.score.shown = 20000000;
    Session_Restore(&session);
    Session_SetLives(8);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.shown, 20000010);
    CHECK_EQ_INT(g_Session->score.step, 0);
    CHECK_EQ_INT(g_Session->score.next_extend, 1);
    CHECK_EQ_INT(g_Session->player.lives, 8);
    CHECK_EQ_INT(g_Session->rank.value, 18);
    CHECK_EQ_INT(g_Session->score.high, 20000010);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.next_extend, 1);
    CHECK_EQ_INT(g_Session->run.stage_frames, 2);
}

TEST(extend_queues_its_sound_only_below_eight_lives)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 20000010;
    session.score.shown = 20000000;
    Session_Restore(&session);
    Session_SetLives(8);
    Chain_RunCalc();
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    session = *g_Session;
    session.score.value = 40000010;
    session.score.shown = 40000000;
    Session_Restore(&session);
    Session_SetLives(2);
    Chain_RunCalc();
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_EXTEND);
}

TEST(stage_music_plays_on_add_and_stops_on_removal)
{
    M_Setup();
    M_Start();
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th06_02.mid");
    SceneStrategy_End(SCENE_NONE);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_STOP);
}

TEST(demo_leaves_the_music_alone)
{
    M_Setup();
    Session_SetDemo(true);
    M_Start();
    SceneStrategy_End(SCENE_NONE);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
}

TEST(score_clamps_and_does_not_fall_below_the_shown_score)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.next_extend = -1;
    session.score.value = 1000000000;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.value, 999999990);
    CHECK_EQ_INT(g_Session->score.shown, 78910);
    session = *g_Session;
    session.score.value = 50;
    session.score.shown = 100;
    Session_Restore(&session);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->score.value, 100);
    CHECK_EQ_INT(g_Session->score.shown, 100);
}

TEST(demo_fades_then_returns_to_title_and_accepts_any_button)
{
    M_Setup();
    const SCENE_EVENT_START_ARGS start = {
        .kind = SCENE_EVENT_START_DEMO,
        .replay_path = "data/demo/demo00.rpy",
        .demo_fade_frame = 4,
    };
    m_Stack.payload = &start;
    m_Stack.payload_size = sizeof(start);
    M_Start();
    m_Stack.payload = nullptr;
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(m_FadeFrames, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(m_FadeFrames, 120);
    CHECK_EQ_INT(m_FadeColor, 0);
    for (int32_t i = 0; i < 119; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(m_Event, SCENE_EVENT_START);
    Chain_RunCalc();
    CHECK_EQ_INT(m_Event, SCENE_EVENT_DONE);
    m_Event = SCENE_EVENT_START;
    M_SetButton(BUTTONS_MASK_confirm, true);
    Chain_RunCalc();
    CHECK_EQ_INT(m_Event, SCENE_EVENT_DONE);
}

TEST(demo_accepts_partial_release_of_the_whole_button_word)
{
    M_Setup();
    Session_SetDemo(true);
    M_Start();
    M_SetButton(BUTTONS_MASK_shoot | BUTTONS_MASK_bomb, true);
    M_SetButton(BUTTONS_MASK_bomb, false);
    Chain_RunCalc();
    CHECK_EQ_INT(m_Event, SCENE_EVENT_DONE);
}

// Ends a stage at stage on difficulty through the gui's slot, and returns
// the event that it notifies.
static SCENE_EVENT M_EndStage(
    const int32_t stage, const int32_t difficulty, const bool practice,
    const bool replay)
{
    Session_SetStage(stage);
    Session_SetDifficulty(difficulty);
    Session_SetPractice(practice);
    Session_SetReplay(replay);
    SESSION session = *g_Session;
    session.run.game_cleared = false;
    Session_Restore(&session);
    m_Event = SCENE_EVENT_START;
    memset(&m_GuiResult, 0, sizeof(m_GuiResult));
    m_GuiResult.stage_ended = true;
    m_GuiCalc(nullptr);
    return m_Event;
}

TEST(the_end_of_a_stage_picks_the_next_scene)
{
    M_Setup();
    M_Start();
    SESSION session = *g_Session;
    session.score.value = 5000;
    Session_Restore(&session);
    CHECK_EQ_INT(M_EndStage(1, 1, false, false), SCENE_EVENT_NEXT_STAGE);
    CHECK_EQ_INT(g_Session->score.shown, 5000);
    CHECK_EQ_INT(M_EndStage(5, 1, false, false), SCENE_EVENT_NEXT_STAGE);
    CHECK_EQ_INT(M_EndStage(5, 0, false, false), SCENE_EVENT_GAME_CLEAR);
    CHECK_EQ_INT(M_EndStage(6, 2, false, false), SCENE_EVENT_GAME_CLEAR);
    CHECK_EQ_INT(M_EndStage(6, 2, false, true), SCENE_EVENT_REPLAY_END);
    CHECK_EQ_INT(M_EndStage(1, 1, true, false), SCENE_EVENT_ENTER_SCORE);
    CHECK(!g_Session->run.game_cleared);
    CHECK_EQ_INT(M_EndStage(7, 4, false, false), SCENE_EVENT_ENTER_SCORE);
    CHECK(g_Session->run.game_cleared);
    CHECK_EQ_INT(M_EndStage(7, 4, false, true), SCENE_EVENT_REPLAY_END);
    CHECK(!g_Session->run.game_cleared);
    SceneStrategy_End(SCENE_NONE);
}

TEST(a_stage_clear_opens_the_bonus)
{
    M_Setup();
    M_Start();
    memset(&m_GuiResult, 0, sizeof(m_GuiResult));
    m_GuiResult.stage_cleared = true;
    m_GuiCalc(nullptr);
    CHECK_EQ_INT(m_Event, SCENE_EVENT_STAGE_CLEAR);
    SceneStrategy_End(SCENE_NONE);
}
