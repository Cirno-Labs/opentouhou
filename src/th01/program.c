#include "th01/program.h"

#include "th01/assets.h"
#include "th01/game_manager.h"
#include "th01/input.h"
#include "th01/music.h"
#include "th01/present.h"
#include "th01/settings.h"
#include "th01/version.h"
#include "th01/vsync_irq.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/text/font_registry.h"
#include "core/text/font_rom.h"
#include "core/vfs.h"
#include "pc98/vsync.h"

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
static PROGRAM_TICK m_Tick;
static GAME_AUDIO *m_Audio;
static VSYNC_CLOCK m_Frame;
static bool m_Initialized;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;
const PROGRAM_TICK *const g_Tick = &m_Tick;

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

static RESULT M_LoadAssets(void)
{
    VFS *const vfs = Shell_GetFiles();
    RESULT result = OK;
    if (IS_OK(result)) {
        Result_Log(
            Settings_ImportOriginal(vfs, Shell_GetUserFiles(), &g_Settings),
            LOG_LEVEL_WARNING);
        READER reader;
        result = Vfs_Open(vfs, "TOUHOU.DAT", VFS_STREAM, &reader);
        if (IS_OK(result)) {
            result =
                Bfnt_Load(&reader, Arena_Allocator(&m_Arena), &m_Assets.logo);
            Reader_Close(&reader);
        }
    }
    if (IS_OK(result)) {
        result = Title_MountArchive(vfs);
    }
    FONT_ROM *rom = nullptr;
    if (IS_OK(result)) {
        result = M_OpenFont(&rom);
    }
    if (IS_OK(result)) {
        result = Title_LoadAssets(
            vfs, rom, Arena_Allocator(&m_Arena), &m_Assets.title);
    }
    if (IS_OK(result)) {
        result = Options_LoadAssets(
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
        result = Ending_LoadAssets(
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
    memset(&m_Frame, 0, sizeof(m_Frame));
    memset(&m_Tick, 0, sizeof(m_Tick));
    Session_Init();
    MUST(Music_Init(
        Arena_Allocator(&m_Arena), m_Assets.gameplay.songs, GAMEPLAY_SONG_COUNT,
        &m_Assets.gameplay.effects));
    GameManager_Init(Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    if (Audio_IsInitialized()) {
        Result_Log(
            GameAudio_Prepare(Arena_Allocator(&m_Arena), &m_Audio),
            LOG_LEVEL_WARNING);
        Music_BindOutput(m_Audio);
    }
    MUST(Scene_Init(&g_SceneFlow));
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
    GameInput_LatchIntro(
        &m_Tick.intro_pressed, m_Tick.raw, key_pressed ? &key : nullptr);
    m_Tick.host_tick++;
    m_Tick.reference_edge = VSync_Advance(&m_Frame);
    if (m_Tick.reference_edge) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
    }
    Music_Update();
    if (m_Tick.reference_edge) {
        VSyncIrq_Edge();
    }
    const bool running = Scene_Update();
    if (running) {
        Present_Frame(Scene_Get() == SCENE_GAMEPLAY);
    }
    M_Save();
    return running;
}

static void M_Shutdown(void)
{
    M_Save();
    m_Initialized = false;
    Music_Close();
    GameAudio_Free(m_Audio);
    m_Audio = nullptr;
    Present_Close();
    Ending_Close();
    GameManager_Close();
    Arena_Free(&m_Arena);
    memset(&g_Video, 0, sizeof(g_Video));
    Score_Close();
    memset(&m_Assets, 0, sizeof(m_Assets));
}

void Program_ClearIntro(void)
{
    m_Tick.intro_pressed = false;
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    const SCENE bottom = Scene_Get();
    const SCENE top = Scene_GetTop();
    out->scene = top;
    switch (bottom) {
    case SCENE_LOGO:
        out->program = 1;
        break;
    case SCENE_TITLE:
        out->program = 2;
        break;
    case SCENE_GAMEPLAY:
        out->program = 3;
        break;
    default:
        out->program = 4;
        break;
    }
    out->playing = bottom == SCENE_GAMEPLAY && top != SCENE_SCORE_ENTRY;
}

const GAME_DESC g_GameDesc = {
    .id = "th01",
    .title = "東方靈異伝 ~ Highly Responsive to Prayers",
    .version = GAME_VERSION,
    .logical_width = VIDEO_WIDTH,
    .logical_height = VIDEO_HEIGHT,
    .input_schema = &g_InputSchema,
    .settings_schema = &g_SettingsSchema,
    .settings = &g_Settings,
    .data_files = m_DataFiles,
    .data_file_count = 1,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
