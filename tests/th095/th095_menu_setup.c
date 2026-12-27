#include "tests/th095/th095_menu_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/game.h"
#include "th095/progress.h"
#include "th095/saves.h"
#include "th095/settings.h"

#include "core/base/memory.h"
#include "core/base/utils.h"

#include <stdint.h>

// Bounds the ticks from the boot to the title menu's input.
#define M_BOOT_TICKS 200
// Bounds the ticks that a screen takes to open.
#define M_OPEN_TICKS 60
// Counts the calcs of a screen's phase before it takes input: the title
// and the option menu wait 30, the help 20.
#define M_INPUT_CALCS 30
// Numbers the sprites up to ascii.anm's last.
#define M_SPRITE_COUNT 0x121

const BUTTONS_SAMPLE g_MenuNoInput = {};

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

static const char *const m_Files[] = {
    "nowloading.anm", "text.anm", "ascii.anm", "capture.anm", "title_v.anm",
};

static const BUTTONS_SAMPLE m_Photo = { .photo = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static ANM_BUILDER m_Builder;
static char *m_Directory;

// Adds an ANM to the builder whose scripts, numbered from first on, each
// show sprite 0 and stop.
static void M_AddAnm(const int32_t first, const int32_t count)
{
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 64, 64, "@");
    for (int32_t id = 0; id < M_SPRITE_COUNT; id++) {
        AnmBuilder_AddSprite(anm, id, 0.0f, 0.0f, 16.0f, 16.0f);
    }
    const uint32_t args[1] = { 0 };
    for (int32_t id = first; id < first + count; id++) {
        const int32_t script = AnmBuilder_BeginScript(anm, id);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
}

// Writes each ANM file but title.anm with the scripts that one entry
// holds, and title.anm with every script that the menus keep, in two
// entries.
static void M_WriteFiles(void)
{
    AnmBuilder_Init(&m_Builder);
    M_AddAnm(0, ANM_BUILDER_MAX_SCRIPTS);
    for (size_t i = 0; i < ARRAY_SIZE(m_Files); i++) {
        AnmBuilder_WriteFile(&m_Builder, m_Directory, m_Files[i]);
    }
    M_AddAnm(
        ANM_BUILDER_MAX_SCRIPTS, MENU_SCRIPT_COUNT - ANM_BUILDER_MAX_SCRIPTS);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "title.anm");
}

// Runs until the screen takes input: past its first phase and the calcs
// that it waits.
static void M_RunToInput(const MENU_SCREEN screen)
{
    int32_t ticks = 0;
    while ((g_Menu->screen != screen || g_Menu->phase == 0
            || g_Menu->timer.current < M_INPUT_CALCS)
           && ticks < M_OPEN_TICKS) {
        MenuSetup_Tick(g_MenuNoInput);
        ticks++;
    }
    CHECK_EQ_INT(g_Menu->screen, screen);
    CHECK(g_Menu->timer.current >= M_INPUT_CALCS);
}

void MenuSetup_Start(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteFiles();
    GfxRecorder_Start();
    FakeHost_Reset();
    Settings_Reset();
    Progress_Reset();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Game_Init(), LOG_LEVEL_ERROR));
    // The menu keeps the last game's screen until the title begins, in the
    // first tick.
    int32_t ticks = 0;
    do {
        MenuSetup_Tick(g_MenuNoInput);
        ticks++;
    } while (g_Menu->screen != MENU_SCREEN_MAIN && ticks < M_BOOT_TICKS);
    M_RunToInput(MENU_SCREEN_MAIN);
}

void MenuSetup_Stop(void)
{
    Game_Shutdown();
    Anm_ShutdownText();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Saves_Free();
    Mem_Free(m_Directory);
}

void MenuSetup_Tick(const BUTTONS_SAMPLE input)
{
    CHECK(Game_Tick(&input));
}

void MenuSetup_Press(const BUTTONS_SAMPLE input)
{
    MenuSetup_Tick(input);
    MenuSetup_Tick(g_MenuNoInput);
}

void MenuSetup_PressTo(const BUTTONS_SAMPLE input, const MENU_SCREEN screen)
{
    MenuSetup_Tick(input);
    M_RunToInput(screen);
}

void MenuSetup_Choose(const int32_t entry)
{
    while (g_Menu->cursor.selection != entry) {
        const int32_t before = g_Menu->cursor.selection;
        MenuSetup_Press(m_Down);
        CHECK(g_Menu->cursor.selection != before);
    }
    MenuSetup_Tick(m_Photo);
    CHECK(g_Menu->screen != MENU_SCREEN_MAIN);
    M_RunToInput(g_Menu->screen);
}
