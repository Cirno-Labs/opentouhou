#include "tests/test.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/enemy/pool.h"
#include "th10/menu.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/replay.h"
#include "th10/scene.h"
#include "th10/scenes/gameplay.h"
#include "th10/scenes/title.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/stage.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/writer.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_ENTRY_START 0
// The calcs that the select takes from the last press to the stage.
#define M_LAUNCH_TICKS 120
// The calcs without input after which the title starts a demo, and those
// that a demo takes to begin and to hand back to the title menu.
#define M_IDLE_DEMO_CALCS 900
#define M_DEMO_START_TICKS 120
#define M_DEMO_RETURN_TICKS 600
#define M_DEMO_INPUTS 50
#define M_SUMMARY_SIZE 0x64
#define M_STAGE_RECORD_SIZE 0x1c4

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };

// Starts Reimu A on Easy from the title and runs until the stage opens.
static void M_StartEasy(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    MenuSetup_Press(m_Up);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
}

TEST(start_on_easy_opens_stage_1_with_a_new_game)
{
    M_StartEasy("new_game");
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_EASY);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.power, 0);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN);
    CHECK_EQ_INT(Progress_GetRecord(CHARACTER_REIMU, 0)->play_count, 1);
    MenuSetup_Stop();
}

TEST(the_first_calc_of_the_stage_ends_the_loading_sprite)
{
    MenuSetup_Start("loading_sprite");
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    ANM_ID sprite = 0;
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
        if (g_AsciiText->loading_sprite != 0) {
            sprite = g_AsciiText->loading_sprite;
        }
    }
    CHECK(sprite != 0);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    // Its script ends it on the interrupt, which the scripts here lack.
    CHECK(Anm_Find(sprite) != nullptr);
    MenuSetup_Stop();
}

TEST(the_first_calc_of_the_stage_leaves_the_player_alive_in_place)
{
    M_StartEasy("player_alive");
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK(g_Player->pos.x == 0.0f && g_Player->pos.y == 400.0f);
    MenuSetup_Stop();
}

TEST(the_faith_holds_while_a_boss_is_up)
{
    M_StartEasy("faith_boss");
    MenuSetup_Run(100);
    Session_SetFaith(60000);
    ENEMY boss = { .life = 1, .max_life = 1 };
    EnemyPool_AssignBoss(0, &boss);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_Session->faith.value, 6000);
    EnemyPool_AssignBoss(0, nullptr);
    MenuSetup_Run(1);
    CHECK(g_Session->faith.value < 6000);
    MenuSetup_Stop();
}

TEST(the_stage_counts_its_calcs_and_the_shot_records_them)
{
    M_StartEasy("calcs");
    const int32_t frame = g_Gameplay->timer.current;
    const int32_t played = Progress_GetRecord(CHARACTER_REIMU, 0)->play_frames;
    MenuSetup_Run(10);
    CHECK_EQ_INT(g_Gameplay->timer.current, frame + 10);
    CHECK_EQ_INT(
        Progress_GetRecord(CHARACTER_REIMU, 0)->play_frames, played + 10);
    MenuSetup_Stop();
}

static void M_PutI32(uint8_t *const at, const int32_t value)
{
    memcpy(at, &value, sizeof(value));
}

