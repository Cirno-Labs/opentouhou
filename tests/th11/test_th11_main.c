#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/hint.h"
#include "th11/loading.h"
#include "th11/main.h"
#include "th11/progress.h"
#include "th11/random.h"
#include "th11/session.h"
#include "th11/settings.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/vfs.h"

#include <string.h>

static uint16_t m_StartupSeed;

static void M_Seed(void *const arg, void *const data)
{
    START_STATE *const start = data;
    m_StartupSeed = start->rng_seed;
    CHECK_EQ_INT(start->effect_rng_seed, start->rng_seed);
    start->rng_seed = 0x1234;
    start->effect_rng_seed = 0xabcd;
}

static CHAIN_STATUS M_Reset(void *const arg)
{
    return CHAIN_RESET;
}

static bool M_Tick(const BUTTONS_SAMPLE *const sample)
{
    Gfx_BeginTick((GFX_COLOR) {});
    const bool running = g_GameDesc.tick(sample);
    Gfx_EndTick();
    return running;
}

TEST(host_startup_seeds_before_progress_and_flushes_only_user_files)
{
    char *const original = TestDir_Prepare("original");
    char *const user = TestDir_Prepare("user");
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(original, &version, 1);
    Th11Loading_WriteFiles(original);
    GfxRecorder_Start();
    CHECK(Result_Ignore(NullHost_OpenFiles(original, user)));
    FakeHost_Reset();
    g_FakeHost.wall_clock = UINT64_C(0x15555);
    CHECK(Result_Ignore(Hook_Subscribe(GAME_EVENT_START, M_Seed, nullptr)));
    CHECK(Result_Ignore(g_GameDesc.init()));
    CHECK(!g_Loading->done);
    CHECK_EQ_INT(m_StartupSeed, 0x5555);
    RANDOM_STATE text_seed;
    RandomState_Seed(&text_seed, 0x1234);
    for (int32_t i = 0; i < 256; i++) {
        RandomState_U16(&text_seed);
    }
    const uint16_t first_progress_word = RandomState_U16(&text_seed);
    CHECK_EQ_INT(g_Random->generated, 768);
    CHECK_EQ_INT(g_Progress->settings.random[0], first_progress_word);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    CHECK_EQ_INT(g_EffectRandom->seed, 0xabcd);
    Progress_CountPlay(0, 0);
    Progress_Save();
    char *const user_score = TestDir_Join(user, "scoreth11.dat");
    char *const original_score = TestDir_Join(original, "scoreth11.dat");
    CHECK(!File_Exists(user_score));
    CHECK(M_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK(g_Loading->done);
    CHECK_EQ_INT(g_Loading->frames, 1);
    CHECK(File_Exists(user_score));
    CHECK(!File_Exists(original_score));
    Progress_CountPlay(0, 0);
    Random_EffectU32();
    CHECK_EQ_INT(g_EffectRandom->generated, 4);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(
        M_Tick(&(BUTTONS_SAMPLE) { .frame_microseconds = UINT64_C(65535999) }));
    CHECK_EQ_INT(g_Random->generated, 1544);
    CHECK(!g_Loading->done);
    CHECK_EQ_INT(g_Loading->frames, 0);
    CHECK_EQ_INT(g_EffectRandom->seed, 0xffff);
    CHECK_EQ_INT(g_EffectRandom->generated, 4);
    RANDOM_STATE expected;
    RandomState_Seed(&expected, 0xffff);
    for (int32_t i = 0; i < 768; i++) {
        RandomState_U16(&expected);
    }
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(g_Progress->settings.random[0], first_progress_word);
    CHECK_EQ_INT(Progress_GetRecord(0, 0)->play_count, 2);
    g_GameDesc.shutdown();
    CHECK(!File_Exists(original_score));
    CHECK(Result_Ignore(g_GameDesc.init()));
    CHECK_EQ_INT(g_Random->generated, 768);
    CHECK_EQ_INT(Progress_GetRecord(0, 0)->play_count, 2);
    g_GameDesc.shutdown();
    Hook_Unsubscribe(GAME_EVENT_START, M_Seed, nullptr);
    NullHost_CloseFiles();
    GfxRecorder_Stop();
    Mem_Free(original_score);
    Mem_Free(user_score);
    Mem_Free(original);
    Mem_Free(user);
}

TEST(failed_host_resource_load_cleans_up_and_allows_restart)
{
    char *const original = TestDir_Prepare("failed-original");
    char *const user = TestDir_Prepare("failed-user");
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(original, &version, 1);
    Th11Loading_WriteFiles(original);
    char *const missing = TestDir_Join(original, "front.anm");
    CHECK(Result_Ignore(File_Remove(missing)));
    CHECK(Result_Ignore(NullHost_OpenFiles(original, user)));
    GfxRecorder_Start();
    FakeHost_Reset();
    Settings_Reset();
    const RESULT result = g_GameDesc.init();
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "front.anm") != nullptr);
    Result_Ignore(result);
    CHECK(!g_AsciiText->registered);
    CHECK(!g_Loading->done);
    CHECK(Anm_GetFile(0) == nullptr);
    CHECK(Anm_GetFile(1) == nullptr);
    CHECK(Anm_GetFile(2) == nullptr);
    CHECK(Anm_GetFile(5) == nullptr);
    CHECK(Anm_GetFile(6) == nullptr);
    g_GameDesc.shutdown();
    NullHost_CloseFiles();
    Th11Loading_WriteFiles(original);
    CHECK(Result_Ignore(NullHost_OpenFiles(original, user)));
    CHECK(Result_Log(g_GameDesc.init(), LOG_LEVEL_ERROR));
    CHECK(M_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK(g_Loading->done);
    g_GameDesc.shutdown();
    NullHost_CloseFiles();
    GfxRecorder_Stop();
    Mem_Free(missing);
    Mem_Free(original);
    Mem_Free(user);
}

