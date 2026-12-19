#include "tests/th09/th09_menu_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/game_time.h"
#include "th09/menu.h"
#include "th09/player.h"
#include "th09/progress.h"
#include "th09/saves.h"
#include "th09/scene.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "stg/chain.h"

#include <string.h>

#define M_SPRITE_OP 3
#define M_STOP_OP 20
// Gives each ANM of the test files the sprites of the menus' digits.
#define M_ANM_SPRITES 20
// The bullet types' scripts of etama.anm end below this.
#define M_BULLET_SCRIPT_COUNT 108

const BUTTONS_SAMPLE g_MenuNoInput;

static const TH09_DATA_FILE m_Version = { "th09_0150a.ver", "0150a" };

static char *m_Directory;

static void M_MakeDir(const char *const name)
{
    char *const dir = TestDir_Join(m_Directory, name);
    CHECK(Result_Log(File_MakeDir(dir), LOG_LEVEL_ERROR));
    Mem_Free(dir);
}

static void M_WriteImage(const char *const name)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th09Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

// Writes name with count scripts, split into a chain of ANMs as the
// builder holds ANM_BUILDER_MAX_SCRIPTS each. Each ANM has M_ANM_SPRITES
// sprites and its scripts show the first.
static void M_WriteAnm(const char *const name, const int32_t count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    for (int32_t first = 0; first < count; first += ANM_BUILDER_MAX_SCRIPTS) {
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 16, "@");
        const int32_t k = first / ANM_BUILDER_MAX_SCRIPTS;
        for (int32_t i = 0; i < M_ANM_SPRITES; i++) {
            const float x = (float)(i % 2) * 16.0f;
            AnmBuilder_AddSprite(
                anm, M_ANM_SPRITES * k + i, x, 0.0f, 16.0f, 16.0f);
        }
        const uint32_t sprite = (uint32_t)(M_ANM_SPRITES * k);
        const int32_t end = first + ANM_BUILDER_MAX_SCRIPTS;
        for (int32_t i = first; i < count && i < end; i++) {
            const int32_t s = AnmBuilder_BeginScript(anm, i);
            AnmBuilder_Instr(anm, s, M_SPRITE_OP, 0, 0, &sprite, 1);
            AnmBuilder_Instr(anm, s, M_STOP_OP, 0, 0, nullptr, 0);
            AnmBuilder_End(anm, s);
        }
    }
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Writes sprt/musiccmt.txt with MENU_SETUP_TUNE_COUNT tunes,
// bgm/th09_00.mid onwards.
static void M_WriteComments(void)
{
    char *text = Str_Dup("");
    for (int32_t i = 0; i < MENU_SETUP_TUNE_COUNT; i++) {
        char *const next = Str_Format(
            "%s@bgm/th09_%.2d.mid\nNo.%-2d Title\n\nComment %d\n", text, i, i,
            i);
        Mem_Free(text);
        text = next;
    }
    Th09Data_WriteFile(m_Directory, "sprt/musiccmt.txt", text, strlen(text));
    Mem_Free(text);
}

// Writes every world file that a match stage loads: each ANM with 4
// scripts, and each data file with no objects and a script that ends at
// once.
static void M_WriteWorlds(void)
{
    static const char *const names[] = {
        "world00", "world01", "world03",  "world04",  "world05",
        "world06", "world07", "world09",  "world10",  "world11",
        "world12", "world13", "world09m", "world11m", "world13m",
    };
    // The header, the names and songs up to 0x490, one instance that ends
    // the list and one instruction at frame -1.
    static uint8_t data[0x490 + 16 + 20];
    memset(data, 0, sizeof(data));
    const int32_t instances = 0x490;
    const int32_t script = 0x490 + 16;
    memcpy(&data[4], &instances, 4);
    memcpy(&data[8], &script, 4);
    memset(&data[instances], 0xff, 2);
    memset(&data[script], 0xff, 4);
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        char *const std = Str_Format("%s.std", names[i]);
        Th09Data_WriteFile(m_Directory, std, data, sizeof(data));
        Mem_Free(std);
        // The "m" data files share their ANM with the one before.
        if (names[i][strlen(names[i]) - 1] == 'm') {
            continue;
        }
        char *const anm = Str_Format("%s.anm", names[i]);
        M_WriteAnm(anm, 4);
        Mem_Free(anm);
    }
}

// Brings both players in and ends.
static const uint8_t m_EnterScript[] = {
    0, 0, 23, 4, 0, 0, 0, 0, 0, 0, 23, 4, 1, 0, 0, 0, 0, 0, 0, 0,
};

// Writes a dialogue file of 220 scripts that each run m_EnterScript.
static void M_WriteMsg(const char *const name)
{
    static TH09_DATA_MSG_SCRIPT scripts[220];
    for (int32_t i = 0; i < 220; i++) {
        scripts[i] = (TH09_DATA_MSG_SCRIPT) {
            .bytes = m_EnterScript,
            .size = sizeof(m_EnterScript),
            .weight = 0x100,
        };
    }
    Th09Data_WriteMsg(m_Directory, name, scripts, 220);
}

