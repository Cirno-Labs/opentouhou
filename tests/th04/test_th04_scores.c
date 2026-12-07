#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_session.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"
#include "th04/saves.h"
#include "th04/scene_run.h"
#include "th04/scenes/scores.h"

typedef struct {
    SCORES_ASSETS assets;
    PI_IMAGE menu;
    BFNT numerals;
    BFNT labels;
    TEXT_GLYPH gaiji[256];
    WAIT_CLOCK clock;
    INPUT_FRAME input;
} FIXTURE;

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

static uint8_t m_Ranks[64];
static size_t m_RankCount;
static unsigned m_Loads;
static unsigned m_FailSong;
static bool m_FailName;
static int16_t m_Fades[16];
static size_t m_FadeCount;
static char m_Order[64];
static size_t m_OrderCount;

static void M_Order(const char kind)
{
    CHECK(m_OrderCount + 1 < sizeof(m_Order));
    m_Order[m_OrderCount++] = kind;
    m_Order[m_OrderCount] = 0;
}

void Audio_StopSong(void)
{
    M_Order('s');
}

void Audio_StartSong(void)
{
    M_Order('p');
}

RESULT Audio_LoadSong(const char *const name)
{
    M_Order(strcmp(name, "name") == 0 ? 'n' : 'o');
    m_Loads++;
    FAIL_IF(m_Loads == m_FailSong, "Injected score song failure");
    return OK;
}

void Audio_FadeSong(const int8_t speed)
{
    CHECK(m_FadeCount < ARRAY_SIZE(m_Fades));
    m_Fades[m_FadeCount++] = speed;
    M_Order('f');
}

RESULT Saves_LoadRanking(const uint8_t rank, bool *const recreated)
{
    CHECK(m_RankCount < ARRAY_SIZE(m_Ranks));
    m_Ranks[m_RankCount++] = rank;
    *recreated = false;
    return OK;
}

RESULT Saves_GetRankingName(
    CHARACTER character, const uint8_t place,
    uint8_t out[HIGH_SCORES_SECTION_SIZE], size_t *const length)
{
    *length = 0;
    FAIL_IF(m_FailName, "Injected unterminated ranking name");
    memset(out, 0x80 + place, 8);
    out[8] = 0;
    *length = 8;
    return OK;
}

static void M_Prepare(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    memset(&m_Scores, 0, sizeof(m_Scores));
    m_RankCount = m_Loads = m_FailSong = m_FadeCount = m_OrderCount = 0;
    m_Order[0] = 0;
    m_FailName = false;
    Video_Init(&g_HeapAllocator);
    Palette_Init();
    f->assets.background.width = f->menu.width = VIDEO_WIDTH;
    f->assets.background.height = f->menu.height = VIDEO_HEIGHT;
    f->assets.background.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    f->menu.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(f->assets.background.pixels, 6, VIDEO_VISIBLE_SIZE);
    memset(f->menu.pixels, 4, VIDEO_VISIBLE_SIZE);
    for (size_t i = 0; i < 256; i++) {
        f->gaiji[i].rows[0] = 0x8000;
        f->gaiji[i].advance = 16;
    }
    f->numerals.width = f->numerals.height = f->labels.height = 16;
    f->labels.width = 64;
    f->numerals.count = f->labels.count = 10;
    f->numerals.bits_per_pixel = f->labels.bits_per_pixel = 4;
    f->numerals.pixels = Mem_AllocZ(10 * 16 * 16);
    f->labels.pixels = Mem_AllocZ(10 * 64 * 16);
    for (size_t i = 0; i < 10; i++) {
        ((uint8_t *)f->numerals.pixels)[i * 256] = i + 1;
        ((uint8_t *)f->labels.pixels)[i * 1024] = i + 5;
    }
    for (size_t i = 0; i < 10; i++) {
        memset(m_Scores.first.scores[i], 0xa0, 8);
        memset(m_Scores.second.scores[i], 0xa0, 8);
    }
    Wait_Init(&f->clock);
    Wait_Begin(&f->clock, 0);
}

static void M_Init(FIXTURE *const f, const uint8_t rank)
{
    M_Prepare(f);
    Scores_Begin(
        &f->assets, &f->menu, f->gaiji, &f->numerals, &f->labels, rank,
        &f->clock, &f->input);
}

static bool M_Step(FIXTURE *const f, unsigned edges, const INPUT_SAMPLE sample)
{
    bool complete;
    CHECK(Result_Ignore(Scores_Update(&sample, &complete)));
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync(&f->clock);
        CHECK(Result_Ignore(Scores_Update(&sample, &complete)));
    }
    return complete;
}

static void M_Release(FIXTURE *const f)
{
    Mem_Free(f->assets.background.pixels);
    Mem_Free(f->menu.pixels);
    Mem_Free((void *)f->numerals.pixels);
    Mem_Free((void *)f->labels.pixels);
    Video_Shutdown();
}

