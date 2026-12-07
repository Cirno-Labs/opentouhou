#include "th01/program.h"

#include "th01/assets/loaders/data.h"
#include "th01/assets/loaders/fonts.h"
#include "th01/assets/state.h"
#include "th01/audio.h"
#include "th01/display/text.h"
#include "th01/display/video.h"
#include "th01/gameplay.h"
#include "th01/high_scores.h"
#include "th01/input.h"
#include "th01/name_entry.h"
#include "th01/scene.h"
#include "th01/scenes/ending.h"
#include "th01/scenes/title.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/version.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/vfs.h"
#include "pc98/present.h"

#include <string.h>

#define M_ASSET_CAPACITY (64 * 1024 * 1024)

static_assert(SHELL_TICK_RATE == 60);

static const char *const m_DataFiles[] = { "TOUHOU.DAT" };
static ARENA m_Arena;

static PROGRAM_ASSETS m_Assets;
const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static bool m_Initialized;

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
    TEXT_FONT font = {};
    if (IS_OK(result)) {
        result = Fonts_Load(&font);
    }
    const FONT_ROM *const rom = font.rom;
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
        Result_Log(HighScores_Load(), LOG_LEVEL_WARNING);
        result = NameEntryAssets_Load(
            vfs, rom, g_HighScores, Arena_Allocator(&m_Arena),
            &m_Assets.name_entry);
    }
    if (IS_OK(result)) {
        result = EndingAssets_Load(
            vfs, rom, Arena_Allocator(&m_Arena), &m_Assets.ending);
    }
    Fonts_Free(&font);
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
    Text_InitRam();
    Wait_BeginApplication();
    Input_ClearIntro();
    Menu_Init(&g_TitleMenu);
    Session_Init();
    const GAMEPLAY_ASSETS *const gameplay = &m_Assets.gameplay;
    MUST(Audio_InitDriver(
        Arena_Allocator(&m_Arena), gameplay->music.songs, MUSIC_SONG_COUNT,
        &gameplay->effects));
    Gameplay_Init(Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    MUST(Scene_Register(SCENE_LOGO, nullptr));
    MUST(Present_Init());
    m_Initialized = true;
    return OK;
}

static void M_Save(void)
{
    if (m_Initialized) {
        Result_Log(HighScores_FlushSaves(), LOG_LEVEL_WARNING);
    }
}

static bool M_Tick(const void *const input)
{
    INPUT_BINDING key;
    const bool key_pressed = Shell_GetKeyPress(&key);
    const bool reference_edge = Wait_HostTick();
    Input_Store(input);
    Input_LatchIntro(g_InputSample, key_pressed ? &key : nullptr);
    if (reference_edge) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
    }
    Audio_Advance();
    if (reference_edge) {
        Wait_VSync();
    }
    const bool running = Scene_Update();
    if (running) {
        const bool shown = Scene_IsOpen(SCENE_GAMEPLAY) && g_Text->visible;
        const PRESENT_SCANOUT text = shown ? Text_Scanout : nullptr;
        Present_Draw(Video_Scanout, text);
    }
    M_Save();
    return running;
}

static void M_Shutdown(void)
{
    M_Save();
    m_Initialized = false;
    Audio_ShutdownDriver();
    Present_Shutdown();
    Ending_Shutdown();
    Gameplay_Shutdown();
    Arena_Free(&m_Arena);
    Text_ShutdownRam();
    Video_Shutdown();
    NameEntry_End();
    memset(&m_Assets, 0, sizeof(m_Assets));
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
