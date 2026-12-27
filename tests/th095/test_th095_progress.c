#include "tests/test.h"
#include "tests/test_dir.h"
#include "th095/progress.h"
#include "th095/saves.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/null.h"

#include <string.h>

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

// Sets the record of scene of level to a capture with score, photos and the
// time of its best shot.
static void M_Play(
    const int32_t level, const int32_t scene, const int32_t score,
    const uint32_t attempts, const int32_t time)
{
    SCORE_RECORD *const record =
        &m_File.records[level * SCORE_SCENE_STRIDE + scene];
    record->saved = true;
    record->high_score = score;
    record->attempts = attempts;
    record->best_shot_time = time;
    if (score != 0) {
        record->flags |= SCORE_RECORD_CAPTURED;
    }
}

// Leaves the file that the scene select's cases start from in the test's
// folder: three captures in each of the first three levels, a scene tried
// without a photo, and the fourth level open.
TEST(a_played_file_opens_four_levels)
{
    Saves_ResetScoreFile(&m_File);
    M_Play(0, 0, 12340, 3, 1167620400);
    M_Play(0, 1, 23450, 5, 1167624000);
    M_Play(0, 2, 34560, 12, 1167710520);
    M_Play(0, 3, 0, 1, 1167714000);
    M_Play(1, 0, 45670, 4, 1170396000);
    M_Play(1, 1, 56780, 7, 1170399600);
    M_Play(1, 3, 67890, 9, 1172815200);
    M_Play(2, 0, 78900, 2, 1175493600);
    M_Play(2, 2, 89010, 6, 1175497200);
    M_Play(2, 4, 90120, 10, 1178085600);
    M_Load("played_file");
    CHECK_EQ_INT(Progress_CountCaptures(), 9);
    CHECK(Progress_IsLevelOpen(3));
    CHECK(!Progress_IsLevelOpen(4));
    CHECK_EQ_INT(Progress_GetLastOpenLevel(), 3);
    M_TearDown();
}

TEST(a_clear_saves_the_record_and_keeps_the_higher_score)
{
    memset(&m_File, 0, sizeof(m_File));
    M_Load("clear");
    Progress_RecordClear(1, 2, 5000, 3.0f);
    const SCORE_RECORD *const record = Progress_GetRecord(1, 2);
    CHECK(record->saved);
    CHECK((record->flags & SCORE_RECORD_CAPTURED) != 0);
    CHECK_EQ_INT(record->high_score, 5000);
    Progress_RecordClear(1, 2, 4000, 9.0f);
    CHECK_EQ_INT(record->high_score, 5000);
    CHECK(record->high_score_slowdown == 3.0f);
    M_TearDown();
}

TEST(a_best_shot_saves_the_record_with_its_file_checksum)
{
    memset(&m_File, 0, sizeof(m_File));
    M_Load("best_shot");
    uint8_t pixels[2 * 1 * 3] = { 1, 2, 3, 4, 5, 6 };
    const BEST_SHOT file = {
        .format = BEST_SHOT_FORMAT_COMMENT_PIXELS,
        .bytes_per_pixel = 3,
        .level = 2,
        .scene = 3,
        .width = 2,
        .height = 1,
        .score = 4560,
        .slowdown = 12.0f,
        .comment = "card",
        .pixels = pixels,
    };
    const SCORE_BEST_SHOT shot = { .score = 4560, .bullet_count = 7 };
    Progress_RecordBestShot(&file, &shot, 1234);
    const SCORE_RECORD *const record = Progress_GetRecord(1, 2);
    CHECK(record->saved);
    CHECK_EQ_INT(record->best_shot.score, 4560);
    CHECK_EQ_INT(record->best_shot.bullet_count, 7);
    CHECK_EQ_INT(record->best_shot_time, 1234);
    CHECK(record->best_shot_slowdown == 12.0f);
    CHECK_EQ_INT(record->best_shot_checksum, Saves_ChecksumBestShot(&file));
    M_TearDown();
}

TEST(attempts_stop_at_their_cap)
{
    memset(&m_File, 0, sizeof(m_File));
    m_File.records[3].saved = true;
    m_File.records[3].attempts = SCORE_ATTEMPT_COUNT_MAX - 1;
    M_Load("attempts");
    Progress_CountAttempt(0, 3);
    Progress_CountAttempt(0, 3);
    CHECK_EQ_INT(
        (int32_t)Progress_GetRecord(0, 3)->attempts, SCORE_ATTEMPT_COUNT_MAX);
    M_TearDown();
}

TEST(the_label_cursor_wraps_after_the_last_label)
{
    memset(&m_File, 0, sizeof(m_File));
    m_File.settings.label_cursors[0] = 1;
    M_Load("labels");
    CHECK_EQ_INT(Progress_TakeNextLabel(0, 3), 1);
    CHECK_EQ_INT(Progress_TakeNextLabel(0, 3), 2);
    CHECK_EQ_INT(Progress_TakeNextLabel(0, 3), 0);
    CHECK_EQ_INT(g_Progress->settings.label_cursors[0], 1);
    M_TearDown();
}

TEST(the_replay_name_starts_blank_and_keeps_a_padded_name)
{
    Saves_ResetScoreFile(&m_File);
    M_Load("replay_name");
    CHECK_EQ_STR(Progress_GetReplayName(), "        ");
    Progress_SetReplayName("AYA");
    CHECK_EQ_STR(Progress_GetReplayName(), "AYA     ");
    Progress_SetReplayName("ABCDEFGHIJ");
    CHECK_EQ_STR(Progress_GetReplayName(), "ABCDEFGH");
    M_TearDown();
}