// Keeps a demo of stage 2 for Marisa B on Hard, of M_DEMO_INPUTS inputs
// that hold shoot, as the title's first demo.
static void M_KeepDemo(void)
{
    const int32_t fps_count = (M_DEMO_INPUTS + 29) / 30;
    const size_t inputs_size = (size_t)M_DEMO_INPUTS * REPLAY_INPUT_SIZE;
    const size_t size =
        M_SUMMARY_SIZE + M_STAGE_RECORD_SIZE + inputs_size + fps_count;
    uint8_t *const body = Mem_AllocZ(size);
    memcpy(body, "DEMO    ", 8);
    M_PutI32(body + 0x4c, 1);
    M_PutI32(body + 0x50, CHARACTER_REIMU);
    M_PutI32(body + 0x54, 0);
    M_PutI32(body + 0x58, DIFFICULTY_HARD);
    M_PutI32(body + 0x5c, STAGE_2);
    uint8_t *const record = body + M_SUMMARY_SIZE;
    const int16_t number = STAGE_2;
    memcpy(record, &number, sizeof(number));
    M_PutI32(record + 0x4, M_DEMO_INPUTS);
    M_PutI32(record + 0x8, (int32_t)inputs_size + fps_count);
    uint8_t *const inputs = record + M_STAGE_RECORD_SIZE;
    for (int32_t i = 0; i < M_DEMO_INPUTS; i++) {
        const uint16_t input[3] = { BUTTONS_MASK_shoot, 0, 0 };
        memcpy(inputs + (size_t)i * REPLAY_INPUT_SIZE, input, sizeof(input));
    }
    memset(inputs + inputs_size, 60, (size_t)fps_count);
    REPLAY_FILE file = {};
    file.body = body;
    file.body_size = size;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    const size_t written = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    ReplayFiles_Add(Title_GetDemoPath(0), Mem_Dup(data, written), written);
    Allocator_Free(&g_HeapAllocator, data, capacity);
    Mem_Free(body);
}

// Opens the title menu with the demo kept and idles until it plays.
static void M_StartDemo(const char *const case_name)
{
    MenuSetup_Start(case_name);
    M_KeepDemo();
    MenuSetup_OpenMenu();
    const int32_t limit = M_IDLE_DEMO_CALCS + M_DEMO_START_TICKS;
    int32_t ticks = 0;
    while (!Scene_IsOpen(SCENE_GAMEPLAY) && ticks < limit) {
        MenuSetup_Run(1);
        ticks++;
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(ticks > M_IDLE_DEMO_CALCS / 2);
}

// Runs until the title menu takes input again, and checks that the title
// restored the run that the demo replaced.
static void M_ReturnFromDemo(void)
{
    int32_t ticks = 0;
    while (g_Menu->screen != MENU_SCREEN_MAIN && ticks < M_DEMO_RETURN_TICKS) {
        MenuSetup_Run(1);
        ticks++;
    }
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_NORMAL);
    CHECK(!g_Session->run.in_replay);
    CHECK(!g_Session->run.in_demo);
    MenuSetup_Stop();
    ReplayFiles_Clear();
}

TEST(an_idle_title_plays_its_demo_until_the_inputs_run_out)
{
    M_StartDemo("demo_played");
    CHECK(g_Session->run.in_demo);
    CHECK(g_Session->run.in_replay);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.shot_type, 0);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_HARD);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_shoot);
    int32_t ticks = 0;
    while (Scene_IsOpen(SCENE_GAMEPLAY) && ticks < M_DEMO_INPUTS + 10) {
        MenuSetup_Run(1);
        ticks++;
    }
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(ticks > M_DEMO_INPUTS / 2);
    CHECK_EQ_INT(Progress_GetRecord(CHARACTER_REIMU, 0)->play_count, 0);
    M_ReturnFromDemo();
}

TEST(a_live_button_ends_the_demo)
{
    M_StartDemo("demo_left");
    MenuSetup_Run(5);
    MenuSetup_Press(m_Up);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    MenuSetup_Tick(m_Shoot);
    MenuSetup_Run(2);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    M_ReturnFromDemo();
}

TEST(the_stage_runs_its_main_subroutine_on_its_first_calc)
{
    M_StartEasy("main");
    MenuSetup_Run(2);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK_EQ_INT(g_EnemyPool->spawned, 1);
    MenuSetup_Stop();
}

