#include "th01/program.h"

#include "th01/assets/loaders/data.h"
#include "th01/assets/state.h"
#include "th01/display/present.h"
#include "th01/gameplay.h"
#include "th01/input.h"
#include "th01/music.h"
#include "th01/scene.h"
#include "th01/scenes/ending.h"
#include "th01/settings.h"
#include "th01/version.h"
#include "th01/wait.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/text/font_registry.h"
#include "core/text/font_rom.h"
#include "core/vfs.h"

#include <string.h>

#define M_ASSET_CAPACITY (64 * 1024 * 1024)

static_assert(SHELL_TICK_RATE == 60);

static const char *const m_DataFiles[] = { "TOUHOU.DAT" };
// DOSBox-X's order, then the built-in Shinonome 16.
static const char *const m_Fonts[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

static ARENA m_Arena;

static PROGRAM_ASSETS m_Assets;
const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static PROGRAM_TICK m_Tick;
const PROGRAM_TICK *const g_Tick = &m_Tick;

static GAME_AUDIO *m_Audio;
static bool m_Initialized;

static RESULT M_OpenFont(FONT_ROM **const out)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Fonts); i++) {
        const void *data;
        size_t size;
        if (FontRegistry_FindFile(m_Fonts[i][0], &data, &size)
            && Result_Log(
                FontRom_Open(m_Fonts[i][0], m_Fonts[i][1], out),
                LOG_LEVEL_WARNING)) {
            LOG_INFO("Drawing text from %s", m_Fonts[i][0]);
            return OK;
        }
    }
    return FAIL(
        "No PC-98 font: put FONT.ROM, NEC.BMP, ANEX86.BMP or FREECG98.BMP, or "
        "shnmk16.bdf with shnm8x16r.bdf, in opentouhou/fonts/");
}

static RESULT M_ImportSettings(VFS *const files)
{
    SETTINGS settings = *g_Settings;
    MUST(Settings_ImportOriginal(files, Shell_GetUserFiles(), &settings));
    Settings_Set(&settings);
    return OK;
}

static RESULT M_LoadAssets(void)
{
    VFS *const vfs = Shell_GetFiles();
    RESULT result = OK;
    if (IS_OK(result)) {
        Result_Log(M_ImportSettings(vfs), LOG_LEVEL_WARNING);
        READER reader;
        result = Vfs_Open(vfs, "TOUHOU.DAT", VFS_STREAM, &reader);
        if (IS_OK(result)) {
            result =
                Bfnt_Load(&reader, Arena_Allocator(&m_Arena), &m_Assets.logo);
            Reader_Close(&reader);
        }
    }
    if (IS_OK(result)) {
        result = Data_MountArchive(vfs);
    }
    FONT_ROM *rom = nullptr;
    if (IS_OK(result)) {
        result = M_OpenFont(&rom);
    }
    if (IS_OK(result)) {
        result = TitleAssets_Load(
            vfs, rom, Arena_Allocator(&m_Arena), &m_Assets.title);
    }
    if (IS_OK(result)) {
        result = OptionsAssets_Load(
            rom, Arena_Allocator(&m_Arena), &m_Assets.options);
    }
    if (IS_OK(result)) {
        result = GameplayAssets_Load(
            vfs, rom, Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    }
    if (IS_OK(result)) {
        result = Score_LoadAssets(
            vfs, Shell_GetUserFiles(), rom, Arena_Allocator(&m_Arena),
            &m_Assets.scores);
    }
    if (IS_OK(result)) {
        result = EndingAssets_Load(
            vfs, rom, Arena_Allocator(&m_Arena), &m_Assets.ending);
    }
    FontRom_Free(rom);
    return result;
}

static RESULT M_Init(void)
{
    m_Initialized = false;
    Arena_Init(&m_Arena, "TH01 assets", M_ASSET_CAPACITY);
    MUST(M_LoadAssets());
    FAIL_IF(
        m_Assets.logo.width != 64 || m_Assets.logo.height != 16
            || m_Assets.logo.count != 16 || !m_Assets.logo.has_palette,
        "TOUHOU.DAT must contain sixteen 64 by 16 logo sprites");
    Video_Init(Arena_Allocator(&m_Arena));
    Wait_BeginApplication();
    memset(&m_Tick, 0, sizeof(m_Tick));
    Session_Init();
    MUST(Music_Init(
        Arena_Allocator(&m_Arena), m_Assets.gameplay.songs, GAMEPLAY_SONG_COUNT,
        &m_Assets.gameplay.effects));
    Gameplay_Init(Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    if (Audio_IsInitialized()) {
        Result_Log(
            Audio_Prepare(Arena_Allocator(&m_Arena), &m_Audio),
            LOG_LEVEL_WARNING);
        Music_BindOutput(m_Audio);
    }
    MUST(Scene_Register());
    MUST(Present_Init(Arena_Allocator(&m_Arena)));
    m_Initialized = true;
    return OK;
}

static void M_Save(void)
{
    if (m_Initialized) {
        Result_Log(Score_FlushSaves(), LOG_LEVEL_WARNING);
    }
}

static bool M_Tick(const void *const input)
{
    m_Tick.raw = input;
    INPUT_BINDING key;
    const bool key_pressed = Shell_GetKeyPress(&key);
    Input_LatchIntro(
        &m_Tick.intro_pressed, m_Tick.raw, key_pressed ? &key : nullptr);
    m_Tick.host_tick++;
    m_Tick.reference_edge = Wait_HostTick();
    if (m_Tick.reference_edge) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
    }
    Music_Update();
    if (m_Tick.reference_edge) {
        Wait_VSync();
    }
    const bool running = Scene_Update();
    if (running) {
        Present_Draw(Scene_IsOpen(SCENE_GAMEPLAY));
    }
    M_Save();
    return running;
}

static void M_Shutdown(void)
{
    M_Save();
    m_Initialized = false;
    Music_Close();
    Audio_Free(m_Audio);
    m_Audio = nullptr;
    Present_Shutdown();
    Ending_Close();
    Gameplay_Close();
    Arena_Free(&m_Arena);
    Video_Close();
    Score_Close();
    memset(&m_Assets, 0, sizeof(m_Assets));
}

void Program_ClearIntro(void)
{
    m_Tick.intro_pressed = false;
}

const GAME_DESC g_GameDesc = {
    .id = "th01",
    .title = "東方靈異伝 ~ Highly Responsive to Prayers",
    .version = GAME_VERSION,
    .logical_width = VIDEO_WIDTH,
    .logical_height = VIDEO_HEIGHT,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = 1,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
