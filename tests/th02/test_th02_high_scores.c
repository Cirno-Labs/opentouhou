#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/program.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_saves.h"
#include "tests/th02/th02_session.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/display/draw.h"
#include "th02/high_scores.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/high_scores.h"
#include "th02/scenes/name_entry.h"
#include "th02/wait.h"

#include "core/base/utils.h"

#include <string.h>

static INPUT_SAMPLE m_Input;
static uint8_t m_Logo[160];
// The last update wrote the high scores.
static bool m_Saved;

static void M_Init(void)
{
    Fake_Reset();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    memset(&m_Input, 0, sizeof(m_Input));
    TestPalette_Zero();
    TestTram_Init();
    Settings_Set(&(SETTINGS) {});
    TestVideo_Init();
    TestVideo_Fill(0, 7);
    TestVideo_Fill(1, 7);
    TestTram_Fill(0x5a, 0x5b);
    Draw_ClipReset();
    Palette_Bind(Video_SetDac);
    Palette_SetToneQuiet(50);
    if (fake_ProgramUserFiles == nullptr) {
        fake_ProgramUserFiles = TestSaves_Mount("scores-user");
    }
    TestSaves_InitScores(nullptr);
    HIGH_SCORES_ASSETS *const assets = &fake_Assets.scores;
    for (int i = 0; i < 16; i++) {
        assets->palette[i] = (GFX_COLOR) { i * 17, 0, 0, 255 };
    }
    for (int i = 0; i < HIGH_SCORES_DATE_GLYPHS; i++) {
        assets->dates[i] =
            TestTram_Glyph((uint16_t)(HIGH_SCORES_DATE_FIRST + i), false);
    }
    for (int i = 0; i < 2; i++) {
        assets->logo[i] =
            (PATTERN) { .size = 0x0210, .data = m_Logo, .storage_size = 160 };
    }
}

// Runs one update, after a VSync if vsync; returns whether the scene
// requested the next one.
static bool M_Update(const SCENE_STRATEGY *const scene, const bool vsync)
{
    if (vsync) {
        Wait_VSync();
    }
    Input_Store(&m_Input);
    const int notifies = Fake_CallCount("Scene_Notify");
    scene->update();
    CHECK(IS_OK(HighScores_FlushSaves()));
    m_Saved = Vfs_Exists(fake_ProgramUserFiles, "HUUHI.DAT");
    if (m_Saved) {
        CHECK(IS_OK(Vfs_Remove(fake_ProgramUserFiles, "HUUHI.DAT")));
    }
    return Fake_CallCount("Scene_Notify") != notifies;
}

// Runs VSync ticks until the scene requests the next one; returns how
// many ran.
static int M_Run(const SCENE_STRATEGY *const scene)
{
    int ticks = 1;
    while (!M_Update(scene, true) && ticks < 40000) {
        ticks++;
    }
    return ticks;
}

// Begins the name entry for a difficulty 1 run of score at stage 2 or in the
// ending, dated 2026-11-22.
static void M_BeginEntry(const int32_t score, const bool ending)
{
    M_Init();
    TestVSync_Set(0, 65530, 0);
    TestSession_Set((SESSION) {
        .score = score,
        .difficulty = 1,
        .stage = 1,
        .shot_type = 2,
    });
    m_Input.shot = true;
    m_Input.date = 20261122;
    Input_Store(&m_Input);
    CHECK(
        IS_OK(g_SceneNameEntry.begin(ending ? SCENE_ENDING : SCENE_GAMEPLAY)));
}

