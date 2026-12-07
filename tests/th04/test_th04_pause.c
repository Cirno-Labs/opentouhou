#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/pause.h"
#include "th04/display/text.h"
#include "th04/gameplay.h"
#include "th04/input.h"
#include "th04/scenes/pause.h"
#include "th04/wait.h"

static TEXT_FONT m_Font;
static PAUSE_ASSETS m_Assets;
static TEST_ALLOCATOR m_Memory;
static const uint8_t m_EraseRows[] = { 12, 14, 15 };

static unsigned m_Resumes;
static bool m_Quit;

// What a step of the pause scene chose, read from its notices: it closes
// and resumes gameplay with the choice once the menu completes.
typedef enum {
    PAUSE_WAIT,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

void Gameplay_ResumePause(const bool quit)
{
    m_Resumes++;
    m_Quit = quit;
}

static uint16_t M_Gaiji(const uint8_t glyph)
{
    return (uint16_t)(((glyph & 127) << 8) | (0x56 + (glyph >> 7)));
}

static void M_Prepare(const uint16_t inherited)
{
    TestAllocator_Init(&m_Memory);
    uint8_t *const rom = Mem_AllocZ(288768);
    READER reader;
    Reader_OpenBuffer(&reader, rom, 288768, nullptr);
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &m_Font.rom)));
    Reader_Close(&reader);
    Mem_Free(rom);
    CHECK(Result_Ignore(
        PauseAssets_Load(&m_Font, &m_Memory.allocator, &m_Assets)));
    CHECK_EQ_INT(m_Assets.blank_row.count, 4);
    Text_InitRam();
    Wait_BeginApplication();
    Wait_BeginProgram();
    Input_Keep(&(INPUT_FRAME) { .actions = inherited });
    fake_Assets.pause = m_Assets;
}

static void M_End(void)
{
    g_ScenePause.end(SCENE_GAMEPLAY);
    PauseAssets_Free(&m_Assets, &m_Memory.allocator);
    PauseAssets_Free(&m_Assets, &m_Memory.allocator);
    CHECK_EQ_INT(m_Memory.live_blocks, 0);
    CHECK_EQ_INT(m_Memory.size_errors, 0);
    Fonts_Free(&m_Font);
    Text_ShutdownRam();
}

static PAUSE_RESULT M_Result(void)
{
    if (m_Resumes == 0) {
        CHECK_EQ_INT(fake_Scene.notifies, 0);
        return PAUSE_WAIT;
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    return m_Quit ? PAUSE_QUIT : PAUSE_RESUME;
}

// Begins the scene with sample, which runs its first update.
static PAUSE_RESULT M_Begin(const INPUT_SAMPLE *const sample)
{
    fake_Scene.notifies = m_Resumes = 0;
    Input_Store(sample);
    CHECK(Result_Ignore(g_ScenePause.begin(SCENE_GAMEPLAY)));
    return M_Result();
}

static PAUSE_RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    fake_Scene.notifies = m_Resumes = 0;
    Input_Store(sample);
    g_ScenePause.update();
    return M_Result();
}

static PAUSE_RESULT M_Edge(const INPUT_SAMPLE *const sample)
{
    Wait_VSync();
    return M_Update(sample);
}

static void M_StartPress(void)
{
    const INPUT_SAMPLE clear = {};
    CHECK_EQ_INT(M_Begin(&clear), PAUSE_WAIT);
    CHECK_EQ_INT(M_Edge(&clear), PAUSE_WAIT);
}

static void M_CheckErased(void)
{
    for (size_t i = 0; i < sizeof(m_EraseRows); i++) {
        for (size_t column = 26; column < 30; column++) {
            CHECK_EQ_INT(g_Text->codes[m_EraseRows[i]][column], ' ');
            CHECK_EQ_INT(
                g_Text->attributes[m_EraseRows[i]][column], TEXT_WHITE);
        }
    }
}

TEST(raw_release_uses_host_ticks_without_waiting_for_a_counted_irq)
{
    M_Prepare(GAME_KEY_CANCEL);
    const INPUT_SAMPLE held = { .cancel = true, .focus = true };
    const INPUT_SAMPLE clear = {};
    Wait_BeginProgram();
    Wait_VSync();
    CHECK_EQ_INT(g_Text->codes[12][26], 0);
    CHECK_EQ_INT(M_Begin(&held), PAUSE_WAIT);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_WaitVSync->count2, 1);
    CHECK(g_Input->focus);
    CHECK_EQ_INT(M_Update(&clear), PAUSE_WAIT);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_CANCEL);
    CHECK_EQ_INT(g_Text->codes[12][26], 0);
    CHECK(!Wait_HostTick());
    CHECK_EQ_INT(M_Update(&clear), PAUSE_WAIT);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 1);
    CHECK_EQ_INT(g_Text->codes[12][26], M_Gaiji(0xf0));
    CHECK_EQ_INT(g_Text->attributes[14][26], TEXT_WHITE | TEXT_UNDERLINE);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK(!g_Input->focus);
    const VSYNC_COUNTERS before = *g_WaitVSync;
    const INPUT_FRAME input = *g_Input;
    g_ScenePause.end(SCENE_GAMEPLAY);
    CHECK_EQ_INT(memcmp(g_WaitVSync, &before, sizeof(before)), 0);
    CHECK_EQ_INT(memcmp(g_Input, &input, sizeof(input)), 0);
    CHECK_EQ_INT(g_Text->codes[12][26], M_Gaiji(0xf0));
    M_End();
}

