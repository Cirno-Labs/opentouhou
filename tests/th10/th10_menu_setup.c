#include "tests/th10/th10_menu_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/game.h"
#include "th10/saves.h"
#include "th10/settings.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <stdint.h>
#include <string.h>

// Bounds the ticks from the boot to the title's opening: the loading
// screen draws 300 frames first.
#define M_BOOT_TICKS 400
// Bounds the ticks that a screen takes to open.
#define M_OPEN_TICKS 60

const BUTTONS_SAMPLE g_MenuNoInput = {};

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };

static const char *const m_Files[] = {
    "sig.anm",      "ascii.anm", "text.anm",    "capture.anm", "front.anm",
    "bullet.anm",   "title.anm", "title_v.anm", "stage.anm",   "pl00.anm",
    "st01logo.anm", "e00.anm",   "e06.anm",     "staff.anm",   "st02logo.anm",
};

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static char *m_Directory;

// The files that MenuSetup_AddFile queued for the next start.
#define M_EXTRA_FILES 4

typedef struct {
    const char *name;
    void *data;
    size_t size;
} M_FILE;

static M_FILE m_Extra[M_EXTRA_FILES];
static int32_t m_ExtraCount;

// Writes stage01.std and stage02.std, which replays may start on: no
// objects and no instances, naming stage.anm, with a script that stops at
// once.
static void M_WriteStage(void)
{
    uint8_t std[0xb0] = {};
    const uint32_t instances = 0x94;
    const uint32_t script = 0xa0;
    memcpy(&std[4], &instances, sizeof(instances));
    memcpy(&std[8], &script, sizeof(script));
    memcpy(&std[0x10], "stage.anm", 9);
    const int16_t end = -1;
    memcpy(&std[instances], &end, sizeof(end));
    const int16_t stop_size = 8;
    memcpy(&std[script + 6], &stop_size, sizeof(stop_size));
    const int32_t last = -1;
    memcpy(&std[script + 8], &last, sizeof(last));
    Th10Data_WriteFile(m_Directory, "stage01.std", std, sizeof(std));
    Th10Data_WriteFile(m_Directory, "stage02.std", std, sizeof(std));
}

// Writes stage01.ecl and stage02.ecl: a main that waits and ends.
static void M_WriteEnemies(void)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 100000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    uint8_t ecl[256] = {};
    const size_t size = Th10Ecl_Build(ecl, sizeof(ecl), nullptr, 0, subs, 1);
    Th10Data_WriteFile(m_Directory, "stage01.ecl", ecl, size);
    Th10Data_WriteFile(m_Directory, "stage02.ecl", ecl, size);
}

// Writes pl00a.sht: Reimu A's speeds and ten lists without shots.
static void M_WriteShotType(void)
{
    uint8_t sht[0x194] = {};
    const uint16_t header[2] = { 3, 10 };
    memcpy(&sht[0], header, sizeof(header));
    const float speeds[2] = { 4.5f, 2.0f };
    memcpy(&sht[0x10], speeds, sizeof(speeds));
    const uint32_t list = 0x160;
    for (size_t i = 0; i < 10; i++) {
        memcpy(&sht[0x110 + i * 8], &list, sizeof(list));
    }
    sht[list] = 0xff;
    Th10Data_WriteFile(m_Directory, "pl00a.sht", sht, sizeof(sht));
}

// Writes each ANM file with the first scripts that the builder holds, each
// showing sprite 0 and stopping. A sprite of a later script is removed as
// it spawns, which the menus' timers do not wait on. Also writes stages 1
// and 2, the shot type and Reimu's dialogue files of both, without
// scripts.
static void M_WriteFiles(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    const uint32_t args[1] = { 0 };
    for (int32_t id = 0; id < ANM_BUILDER_MAX_SCRIPTS; id++) {
        const int32_t script = AnmBuilder_BeginScript(anm, id);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        AnmBuilder_End(anm, script);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Files); i++) {
        AnmBuilder_WriteFile(&builder, m_Directory, m_Files[i]);
    }
    M_WriteStage();
    M_WriteEnemies();
    M_WriteShotType();
    const uint8_t no_dialogue[4] = {};
    Th10Data_WriteFile(m_Directory, "st01_00.msg", no_dialogue, 4);
    Th10Data_WriteFile(m_Directory, "st02_00.msg", no_dialogue, 4);
    for (int32_t i = 0; i < m_ExtraCount; i++) {
        const M_FILE *const file = &m_Extra[i];
        Th10Data_WriteFile(m_Directory, file->name, file->data, file->size);
        Mem_Free(file->data);
    }
    m_ExtraCount = 0;
}

// Runs until the screen takes input: its phase 2, past the opening calcs.
static void M_RunToInput(const MENU_SCREEN screen)
{
    int32_t ticks = 0;
    while ((g_Menu->screen != screen || g_Menu->phase != 2)
           && ticks < M_OPEN_TICKS) {
        MenuSetup_Tick(g_MenuNoInput);
        ticks++;
    }
    CHECK_EQ_INT(g_Menu->screen, screen);
    CHECK_EQ_INT(g_Menu->phase, 2);
}

void MenuSetup_Start(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteFiles();
    GfxRecorder_Start();
    FakeHost_Reset();
    Settings_Reset();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_InitText(nullptr), LOG_LEVEL_ERROR));
    Saves_Load();
    CHECK(Result_Log(Game_Init(), LOG_LEVEL_ERROR));
    int32_t ticks = 0;
    while (g_Menu->screen != MENU_SCREEN_OPENING && ticks < M_BOOT_TICKS) {
        MenuSetup_Tick(g_MenuNoInput);
        ticks++;
    }
    M_RunToInput(MENU_SCREEN_OPENING);
}

void MenuSetup_AddFile(
    const char *const name, const void *const data, const size_t size)
{
    ASSERT(m_ExtraCount < M_EXTRA_FILES);
    m_Extra[m_ExtraCount++] = (M_FILE) {
        .name = name,
        .data = Mem_Dup(data, size),
        .size = size,
    };
}

void MenuSetup_Stop(void)
{
    Game_Shutdown();
    Saves_Free();
    Anm_ShutdownText();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

void MenuSetup_Tick(const BUTTONS_SAMPLE input)
{
    CHECK(MenuSetup_TickRunning(input));
}

bool MenuSetup_TickRunning(const BUTTONS_SAMPLE input)
{
    const bool running = Game_Tick(&input);
    Saves_ScanReplays();
    return running;
}

void MenuSetup_Run(const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        MenuSetup_Tick(g_MenuNoInput);
    }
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

void MenuSetup_OpenMenu(void)
{
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_MAIN);
}

void MenuSetup_Choose(const int32_t entry)
{
    while (g_Menu->cursor.selection != entry) {
        const int32_t before = g_Menu->cursor.selection;
        MenuSetup_Press(m_Down);
        CHECK(g_Menu->cursor.selection != before);
    }
    MenuSetup_Tick(m_Shoot);
    int32_t ticks = 0;
    while (g_Menu->screen == MENU_SCREEN_MAIN && ticks < M_OPEN_TICKS) {
        MenuSetup_Tick(g_MenuNoInput);
        ticks++;
    }
    M_RunToInput(g_Menu->screen);
}