// Writes each character's files that a match loads: both ANMs, with the
// player's script and the shots' after it, and the SHT file.
static void M_WritePlayers(void)
{
    for (int32_t i = 0; i < CHARACTER_COUNT; i++) {
        char *const anm = Str_Format("pl%02d.anm", i);
        char *const variant = Str_Format("pl%02db.anm", i);
        char *const sht = Str_Format("pl%02d.sht", i);
        M_WriteAnm(anm, 8);
        M_WriteAnm(variant, 8);
        Th09Data_WriteSht(m_Directory, sht);
        char *const msg = Str_Format("pl%02d.msg", i);
        char *const match_msg = Str_Format("pl%02d_match.msg", i);
        M_WriteMsg(msg);
        M_WriteMsg(match_msg);
        Mem_Free(msg);
        Mem_Free(match_msg);
        Mem_Free(anm);
        Mem_Free(variant);
        Mem_Free(sht);
    }
}

// Writes the files of the effects and the enemies: etama.anm, each enemy
// ANM, enemy.ecl with one empty timeline, and each character's empty
// plXX.ecl.
static void M_WriteEnemies(void)
{
    M_WriteAnm("etama.anm", 0x80);
    M_WriteAnm("enemy.anm", 8);
    M_WriteAnm("enemy1.anm", 8);
    M_WriteAnm("enemy13.anm", 8);
    const int32_t ecl[4] = { 0x900, 1 << 16, 12, -1 };
    Th09Data_WriteFile(m_Directory, "enemy.ecl", ecl, sizeof(ecl));
    const int32_t character[2] = { 0x900, 0 };
    for (int32_t i = 0; i < 16; i++) {
        const char *const path = g_PlayerCharacters[i]->ecl_path;
        Th09Data_WriteFile(m_Directory, path, character, sizeof(character));
    }
}

void MenuSetup_Start(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th09Data_WriteArchive(m_Directory, &m_Version, 1);
    Th09Data_WriteMusic(m_Directory, nullptr, 0);
    M_MakeDir("title");
    M_MakeDir("replay");
    M_MakeDir("sprt");
    M_WriteImage("title/title00.png");
    M_WriteImage("title/select00.png");
    M_WriteImage("title/result00.png");
    M_WriteImage("title/replay00.png");
    M_WriteImage("title/music00.png");
    M_WriteAnm("title01.anm", MENU_SPRITE_COUNT);
    M_WriteAnm("resulttext.anm", 0x10);
    M_WriteAnm("text.anm", 0x10);
    M_WriteAnm("front.anm", 0x58);
    M_WriteAnm("etama.anm", M_BULLET_SCRIPT_COUNT);
    M_WriteComments();
    M_WriteWorlds();
    M_WritePlayers();
    M_WriteEnemies();
    CHECK(Result_Log(Th09Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Progress_Reset();
    FakeHost_Reset();
    Settings_Reset();
    Sound_Reset();
    Saves_Load();
    Progress_Load();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(
        Anm_Load(ANM_SLOT_TEXT, "text.anm", 0x700), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
}

void MenuSetup_WriteFile(
    const char *const name, const void *const data, const size_t size)
{
    Th09Data_WriteFile(m_Directory, name, data, size);
}

void MenuSetup_WriteMsg(
    const char *const name, const TH09_DATA_MSG_SCRIPT *const scripts,
    const int32_t count)
{
    Th09Data_WriteMsg(m_Directory, name, scripts, count);
}

void MenuSetup_Remount(void)
{
    Th09Data_Unmount();
    CHECK(Result_Log(Th09Data_Mount(m_Directory), LOG_LEVEL_ERROR));
}

void MenuSetup_Stop(void)
{
    Chain_Shutdown();
    Ascii_Reset();
    Anm_Shutdown();
    Saves_Free();
    GfxRecorder_Stop();
    Th09Data_Unmount();
    Mem_Free(m_Directory);
}

void MenuSetup_Tick2(const BUTTONS_SAMPLE p1, const BUTTONS_SAMPLE p2)
{
    const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT] = { p1, p2 };
    Sound_Reset();
    Buttons_Latch(input);
    SceneStrategy_BeginCalc();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    Chain_RunCalc();
    Saves_ScanReplays();
}

void MenuSetup_Tick(const BUTTONS_SAMPLE input)
{
    MenuSetup_Tick2(input, g_MenuNoInput);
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

void MenuSetup_PressOn(const SIDE_ID side, const BUTTONS_SAMPLE input)
{
    if (side == SIDE_P2) {
        MenuSetup_Tick2(g_MenuNoInput, input);
    } else {
        MenuSetup_Tick(input);
    }
    MenuSetup_Tick(g_MenuNoInput);
}
