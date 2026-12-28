#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/assets/loaders/high_scores.h"
#include "th05/audio.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/scenes/high_scores.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

typedef struct {
    HIGH_SCORES_ASSETS assets;
    PI_IMAGE menu;
    BFNT numerals;
    BFNT labels;
    TEXT_GLYPH gaiji[256];
} FIXTURE;

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

static uint8_t m_Ranks[64];
static CHARACTER m_Characters[64];
static size_t m_RankCount;
static unsigned m_Loads;
static int16_t m_Fades[16];
static size_t m_FadeCount;
static char m_Order[64];
static size_t m_OrderCount;
static bool m_Begun;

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

void Audio_LoadSong(const MUSIC_ID song)
{
    M_Order(song == MUSIC_NAME ? 'n' : 'o');
    m_Loads++;
}

void Audio_FadeSong(const int8_t speed)
{
    CHECK(m_FadeCount < ARRAY_SIZE(m_Fades));
    m_Fades[m_FadeCount++] = speed;
    M_Order('f');
}

bool HighScores_LoadList(const CHARACTER character, const uint8_t rank)
{
    CHECK(m_RankCount < ARRAY_SIZE(m_Ranks));
    m_Characters[m_RankCount] = character;
    m_Ranks[m_RankCount++] = rank;
    return false;
}

static void M_Names(HIGH_SCORE_LIST *const list)
{
    for (uint8_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        memset(list->names[place], 0x80 + place, HIGH_SCORE_NAME_LENGTH);
    }
}

static void M_Prepare(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    memset(&m_Scores, 0, sizeof(m_Scores));
    M_Names(&m_Scores.first);
    m_RankCount = m_Loads = m_FadeCount = m_OrderCount = 0;
    m_Order[0] = 0;
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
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
        f->numerals.pixels[i * 256] = i + 1;
        f->labels.pixels[i * 1024] = i + 5;
    }
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        memset(m_Scores.first.scores[i], 0xa0, 8);
    }
    Wait_BeginApplication();
    Wait_BeginProgram();
}

static void M_Init(FIXTURE *const f, const uint8_t rank)
{
    M_Prepare(f);
    TestSession_Edit()->options.difficulty = rank;
    fake_Assets.scores = f->assets;
    fake_Assets.opening.title.background = f->menu;
    memcpy(fake_Assets.opening.gaiji, f->gaiji, sizeof(f->gaiji));
    fake_Assets.opening.score_numerals = f->numerals;
    fake_Assets.opening.score_labels = f->labels;
    m_Begun = false;
}

// Runs one step of the scene with sample: its begin, which runs its first
// update, then updates. Fails when it shut the program down; completes
// when it closed.
static RESULT M_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(sample);
    if (m_Begun) {
        g_SceneHighScores.update();
    } else {
        m_Begun = true;
        CHECK(Result_Ignore(g_SceneHighScores.begin(SCENE_TITLE)));
    }
    const bool notified = fake_Scene.notifies > 0;
    *complete = notified && fake_Scene.event == SCENE_EVENT_DONE;
    if (notified && fake_Scene.event == SCENE_EVENT_SHUTDOWN) {
        return FAIL("High scores scene shut down");
    }
    return OK;
}

static bool M_Step(FIXTURE *const f, unsigned edges, const INPUT_SAMPLE sample)
{
    bool complete;
    CHECK(Result_Ignore(M_Update(&sample, &complete)));
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync();
        CHECK(Result_Ignore(M_Update(&sample, &complete)));
    }
    return complete;
}

static void M_Release(FIXTURE *const f)
{
    Mem_Free(f->assets.background.pixels);
    Mem_Free(f->menu.pixels);
    Mem_Free(f->numerals.pixels);
    Mem_Free(f->labels.pixels);
    Video_Shutdown();
}

static void M_End(FIXTURE *const f)
{
    g_SceneHighScores.end(SCENE_TITLE);
    M_Release(f);
}

TEST(both_directions_keep_the_original_sample_across_the_first_fade)
{
    FIXTURE f;
    M_Init(&f, 2);
    M_Step(&f, 35, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_RankCount, 4);
    for (size_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(m_Characters[i], (CHARACTER)i);
        CHECK_EQ_INT(m_Ranks[i], 2);
    }
    M_Step(&f, 1, (INPUT_SAMPLE) { .left = true, .right = true });
    M_Step(&f, 1, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(m_RankCount, 8);
    CHECK_EQ_INT(m_Ranks[7], 1);
    M_Step(&f, 18, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(m_RankCount, 12);
    CHECK_EQ_INT(m_Ranks[11], 2);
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

TEST(places_sit_in_four_columns_with_the_ninth_digit_and_rank_labels)
{
    FIXTURE f;
    M_Init(&f, 4);
    m_Scores.first.scores[0][7] = 0xa0 + 95;
    m_Scores.first.scores[0][6] = 0xa0 + 10;
    m_Scores.first.stages[0] = 0xff;
    M_Step(&f, 18, (INPUT_SAMPLE) {});
    const uint8_t *const page = g_Video->pages[0];
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 142], 10);
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 158], 6);
    // SCNUM's unused patterns stay undrawn.
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 174], 6);
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 190], 1);
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 294], 7);
    CHECK_EQ_INT(page[90 * VIDEO_WIDTH + 296], 14);
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 8], 7);
    CHECK_EQ_INT(page[88 * VIDEO_WIDTH + 328], 7);
    CHECK_EQ_INT(page[224 * VIDEO_WIDTH + 8], 7);
    CHECK_EQ_INT(page[224 * VIDEO_WIDTH + 328], 7);
    CHECK_EQ_INT(page[248 * VIDEO_WIDTH + 328], 2);
    CHECK_EQ_INT(page[376 * VIDEO_WIDTH + 496], 13);
    CHECK_EQ_INT(page[376 * VIDEO_WIDTH + 560], 14);
    M_End(&f);
}

TEST(name_failure_stops_updates_until_end)
{
    FIXTURE f;
    M_Init(&f, 1);
    memset(&m_Scores.first, 0x81, sizeof(m_Scores.first));
    const INPUT_SAMPLE sample = {};
    bool complete;
    bool success = Result_Ignore(M_Update(&sample, &complete));
    for (unsigned i = 0; success && i < 18; i++) {
        Wait_VSync();
        success = Result_Ignore(M_Update(&sample, &complete));
    }
    CHECK(!success);
    const size_t count = m_OrderCount;
    CHECK(!Result_Ignore(M_Update(&sample, &complete)));
    CHECK_EQ_INT(m_OrderCount, count);
    M_End(&f);
}

static void M_SceneStep(const unsigned edges, const INPUT_SAMPLE sample)
{
    Input_Store(&sample);
    g_SceneHighScores.update();
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync();
        g_SceneHighScores.update();
    }
}

TEST(scene_starts_at_the_session_rank_and_closes_after_ok)
{
    FIXTURE f;
    M_Init(&f, 2);
    Input_Clear();
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE clear = {};
    Input_Store(&clear);
    CHECK(Result_Ignore(g_SceneHighScores.begin(SCENE_TITLE)));
    M_SceneStep(35, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_RankCount, 4);
    CHECK_EQ_INT(m_Ranks[0], 2);
    M_SceneStep(36, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    CHECK(g_Input->actions & GAME_KEY_OK);
    for (unsigned i = 0; i < 8 && fake_Scene.notifies == 0; i++) {
        M_SceneStep(1, (INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    g_SceneHighScores.end(SCENE_TITLE);
    M_Release(&f);
}
