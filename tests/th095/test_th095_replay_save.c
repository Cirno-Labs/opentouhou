#include "tests/test.h"
#include "tests/test_dir.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/progress.h"
#include "th095/replay.h"
#include "th095/replay_save.h"
#include "th095/saves.h"
#include "th095/session.h"
#include "th095/settings.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

static char *m_Directory;

// Records 40 calcs of level 2 scene 4 with a fresh score file in a test
// directory.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, m_Directory)));
    Saves_Load();
    Progress_Reset();
    Progress_Load();
    Chain_Shutdown();
    Chain_Init();
    Settings_Reset();
    Session_Reset();
    Replay_Select(nullptr);
    Session_SetScene(1, 3);
    Random_Seed(0x55);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Replay_StartInputs(), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE none = {};
    for (int32_t i = 0; i < 40; i++) {
        Buttons_Latch(&none);
        Buttons_Update();
        CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    }
}

static void M_Teardown(void)
{
    Replay_Discard();
    Saves_Free();
    NullHost_CloseFiles();
    Chain_Shutdown();
    Mem_Free(m_Directory);
}

// Runs a frame of the screens with sample pressed after a frame without
// buttons, and returns what ReplaySave_Update returned.
static bool M_Press(const BUTTONS_SAMPLE sample)
{
    const BUTTONS_SAMPLE none = {};
    Buttons_Latch(&none);
    Buttons_Update();
    CHECK(ReplaySave_Update());
    Buttons_Latch(&sample);
    Buttons_Update();
    return ReplaySave_Update();
}

static const BUTTONS_SAMPLE m_Ok = { .photo = true };
static const BUTTONS_SAMPLE m_Cancel = { .menu = true };

TEST(an_empty_slot_shows_dashes)
{
    M_Setup("empty");
    ReplaySave_Open(946684800u);
    ReplaySave_Draw();
    const char *row = nullptr;
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const char *const text = g_AsciiText->strings[i].text;
        if (strncmp(text, "No.01", 5) == 0) {
            row = text;
        }
    }
    CHECK(row != nullptr);
    CHECK_EQ_STR(row, "No.01 -------- ---- --/-- --:-- ------");
    M_Teardown();
}

TEST(the_end_key_saves_the_typed_name_to_the_slot_picked)
{
    M_Setup("save");
    ReplaySave_Open(946684800u);
    CHECK(M_Press((BUTTONS_SAMPLE) { .down = true }));
    CHECK(M_Press((BUTTONS_SAMPLE) { .down = true }));
    CHECK(M_Press(m_Ok));
    CHECK(M_Press(m_Ok));
    CHECK(M_Press((BUTTONS_SAMPLE) { .up = true }));
    CHECK(M_Press((BUTTONS_SAMPLE) { .left = true }));
    CHECK(M_Press(m_Ok));
    // The end key saves in the next frame, and nothing draws between.
    CHECK(!Saves_GetSlot(2)->valid);
    const int32_t strings = g_AsciiText->string_count;
    ReplaySave_Draw();
    CHECK_EQ_INT(g_AsciiText->string_count, strings);
    CHECK(ReplaySave_Update());
    const SAVED_REPLAY *const replay = Saves_GetSlot(2);
    CHECK(replay->valid);
    CHECK_EQ_STR(replay->path, "replay/th95_03.rpy");
    CHECK_EQ_STR(replay->summary.name, "A       ");
    CHECK_EQ_INT(replay->summary.date, 946684800u);
    CHECK_EQ_INT(replay->summary.level, 1);
    CHECK_EQ_INT(replay->summary.scene, 3);
    CHECK_EQ_STR(Progress_GetReplayName(), "A       ");
    size_t size = 0;
    CHECK(ReplayFiles_Find(replay->path, &size) != nullptr);
    M_Teardown();
}

TEST(cancel_deletes_the_name_then_leaves_the_slot_picker)
{
    M_Setup("cancel");
    ReplaySave_Open(0);
    CHECK(M_Press(m_Ok));
    CHECK(M_Press(m_Ok));
    CHECK(M_Press(m_Cancel));
    CHECK(M_Press(m_Cancel));
    CHECK(!M_Press(m_Cancel));
    CHECK(!Saves_GetSlot(0)->valid);
    M_Teardown();
}