TEST(q_wins_after_one_direction_toggle_and_retains_labels_and_latch)
{
    M_Prepare(0);
    M_StartPress();
    const INPUT_SAMPLE all = {
        .up = true,
        .down = true,
        .q = true,
        .cancel = true,
        .shot = true,
        .ok = true,
        .focus = true,
    };
    CHECK_EQ_INT(M_Update(&all), PAUSE_WAIT);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(M_Edge(&all), PAUSE_QUIT);
    CHECK_EQ_INT(g_Text->attributes[14][26], TEXT_YELLOW);
    CHECK_EQ_INT(g_Text->attributes[15][26], TEXT_WHITE | TEXT_UNDERLINE);
    CHECK_EQ_INT(g_Text->codes[12][26], M_Gaiji(0xf0));
    CHECK_EQ_INT(
        g_Input->actions,
        GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_Q | GAME_KEY_CANCEL
            | GAME_KEY_SHOT | GAME_KEY_OK);
    CHECK(g_Input->focus);
    const INPUT_SAMPLE clear = {};
    CHECK_EQ_INT(M_Update(&clear), PAUSE_QUIT);
    CHECK(g_Input->focus);
    M_End();
}

TEST(cancel_precedes_confirmation_and_a_released_latch_finishes_without_delay)
{
    M_Prepare(0);
    M_StartPress();
    Input_Keep(&(INPUT_FRAME) {
        .actions = GAME_KEY_DOWN | GAME_KEY_CANCEL | GAME_KEY_SHOT,
        .focus = true,
    });
    const INPUT_SAMPLE clear = {};
    CHECK_EQ_INT(M_Edge(&clear), PAUSE_RESUME);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK(!g_Input->focus);
    M_CheckErased();
    M_End();
}

TEST(confirmed_quit_waits_for_raw_release_and_a_new_visit_resets_selection)
{
    M_Prepare(0);
    M_StartPress();
    const INPUT_SAMPLE choose = { .down = true, .ok = true };
    const INPUT_SAMPLE clear = {};
    CHECK_EQ_INT(M_Edge(&choose), PAUSE_WAIT);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_Text->attributes[15][26], TEXT_WHITE | TEXT_UNDERLINE);
    CHECK_EQ_INT(M_Update(&clear), PAUSE_WAIT);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_DOWN | GAME_KEY_OK);
    CHECK(!Wait_HostTick());
    CHECK_EQ_INT(M_Update(&clear), PAUSE_QUIT);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    M_CheckErased();
    g_ScenePause.end(SCENE_GAMEPLAY);
    M_StartPress();
    const INPUT_SAMPLE shot = { .shot = true };
    CHECK_EQ_INT(M_Edge(&shot), PAUSE_WAIT);
    CHECK(Wait_HostTick());
    CHECK_EQ_INT(M_Update(&clear), PAUSE_RESUME);
    M_CheckErased();
    M_End();
}

TEST(inactive_clock_uses_host_raw_poll_but_never_completes_menu_delay)
{
    M_Prepare(GAME_KEY_CANCEL);
    Wait_EndProgram();
    const INPUT_SAMPLE held = { .cancel = true };
    const INPUT_SAMPLE clear = {};
    CHECK_EQ_INT(M_Begin(&held), PAUSE_WAIT);
    CHECK_EQ_INT(M_Update(&clear), PAUSE_WAIT);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_CANCEL);
    CHECK(!Wait_HostTick());
    CHECK_EQ_INT(M_Update(&clear), PAUSE_WAIT);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(g_Text->codes[12][26], M_Gaiji(0xf0));
    const INPUT_SAMPLE q = { .q = true };
    for (size_t i = 0; i < 3; i++) {
        CHECK_EQ_INT(M_Edge(&q), PAUSE_WAIT);
        CHECK_EQ_INT(g_Input->actions, 0);
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    M_End();
}

TEST(failed_load_is_empty_and_free_is_safe)
{
    TestAllocator_Init(&m_Memory);
    const TEXT_FONT missing = {};
    PAUSE_ASSETS assets = {};
    CHECK(!Result_Ignore(
        PauseAssets_Load(&missing, &m_Memory.allocator, &assets)));
    CHECK(assets.blank_row.glyphs == nullptr);
    CHECK_EQ_INT(assets.blank_row.count, 0);
    PauseAssets_Free(&assets, &m_Memory.allocator);
    CHECK_EQ_INT(m_Memory.live_blocks, 0);
}

TEST(scene_closes_and_resumes_gameplay_with_the_choice)
{
    for (unsigned quit = 0; quit < 2; quit++) {
        M_Prepare(0);
        Input_Clear();
        fake_Scene.notifies = m_Resumes = 0;
        const INPUT_SAMPLE clear = {};
        const INPUT_SAMPLE choose = { .down = true, .ok = true };
        Input_Store(&clear);
        CHECK(Result_Ignore(g_ScenePause.begin(SCENE_GAMEPLAY)));
        Wait_VSync();
        g_ScenePause.update();
        if (quit == 0) {
            Input_Keep(&(INPUT_FRAME) {
                .actions = GAME_KEY_DOWN | GAME_KEY_CANCEL | GAME_KEY_SHOT,
                .focus = true,
            });
            Wait_VSync();
            g_ScenePause.update();
        } else {
            Input_Store(&choose);
            Wait_VSync();
            g_ScenePause.update();
            Input_Store(&clear);
            g_ScenePause.update();
            CHECK_EQ_INT(fake_Scene.notifies, 0);
            CHECK(!Wait_HostTick());
            g_ScenePause.update();
        }
        CHECK_EQ_INT(fake_Scene.notifies, 1);
        CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
        CHECK_EQ_INT(m_Resumes, 1);
        CHECK_EQ_INT(m_Quit, quit != 0);
        g_ScenePause.end(SCENE_NONE);
        M_End();
    }
}
