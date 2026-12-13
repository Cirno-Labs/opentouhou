#include "tests/host_fake.h"
#include "tests/test.h"
#include "th09/progress.h"
#include "th09/saves.h"

#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/writer.h"
#include "stg/random.h"

#include <string.h>

#define M_HOUR 3600000

// Saves a score file that holds stats and a high score of 4,000,000 by
// character 3 on Hard, then empties the progress and loads it as the game
// starts.
static void M_SetUp(const PLAY_STATS *const stats)
{
    static HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT];
    static LAST_NAME last_name;
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, nullptr)));
    Saves_Load();
    const SCORE_FILE empty = {};
    Saves_LoadHighScoreLists(&empty, lists);
    Saves_LoadLastName(&empty, &last_name);
    last_name.name[0] = 'Q';
    lists[2][3].entries[0].score = 4000000;
    const SAVES_PROGRESS progress = {
        .last_name = &last_name,
        .play_stats = stats,
    };
    const SAVES_CHUNK order[SAVES_CHUNK_COUNT] = {
        SAVES_CHUNK_HIGH_SCORES,
        SAVES_CHUNK_LAST_NAME,
        SAVES_CHUNK_PLAY_STATS,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, &empty, lists, &progress, order, 1, 2);
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Saves_PutScoreFile(data, size);
    Progress_Reset();
    Progress_Load();
}

// Sets up with play statistics of a file that the original never wrote:
// zero size, so the file has none.
static void M_SetUpEmpty(void)
{
    static const PLAY_STATS none = {
        .header = { .magic = 0x54534c50, .size = 0x1fc, .version = 2 },
    };
    M_SetUp(&none);
}

static void M_TearDown(void)
{
    Saves_Free();
    NullHost_CloseFiles();
}

TEST(load_reads_the_high_scores_last_name_and_play_stats)
{
    static const PLAY_STATS stats = {
        .header = { .magic = 0x54534c50, .size = 0x1fc, .version = 3 },
        .play_hours = 9,
        .extra_open = { [12] = 1 },
        .clears = { [4] = { 0, 0, 7 } },
    };
    M_SetUp(&stats);
    CHECK_EQ_INT(g_Progress->high_scores[2][3].entries[0].score, 4000000);
    CHECK_EQ_INT(g_Progress->last_name.name[0], 'Q');
    CHECK_EQ_INT(g_Progress->play_stats.play_hours, 9);
    CHECK_EQ_INT(g_Progress->play_stats.extra_open[12], 1);
    CHECK_EQ_INT(g_Progress->play_stats.versus_open[0], 0);
    CHECK_EQ_INT(Progress_GetClears(4, 2), 7);
    M_TearDown();
}

TEST(missing_play_stats_open_the_first_five_characters)
{
    M_SetUpEmpty();
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->header.magic, 0x54534c50);
    CHECK_EQ_INT(stats->header.size, 0x1fc);
    CHECK_EQ_INT(stats->header.size2, 0x1fc);
    CHECK_EQ_INT(stats->header.version, 3);
    CHECK_EQ_INT(stats->bgm_heard[0], 1);
    CHECK_EQ_INT(stats->bgm_heard[1], 0);
    for (int32_t i = 0; i < SCORE_CHARACTER_COUNT; i++) {
        CHECK_EQ_INT(stats->versus_open[i], i < 5 ? 1 : 0);
        CHECK_EQ_INT(stats->story_open[i], i < 5 ? 1 : 0);
        CHECK_EQ_INT(stats->extra_open[i], 0);
    }
    M_TearDown();
}

TEST(clears_count_by_difficulty_and_stop_at_999999)
{
    M_SetUpEmpty();
    CHECK(!Progress_HasCleared(6));
    Progress_CountClear(6, 1);
    Progress_CountClear(6, 1);
    CHECK(Progress_HasCleared(6));
    CHECK_EQ_INT(Progress_GetClears(6, 1), 2);
    for (int32_t i = 0; i < 1000000; i++) {
        Progress_CountClear(6, 4);
    }
    CHECK_EQ_INT(Progress_GetClears(6, 4), 999999);
    M_TearDown();
}