static void M_End(FIXTURE *const f)
{
    Scores_End();
    M_Release(f);
}

TEST(both_directions_keep_the_original_sample_across_the_first_fade)
{
    FIXTURE f;
    M_Init(&f, 2);
    M_Step(&f, 35, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_RankCount, 1);
    CHECK_EQ_INT(m_Ranks[0], 2);
    M_Step(&f, 1, (INPUT_SAMPLE) { .left = true, .right = true });
    M_Step(&f, 1, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(m_RankCount, 2);
    CHECK_EQ_INT(m_Ranks[1], 1);
    M_Step(&f, 18, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(m_RankCount, 3);
    CHECK_EQ_INT(m_Ranks[2], 2);
    CHECK_EQ_INT(m_FadeCount, 1);
    CHECK_EQ_INT(m_Fades[0], -128);
    M_Step(&f, 18, (INPUT_SAMPLE) { .cancel = true });
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_Fades[1], 1);
    M_Step(&f, 36, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(m_Loads, 1);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_Loads, 1);
    CHECK(M_Step(&f, 1, (INPUT_SAMPLE) {}));
    CHECK_EQ_STR(m_Order, "snpffsop");
    CHECK_EQ_INT(g_Video->pages[0][0], 4);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_End(&f);
}

TEST(score_digits_share_the_owned_super_patterns_with_rank_labels)
{
    FIXTURE f;
    M_Init(&f, 4);
    m_Scores.first.scores[0][7] = 0xa0 + 95;
    m_Scores.first.scores[0][6] = 0xa0 + 10;
    m_Scores.first.stages[0] = 0xff;
    M_Step(&f, 18, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(g_Video->pages[0][96 * VIDEO_WIDTH + 140], 10);
    CHECK_EQ_INT(g_Video->pages[0][96 * VIDEO_WIDTH + 156], 6);
    CHECK_EQ_INT(g_Video->pages[0][96 * VIDEO_WIDTH + 172], 5);
    CHECK_EQ_INT(g_Video->pages[0][96 * VIDEO_WIDTH + 292], 7);
    CHECK_EQ_INT(g_Video->pages[0][98 * VIDEO_WIDTH + 294], 14);
    CHECK_EQ_INT(g_Video->pages[0][376 * VIDEO_WIDTH + 496], 13);
    CHECK_EQ_INT(g_Video->pages[0][376 * VIDEO_WIDTH + 560], 14);
    M_End(&f);
}

TEST(song_and_name_failures_stop_updates_until_end)
{
    for (unsigned mode = 0; mode < 2; mode++) {
        FIXTURE f;
        M_Init(&f, 1);
        m_FailSong = mode == 0 ? 1 : 0;
        m_FailName = mode == 1;
        const INPUT_SAMPLE sample = {};
        bool complete;
        bool success = Result_Ignore(Scores_Update(&sample, &complete));
        for (unsigned i = 0; success && i < 18; i++) {
            Wait_VSync(&f.clock);
            success = Result_Ignore(Scores_Update(&sample, &complete));
        }
        CHECK(!success);
        const size_t count = m_OrderCount;
        CHECK(!Result_Ignore(Scores_Update(&sample, &complete)));
        CHECK_EQ_INT(m_OrderCount, count);
        M_End(&f);
    }
}

static void M_SceneStep(const unsigned edges, const INPUT_SAMPLE sample)
{
    g_SceneRun.sample = &sample;
    g_SceneScores.update();
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync(&g_SceneRun.clock);
        g_SceneScores.update();
    }
    g_SceneRun.sample = nullptr;
}

TEST(scene_starts_at_the_session_rank_and_closes_after_ok)
{
    FIXTURE f;
    M_Prepare(&f);
    memset(&g_SceneRun, 0, sizeof(g_SceneRun));
    g_SceneRun.clock = f.clock;
    TestSession_Edit()->options.rank = 2;
    fake_Assets.scores = f.assets;
    fake_Assets.opening.title.background = f.menu;
    memcpy(fake_Assets.opening.gaiji, f.gaiji, sizeof(f.gaiji));
    fake_Assets.opening.score_numerals = f.numerals;
    fake_Assets.opening.score_labels = f.labels;
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE clear = {};
    g_SceneRun.sample = &clear;
    CHECK(Result_Ignore(g_SceneScores.begin(SCENE_OPENING)));
    M_SceneStep(35, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_RankCount, 1);
    CHECK_EQ_INT(m_Ranks[0], 2);
    M_SceneStep(36, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    CHECK(g_SceneRun.input.actions & GAME_KEY_OK);
    for (unsigned i = 0; i < 8 && fake_Scene.notifies == 0; i++) {
        M_SceneStep(1, (INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    g_SceneRun.result = FAIL("Synthetic failure");
    M_SceneStep(1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    Result_Ignore(g_SceneRun.result);
    g_SceneRun.result = OK;
    g_SceneScores.end(SCENE_OPENING);
    M_Release(&f);
}
