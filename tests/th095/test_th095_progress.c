#include "tests/test.h"
#include "tests/test_dir.h"
#include "th095/progress.h"
#include "th095/saves.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/null.h"

static SCORE_FILE m_File;

// Writes scoreth095.dat from m_File into a fresh user folder and loads it
// as start-up does.
static void M_Load(const char *const name)
{
    char *const directory = TestDir_Prepare(name);
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, directory)));
    Saves_Load();
    Saves_PutScoreRecords(m_File.records, &m_File.settings);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    Saves_Load();
    Progress_Reset();
    Progress_Load();
    Mem_Free(directory);
}

static void M_TearDown(void)
{
    Saves_Free();
    NullHost_CloseFiles();
}

static void M_Capture(const int32_t level, const int32_t scene)
{
    SCORE_RECORD *const record =
        &m_File.records[level * SCORE_SCENE_STRIDE + scene];
    record->saved = true;
    record->flags |= SCORE_RECORD_CAPTURED;
}

TEST(a_new_file_opens_only_the_first_level)
{
    Saves_ResetScoreFile(&m_File);
    M_Load("new_file");
    CHECK(Progress_IsLevelOpen(0));
    CHECK(!Progress_IsLevelOpen(1));
    CHECK_EQ_INT(Progress_GetLastOpenLevel(), 0);
    CHECK_EQ_INT(Progress_CountCaptures(), 0);
    CHECK_EQ_INT(Progress_GetTotalScore(), 0);
    M_TearDown();
}

TEST(three_captures_in_a_level_open_the_next)
{
    Saves_ResetScoreFile(&m_File);
    M_Capture(0, 0);
    M_Capture(0, 2);
    M_Capture(0, 5);
    M_Load("level_captures");
    CHECK(Progress_IsLevelOpen(1));
    CHECK(!Progress_IsLevelOpen(2));
    CHECK_EQ_INT(Progress_GetLastOpenLevel(), 1);
    M_TearDown();
}

TEST(captures_in_all_levels_open_a_level)
{
    Saves_ResetScoreFile(&m_File);
    M_Capture(0, 0);
    M_Capture(0, 1);
    M_Capture(SCORE_LEVEL_EXTRA, 0);
    M_Capture(SCORE_LEVEL_EXTRA, 7);
    M_Load("all_captures");
    CHECK_EQ_INT(Progress_CountCaptures(), 4);
    CHECK(Progress_IsLevelOpen(1));
    CHECK(!Progress_IsLevelOpen(2));
    M_TearDown();
}

TEST(enough_photos_in_a_level_open_the_next)
{
    Saves_ResetScoreFile(&m_File);
    m_File.records[10].saved = true;
    m_File.records[10].attempts = 6000;
    m_File.records[15].saved = true;
    m_File.records[15].attempts = 4000;
    M_Load("attempts");
    CHECK(!Progress_IsLevelOpen(1));
    CHECK(Progress_IsLevelOpen(2));
    CHECK_EQ_INT(Progress_GetLastOpenLevel(), 0);
    M_TearDown();
}

TEST(the_total_score_adds_every_scene)
{
    Saves_ResetScoreFile(&m_File);
    m_File.records[0].saved = true;
    m_File.records[0].high_score = 1200;
    m_File.records[117].saved = true;
    m_File.records[117].high_score = 34;
    M_Load("total_score");
    CHECK_EQ_INT(Progress_GetTotalScore(), 1234);
    CHECK_EQ_INT(Progress_GetRecord(11, 7)->high_score, 34);
    M_TearDown();
}

TEST(saving_before_loading_does_nothing)
{
    Progress_Reset();
    Progress_Save();
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
}