TEST(qualified_entry_binds_text_and_date_and_requests_save_only_once)
{
    for (size_t ending = 0; ending < 2; ending++) {
        M_BeginEntry(123456, ending != 0);
        const HIGH_SCORE_LIST *const lists = g_HighScores->lists;
        const HIGH_SCORE *const entry = &lists[1].entries[0];
        CHECK_EQ_INT(entry->score, 123456);
        CHECK_EQ_INT(entry->stage, ending != 0 ? 127 : 2);
        CHECK_EQ_INT(entry->year, 2026);
        CHECK_EQ_INT(entry->month, 11);
        CHECK_EQ_INT(entry->day, 22);
        CHECK_EQ_INT(entry->shot_type, 2);
        CHECK(!M_Update(&g_SceneNameEntry, false));
        m_Input.shot = false;
        CHECK(!M_Update(&g_SceneNameEntry, true));
        CHECK(!M_Update(&g_SceneNameEntry, true));
        m_Input.shot = true;
        CHECK(!M_Update(&g_SceneNameEntry, true));
        CHECK_EQ_INT(entry->name_glyphs[0], 0xaa);
        m_Input.shot = false;
        M_Update(&g_SceneNameEntry, true);
        M_Update(&g_SceneNameEntry, true);
        m_Input.cancel = true;
        CHECK(M_Update(&g_SceneNameEntry, true));
        CHECK(m_Saved);
        CHECK_EQ_INT(
            fake_Scene.event,
            ending != 0 ? SCENE_EVENT_DONE : SCENE_EVENT_CONTINUE_PROMPT);
        CHECK_EQ_INT(g_WaitVSync->count2, 0);
        CHECK_EQ_INT(lists[0].entries[0].score, 10000);
        CHECK_EQ_INT(lists[2].entries[0].score, 10000);
        TestVideo_Free();
    }
}

TEST(nonqualifying_wait_ignores_space_and_requires_release_then_held_key)
{
    M_BeginEntry(999, false);
    const HIGH_SCORES saved = *g_HighScores;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK(!M_Update(&g_SceneNameEntry, true));
    }
    m_Input.shot = false;
    m_Input.alt_shot = true;
    for (size_t frame = 0; frame < 4; frame++) {
        CHECK(!M_Update(&g_SceneNameEntry, true));
    }
    m_Input.alt_shot = false;
    m_Input.shot = true;
    bool done = false;
    for (size_t frame = 0; frame < 4 && !done; frame++) {
        done = M_Update(&g_SceneNameEntry, true);
        CHECK(!m_Saved);
    }
    CHECK(done);
    CHECK(memcmp(&saved, g_HighScores, sizeof(saved)) == 0);
    TestVideo_Free();
}

TEST(main_name_entry_score_uses_modulo_arithmetic_and_full_continue_word)
{
    CHECK_EQ_INT(HighScores_GetMainScore(12345, 7), 123457);
    CHECK_EQ_INT(HighScores_GetMainScore(INT32_MIN, UINT16_MAX), 65535);
    CHECK_EQ_INT(HighScores_GetMainScore(INT32_MAX, 0), -10);
    CHECK_EQ_INT(HighScores_GetMainScore(-1, UINT16_MAX), 65525);
}

// Begins the browse from the title's menu, for 2000 frames, with Shot
// held if held.
static void M_BeginView(const bool held)
{
    M_Init();
    TestVSync_Set(0, 0, 0);
    m_Input.shot = held;
    Input_Store(&m_Input);
    CHECK(IS_OK(g_SceneHighScores.begin(SCENE_TITLE)));
}

TEST(view_opening_key_must_be_released_before_a_later_press_exits)
{
    M_BeginView(true);
    for (int frame = 0; frame < 3; frame++) {
        CHECK(!M_Update(&g_SceneHighScores, true));
    }
    m_Input.shot = false;
    CHECK(!M_Update(&g_SceneHighScores, true));
    m_Input.ok = true;
    CHECK(!M_Update(&g_SceneHighScores, true));
    CHECK_EQ_INT(M_Run(&g_SceneHighScores), 20);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    TestVideo_Free();
}