TEST(matches_met_count_apart_from_the_clears)
{
    M_SetUpEmpty();
    Progress_CountMatchMet(8);
    CHECK(!Progress_HasCleared(8));
    CHECK_EQ_INT(Progress_GetClears(8, PLAY_STATS_MATCHES_MET), 1);
    M_TearDown();
}

TEST(clears_of_no_difficulty_or_easy_to_lunatic)
{
    M_SetUpEmpty();
    Progress_CountClear(2, 0);
    Progress_CountClear(2, 2);
    Progress_CountClear(2, 2);
    Progress_CountClear(2, 4);
    CHECK_EQ_INT(Progress_GetClears(2, -1), 1 | 2);
    M_TearDown();
}

TEST(characters_open_in_each_list_apart)
{
    M_SetUpEmpty();
    Progress_OpenVersus(10);
    Progress_OpenStory(11);
    Progress_OpenExtra(12);
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->versus_open[10], 1);
    CHECK_EQ_INT(stats->story_open[10], 0);
    CHECK_EQ_INT(stats->story_open[11], 1);
    CHECK_EQ_INT(stats->extra_open[11], 0);
    CHECK_EQ_INT(stats->extra_open[12], 1);
    Progress_MarkBgmHeard(0x1f);
    CHECK_EQ_INT(stats->bgm_heard[0x1f], 1);
    M_TearDown();
}

TEST(insert_puts_a_score_in_the_list_of_its_character_and_difficulty)
{
    M_SetUpEmpty();
    const HIGH_SCORE entry = {
        .score = 5000000,
        .character = 3,
        .difficulty = 2,
    };
    CHECK_EQ_INT(Progress_InsertHighScore(&entry), 0);
    const HIGH_SCORE_LIST *const list = &g_Progress->high_scores[2][3];
    CHECK_EQ_INT(list->entries[0].score, 5000000);
    CHECK_EQ_INT(list->entries[1].score, 4000000);
    CHECK_EQ_INT(list->entries[1].rank, 1);
    M_TearDown();
}

TEST(a_save_keeps_the_progress)
{
    M_SetUpEmpty();
    Random_Seed(0x4321);
    Progress_CountClear(15, 3);
    Progress_OpenExtra(15);
    const HIGH_SCORE entry = {
        .magic = HIGH_SCORE_MAGIC,
        .size = 0x2c,
        .size2 = 0x2c,
        .version = 2,
        .score = 9000000,
        .character = 15,
    };
    Progress_InsertHighScore(&entry);
    Progress_Save();
    Progress_Reset();
    Progress_Load();
    CHECK_EQ_INT(Progress_GetClears(15, 3), 1);
    CHECK_EQ_INT(g_Progress->play_stats.extra_open[15], 1);
    CHECK_EQ_INT(g_Progress->high_scores[0][15].entries[0].score, 9000000);
    CHECK_EQ_INT(g_Progress->high_scores[2][3].entries[0].score, 4000000);
    CHECK_EQ_INT(g_Progress->last_name.name[0], 'Q');
    M_TearDown();
}

TEST(play_time_measures_from_the_start_after_the_clock_goes_back)
{
    FakeHost_Reset();
    Progress_Reset();
    g_FakeHost.wall_clock = 5 * (uint64_t)M_HOUR;
    Progress_StartPlayTime();
    g_FakeHost.wall_clock = 2 * (uint64_t)M_HOUR + 61500;
    Progress_AddPlayTime();
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->play_hours, 2);
    CHECK_EQ_INT(stats->play_minutes, 1);
    CHECK_EQ_INT(stats->play_seconds, 1);
    CHECK_EQ_INT(stats->play_milliseconds, 500);
}

TEST(run_time_adds_nothing_after_the_clock_goes_back)
{
    FakeHost_Reset();
    g_FakeHost.wall_clock = 3 * (uint64_t)M_HOUR;
    Progress_AddRunTime();
    Progress_Reset();
    g_FakeHost.wall_clock = 1;
    Progress_AddRunTime();
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->run_hours, 0);
    CHECK_EQ_INT(stats->run_milliseconds, 0);
    g_FakeHost.wall_clock = 1 + 61 * 60000;
    Progress_AddRunTime();
    CHECK_EQ_INT(stats->run_hours, 1);
    CHECK_EQ_INT(stats->run_minutes, 1);
}
