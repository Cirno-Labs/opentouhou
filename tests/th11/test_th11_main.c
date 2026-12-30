#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/main.h"
#include "th11/progress.h"
#include "th11/random.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"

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

TEST(host_startup_seeds_before_progress_and_flushes_only_user_files)
{
    char *const original = TestDir_Prepare("original");
    char *const user = TestDir_Prepare("user");
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(original, &version, 1);
    CHECK(Result_Ignore(NullHost_OpenFiles(original, user)));
    FakeHost_Reset();
    g_FakeHost.wall_clock = UINT64_C(0x15555);
    CHECK(Result_Ignore(Hook_Subscribe(GAME_EVENT_START, M_Seed, nullptr)));
    CHECK(Result_Ignore(g_GameDesc.init()));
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
    CHECK(g_GameDesc.tick(&(BUTTONS_SAMPLE) {}));
    CHECK(File_Exists(user_score));
    CHECK(!File_Exists(original_score));
    Progress_CountPlay(0, 0);
    Random_EffectU32();
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(g_GameDesc.tick(
        &(BUTTONS_SAMPLE) { .frame_microseconds = UINT64_C(65535999) }));
    CHECK_EQ_INT(g_Random->generated, 1536);
    CHECK_EQ_INT(g_EffectRandom->seed, 0xffff);
    CHECK_EQ_INT(g_EffectRandom->generated, 2);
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
    Mem_Free(original_score);
    Mem_Free(user_score);
    Mem_Free(original);
    Mem_Free(user);
}