// Queues ascii.anm with the loading sprite, script 6, running for 100
// frames or until its interrupt 1 deletes it. Its other scripts show
// sprite 0 and stop.
static void M_AddLongLoadingSprite(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    const uint32_t args[1] = { 0 };
    const uint32_t end_label[1] = { 1 };
    for (int32_t id = 0; id < ANM_BUILDER_MAX_SCRIPTS; id++) {
        const int32_t script = AnmBuilder_BeginScript(anm, id);
        const int16_t end = id == 6 ? 100 : 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, end, 0, args, 0);
        if (id == 6) {
            AnmBuilder_Instr(anm, script, 64, end, 0, end_label, 1);
            AnmBuilder_Instr(anm, script, 1, end, 0, args, 0);
        }
        AnmBuilder_End(anm, script);
    }
    size_t size;
    uint8_t *const bytes = AnmBuilder_Build(&builder, &size);
    MenuSetup_AddFile("ascii.anm", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

TEST(a_next_stage_starts_on_its_30th_calc_as_the_stage_before_fades)
{
    M_AddLongLoadingSprite();
    M_StartEasy("next_stage");
    MenuSetup_Run(2);
    // The stage clear moves the run on before it notifies.
    Session_AdvanceStage();
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !g_Gameplay->switching; i++) {
        MenuSetup_Run(1);
    }
    CHECK(g_Gameplay->switching);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    const ANM_ID sprite = g_AsciiText->loading_sprite;
    CHECK(sprite != 0);
    // The sprite has run its first frame, the calc that ends the stage and
    // the next stage's first calc.
    CHECK_EQ_INT(Anm_Find(sprite)->time.current, 3);
    // It shows low in the play area, not where the menus show it.
    CHECK(Anm_Find(sprite)->pos.x == 224.0f);
    CHECK(Anm_Find(sprite)->pos.y == 416.0f);
    MenuSetup_Run(30 - g_Gameplay->timer.current);
    // Calcs 0 to 29 run no main enemy, and the stage before fades out.
    CHECK(g_Gameplay->switching);
    CHECK_EQ_INT(g_Gameplay->timer.current, 30);
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK_EQ_INT(g_Stage->fade.state, STAGE_FADE_IN);
    CHECK(Anm_GetFile(5) != nullptr);
    MenuSetup_Run(1);
    CHECK(!g_Gameplay->switching);
    CHECK_EQ_INT(g_Gameplay->timer.current, 1);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK(Anm_GetFile(5) == nullptr);
    // The loading sprite shows until the switch, whose interrupt 1 ends it.
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    CHECK(Anm_Find(sprite) == nullptr);
    MenuSetup_Stop();
}

typedef struct {
    // Counts the calcs run since the recording began.
    int32_t calc;
    int32_t count;
    // Holds the calc of each request, and whether it was a stop.
    int32_t calcs[4];
    bool stops[4];
} M_MUSIC_LOG;

static void M_LogMusic(void *const arg, void *const data)
{
    M_MUSIC_LOG *const log = arg;
    const char *const *const path = data;
    if (log->count < (int32_t)ARRAY_SIZE(log->calcs)) {
        log->calcs[log->count] = log->calc;
        log->stops[log->count] = *path == nullptr;
    }
    log->count++;
}

TEST(a_next_stage_stops_the_music_again_as_it_plays_its_own)
{
    M_AddLongLoadingSprite();
    M_StartEasy("next_stage_music");
    MenuSetup_Run(2);
    M_MUSIC_LOG log = {};
    CHECK(Result_Log(
        Hook_Subscribe(SOUND_EVENT_MUSIC, M_LogMusic, &log), LOG_LEVEL_ERROR));
    Session_AdvanceStage();
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && log.count < 3; i++) {
        MenuSetup_Run(1);
        log.calc++;
    }
    Hook_Unsubscribe(SOUND_EVENT_MUSIC, M_LogMusic, &log);
    // The stage that ends stops the music, and the next one stops it again
    // in the calc that plays its music, 30 calcs later.
    CHECK_EQ_INT(log.count, 3);
    CHECK(log.stops[0]);
    CHECK(log.stops[1]);
    CHECK(!log.stops[2]);
    CHECK_EQ_INT(log.calcs[1] - log.calcs[0], 30);
    CHECK_EQ_INT(log.calcs[2], log.calcs[1]);
    MenuSetup_Stop();
}