TEST(view_timeout_runs_duration_plus_one_frames_before_the_final_hold)
{
    M_BeginView(false);
    CHECK_EQ_INT(M_Run(&g_SceneHighScores), 2000 + 1 + 20);
    TestVideo_Free();
}

TEST(view_any_key_exits_after_a_clear_poll)
{
    bool *const keys[] = {
        &m_Input.up,   &m_Input.down,   &m_Input.left, &m_Input.right,
        &m_Input.shot, &m_Input.cancel, &m_Input.ok,   &m_Input.quit,
    };
    for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
        M_BeginView(false);
        *keys[i] = true;
        CHECK(!M_Update(&g_SceneHighScores, true));
        CHECK_EQ_INT(M_Run(&g_SceneHighScores), 20);
        TestVideo_Free();
    }
}

TEST(view_begin_preserves_hidden_memory_and_shows_the_purple_rectangle)
{
    M_BeginView(false);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Palette->tone, 50);
    CHECK_EQ_INT(g_DrawClip->left, 128);
    CHECK_EQ_INT(g_DrawClip->right, 512);
    CHECK_EQ_INT(g_DrawClip->top, 96);
    CHECK_EQ_INT(g_DrawClip->bottom, 304);
    for (size_t page = 0; page < 2; page++) {
        for (size_t index = 0; index < VIDEO_PAGE_SIZE; index++) {
            const size_t x = index % VIDEO_WIDTH;
            const size_t y = index / VIDEO_WIDTH;
            const bool table = x >= 128 && x <= 512 && y >= 96 && y <= 304;
            if (page == 0 && table && index < VIDEO_VISIBLE_SIZE) {
                // The first frame's logos.
                continue;
            }
            const uint8_t expected = index >= VIDEO_VISIBLE_SIZE //
                ? 7
                : table //
                    ? 10
                    : 0;
            CHECK_EQ_INT(g_Video->pages[page][index], expected);
        }
    }
    CHECK(!M_Update(&g_SceneHighScores, true));
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    m_Input.shot = true;
    CHECK(!M_Update(&g_SceneHighScores, true));
    CHECK_EQ_INT(M_Run(&g_SceneHighScores), 20);
    CHECK_EQ_INT(g_DrawClip->left, 0);
    CHECK_EQ_INT(g_DrawClip->right, 639);
    CHECK_EQ_INT(g_DrawClip->bottom, 399);
    TestVideo_Free();
}

TEST(view_table_uses_live_difficulty_and_preserves_blank_digits_and_raw_dates)
{
    M_Init();
    Settings_Set(&(SETTINGS) { .difficulty = 2 });
    HIGH_SCORES high_scores = *g_HighScores;
    HIGH_SCORE_LIST *const list = &high_scores.lists[2];
    list->entries[0].score = 0;
    list->entries[1].score = -1;
    list->entries[2].stage = 127;
    list->entries[0].year = 2026;
    list->entries[0].month = 255;
    list->entries[0].day = 31;
    TestSaves_InitScores(&high_scores);
    const HIGH_SCORES before = *g_HighScores;
    TestVSync_Set(0, 0, 0);
    Input_Store(&m_Input);
    CHECK(IS_OK(g_SceneHighScores.begin(SCENE_TITLE)));
    for (size_t x = 26; x < 42; x++) {
        CHECK_EQ_INT(TestTram_Code(7 * 80 + x), 0x5a);
    }
    CHECK_EQ_INT(TestTram_Code(8 * 80 + 40), 0x1f57);
    CHECK_EQ_INT(TestTram_Code(9 * 80 + 44), 0x7057);
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 56), '2');
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 59), '6');
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 60), '/');
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 61), '0');
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 62), '/');
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 64), '3');
    CHECK_EQ_INT(TestTram_Code(7 * 80 + 65), '1');
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 8), 0x2157);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 10), 0x2057);
    CHECK(memcmp(&before, g_HighScores, sizeof(before)) == 0);
    TestVideo_Free();
}