TEST(host_reset_flushes_hint_records_before_recreated_loading_draws)
{
    char *const original = TestDir_Prepare("hint-original");
    char *const user = TestDir_Prepare("hint-user");
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(original, &version, 1);
    Th11Loading_WriteFiles(original);
    CHECK(Result_Ignore(NullHost_OpenFiles(original, user)));
    GfxRecorder_Start();
    FakeHost_Reset();
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.hints = SETTINGS_HINTS_RECORD;
    Settings_Set(&settings);
    const char text[] = "Stage: 1\nTips\nText: \"persistent\"\nEnd\n";
    CHECK(Result_Ignore(Vfs_Write(
        Host_GetUserFiles(), "hint/hint_auto.txt", text, sizeof(text) - 1)));
    CHECK(Result_Ignore(g_GameDesc.init()));
    const VEC3 player_pos = {};
    CHECK(Result_Ignore(Hint_Register(&player_pos)));
    Session_Reset();
    Hint_AddCaution((VEC3) { -12, 20, 0 });
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(M_Tick(&(BUTTONS_SAMPLE) { .frame_microseconds = 1000000 }));
    CHECK(!g_Loading->done);
    CHECK_EQ_INT(g_Loading->frames, 0);
    READER reader;
    CHECK(Result_Ignore(Vfs_Open(
        Host_GetUserFiles(), "hint/hint_auto.txt", VFS_IN_MEMORY, &reader)));
    const size_t size = Reader_Remaining(&reader);
    char *const saved = Mem_Alloc(size + 1);
    Reader_ReadBytes(&reader, saved, size);
    saved[size] = '\0';
    Reader_Close(&reader);
    CHECK(strstr(saved, "persistent") != nullptr);
    CHECK(strstr(saved, "Caution!") != nullptr);
    CHECK(!Vfs_Exists(Host_GetFiles(), "hint/hint_auto.txt"));
    CHECK(M_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK(g_Loading->done);
    g_GameDesc.shutdown();
    NullHost_CloseFiles();
    GfxRecorder_Stop();
    Mem_Free(saved);
    Mem_Free(original);
    Mem_Free(user);
}
