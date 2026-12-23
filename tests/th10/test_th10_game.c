#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/data.h"
#include "th10/game.h"
#include "th10/loading.h"
#include "th10/saves.h"
#include "th10/scenes/title.h"

#include "core/base/hook.h"
#include "core/host/null.h"
#include "stg/chain.h"

#include <stdlib.h>

#define M_TITLE_SLOT 0x19
#define M_SIG_SLOT 1

static uint16_t m_SeenWord;

static char m_Log[4];
static int32_t m_LogLength;

static int32_t m_TitleStarts;

static CHAIN_STATUS M_Log(void *const arg)
{
    m_Log[m_LogLength++] = *(const char *)arg;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_See(void *const arg)
{
    m_SeenWord = g_Buttons->word;
    return CHAIN_CONTINUE;
}

static void M_CountTitleStart(void *const arg, void *const data)
{
    m_TitleStarts++;
}

TEST(tick_reads_the_buttons_before_the_other_calcs)
{
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    const BUTTONS_SAMPLE input = { .shoot = true, .left = true };
    Game_Tick(&input);
    CHECK_EQ_INT(m_SeenWord, BUTTONS_MASK_shoot | BUTTONS_MASK_left);
    Game_Shutdown();
}

TEST(an_element_runs_ahead_of_those_at_its_priority)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM first;
    CHAIN_ELEM second;
    Chain_InitElem(&first, M_Log, "1");
    Chain_InitElem(&second, M_Log, "2");
    CHECK(Result_Ignore(Chain_AddCalc(&first, 1)));
    CHECK(Result_Ignore(Chain_AddCalc(&second, 1)));
    const BUTTONS_SAMPLE input = {};
    Game_Tick(&input);
    CHECK_EQ_INT(m_LogLength, 2);
    CHECK_EQ_INT(m_Log[0], '2');
    CHECK_EQ_INT(m_Log[1], '1');
    Game_Shutdown();
}

TEST(the_first_tick_quits_without_the_loading_files)
{
    CHECK(Result_Ignore(Game_Init()));
    const BUTTONS_SAMPLE input = {};
    CHECK(!Game_Tick(&input));
    Game_Shutdown();
}

TEST(retail_data_boots_through_the_loading_screen_to_the_title)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    GfxRecorder_Start();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    m_TitleStarts = 0;
    const HOOK_SUBSCRIPTION hook = {
        TITLE_EVENT_START,
        M_CountTitleStart,
        nullptr,
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(&hook, 1)));
    CHECK(Result_Log(Game_Init(), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE input = {};
    int32_t ticks = 0;
    while (m_TitleStarts == 0 && ticks < 400) {
        CHECK(Game_Tick(&input));
        ticks++;
    }
    CHECK_EQ_INT(m_TitleStarts, 1);
    CHECK(Loading_GetFrames() >= 300);
    CHECK(g_AsciiText->active);
    CHECK(Anm_GetFile(M_SIG_SLOT) == nullptr);
    for (int32_t i = 0; i < 120; i++) {
        CHECK(Game_Tick(&input));
    }
    int32_t title_vms = 0;
    int32_t sig_vms = 0;
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        for (const ANM_VM *vm = Anm_GetLayer(layer); vm != nullptr;
             vm = vm->next_in_layer) {
            title_vms += vm->file == M_TITLE_SLOT;
            sig_vms += vm->file == M_SIG_SLOT;
        }
    }
    CHECK(title_vms > 0);
    CHECK_EQ_INT(sig_vms, 0);
    Game_Shutdown();
    Saves_Free();
    Hook_Clear();
    Anm_ShutdownText();
    NullHost_CloseFiles();
    GfxRecorder_Stop();
}
