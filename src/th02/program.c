#include "th02/program.h"

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/font_assets.h"
#include "th02/assets/loaders/gameplay.h"
#include "th02/assets/state.h"
#include "th02/assets/translator/apply.h"
#include "th02/audio.h"
#include "th02/bomb.h"
#include "th02/boss.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/effect_pool.h"
#include "th02/gameplay.h"
#include "th02/high_scores.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/item_pool.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/scenes/title.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/stage.h"
#include "th02/strings.h"
#include "th02/version.h"
#include "th02/wait.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "pc98/pmd.h"
#include "pc98/pmd/data.h"
#include "pc98/present.h"
#include "pc98/translator/image.h"
#include "pc98/zun/logo1.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>
#include <time.h>

typedef struct {
    PMD *pmd;
    PMD_OUTPUT *output;
} PROGRAM_AUDIO;

typedef struct {
    TEXT_GLYPH saved_gaiji[256];
    bool font_saved;
} PROGRAM_DISPLAY;

typedef struct {
    PROGRAM_AUDIO audio;
    PROGRAM_DISPLAY display;
    PROGRAM_KIND program;
    bool failed;
    bool initialized;
    bool live_clock_enabled;
    INPUT_TIME_SAMPLE live_clocks[3];
    uint64_t host_origin;
} PROGRAM;

static const char *const m_DataFiles[] = { DATA_ARCHIVE, "TOUHOU.DAT" };

static PROGRAM m_Program;
static ARENA m_Arena;
// Holds the MMD songs on the heap, outside the snapshotted arena.
static MIDI_ASSETS m_MidiAssets;
static MIDI_SETTINGS m_MidiSettings;
static PROGRAM_ASSETS m_Assets;
static TRANSLATION *m_Translation;

const PROGRAM_KIND *const g_ProgramKind = &m_Program.program;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static RESULT M_LoadSceneAssets(VFS *const files)
{
    const ALLOCATOR *const allocator = Arena_Allocator(&m_Arena);
    const TEXT_FONT *const font = &m_Assets.font;
    MUST(Logo1_Load(files, allocator, &m_Assets.logo));
    MUST(TitleAssets_Load(files, allocator, &m_Assets.title));
    MUST(OptionsAssets_Load(font, allocator, &m_Assets.options));
    MUST(MusicRoomAssets_Load(files, font, allocator, &m_Assets.music_room));
    MUST(SelectAssets_Load(files, font, allocator, &m_Assets.select));
    MUST(HighScoresAssets_Load(files, font, allocator, &m_Assets.scores));
    return EndingAssets_Load(files, font, allocator, &m_Assets.ending);
}

static RESULT M_LoadAssets(VFS *const files)
{
    const TEXT_FONT *const font = &m_Assets.font;
    MUST(M_LoadSceneAssets(files));
    MUST(Data_LoadDemos(files, m_Assets.demos));
    MUST(GameplayAssets_Load(
        files, font, Arena_Allocator(&m_Arena), &m_Assets.gameplay));
    return Data_LoadMusic(files, Arena_Allocator(&m_Arena), &m_Assets.music);
}

static void M_PrepareInput(void *const input)
{
    if (!m_Program.live_clock_enabled) {
        return;
    }
    INPUT_SAMPLE *const raw = input;
    if (raw->clock_count == 0) {
        m_Program.live_clocks[0] = (INPUT_TIME_SAMPLE) {
            .key = INPUT_TIME_FRAME,
            .microseconds = Host_GetWallClock() * 1000,
        };
        m_Program.live_clocks[1] = (INPUT_TIME_SAMPLE) {
            .key = INPUT_TIME_ORIGIN,
            .microseconds = m_Program.host_origin,
        };
        m_Program.live_clocks[2] = (INPUT_TIME_SAMPLE) {
            .key = INPUT_TIME_SCANOUT_KEY,
            .microseconds = m_Program.live_clocks[0].microseconds,
        };
        raw->clocks = m_Program.live_clocks;
        raw->clock_count = ARRAY_SIZE(m_Program.live_clocks);
    }
    if (raw->date == 0) {
        raw->date = 19000101;
        const time_t now = (time_t)Host_GetDate();
        const struct tm *const local = localtime(&now);
        if (local != nullptr) {
            raw->date = (uint32_t)(local->tm_year + 1900) * 10000
                + (uint32_t)(local->tm_mon + 1) * 100
                + (uint32_t)local->tm_mday;
        }
    }
}

static RESULT M_ImportSettings(VFS *const files)
{
    SETTINGS settings = *g_Settings;
    MUST(Settings_ImportOriginal(files, Host_GetUserFiles(), &settings));
    Settings_Set(&settings);
    return OK;
}

static PROGRAM_KIND M_Kind(const SCENE scene)
{
    switch (scene) {
    case SCENE_GAMEPLAY:
    case SCENE_PAUSE:
    case SCENE_BONUS:
    case SCENE_GAME_OVER:
        return PROGRAM_MAIN;
    case SCENE_ENDING:
        return PROGRAM_ENDING;
    case SCENE_NAME_ENTRY:
        return m_Program.program;
    default:
        return PROGRAM_OPENING;
    }
}

static void M_Enter(const SCENE from)
{
    const PROGRAM_KIND program = M_Kind(g_SceneStack->scenes[0]);
    if (from == SCENE_NONE || from == SCENE_LOGO || program != M_Kind(from)) {
        Wait_BeginProgram();
    }
    m_Program.program = program;
}

static bool M_LabelFallback(const uint32_t code_point, TEXT_GLYPH *const glyph)
{
    const TEXT_FONT *const font = &m_Assets.font;
    return Result_Ignore(FontAssets_LoadTramGlyph(font, code_point, glyph));
}

static RESULT M_Init(void)
{
    m_Program.display.font_saved = false;
    m_Program.initialized = false;
    m_Program.program = PROGRAM_OPENING;
    m_Program.failed = false;
    m_Program.audio.pmd = nullptr;
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    m_Program.audio.output = nullptr;
    Audio_InitEffects(nullptr);
    Wait_BeginApplication();
    Arena_Create(&m_Arena, "TH02 assets", 32 * 1024 * 1024);
    MUST(Translation_Load(
        Host_GetFiles(), TRANSLATION_PATH, &g_HeapAllocator, &m_Translation));
    Strings_Load(m_Translation);
    TranslatorImage_Use(Host_GetFiles(), TRANSLATION_PATH);
    VFS *const files = Host_GetFiles();
    MUST(Data_MountArchive(files));
    Result_Log(M_ImportSettings(files), LOG_LEVEL_WARNING);
    MUST(FontAssets_Load(&m_Assets.font));
    Text_SetFallback(M_LabelFallback);
    MUST(M_LoadAssets(files));
    MUST(Translator_Apply(m_Translation, Arena_Allocator(&m_Arena), &m_Assets));
    Translation_WarnUnused(m_Translation);
    TEXT_GLYPH bomb_glyph;
    MUST(FontAssets_LoadTramGlyph(&m_Assets.font, 'V', &bomb_glyph));
    Gameplay_Init(&bomb_glyph);
    PMD_EFFECTS *effect_bank;
    MUST(Data_LoadEffects(files, Arena_Allocator(&m_Arena), &effect_bank));
    MUST(Pmd_Create(
        effect_bank, PMD_BOARD_86, 0, Arena_Allocator(&m_Arena),
        &m_Program.audio.pmd));
    m_Program.host_origin = Host_GetWallClock() * 1000;
    Audio_InitEffects(m_Program.audio.pmd);
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Open(Arena_Allocator(&m_Arena), &m_Program.audio.output),
            LOG_LEVEL_WARNING);
    }
    const bool midi = Result_Log(
        Data_LoadMidi(files, &g_HeapAllocator, &m_MidiAssets),
        LOG_LEVEL_WARNING);
    Audio_InitMidi(midi ? &m_MidiAssets : nullptr, &m_MidiSettings, files);
    Audio_InitMusic(
        m_Program.audio.pmd, m_Program.audio.output, &m_Assets.music,
        (SETTINGS_MUSIC)g_Settings->music);
    memcpy(
        m_Program.display.saved_gaiji, g_TextGaiji,
        sizeof(m_Program.display.saved_gaiji));
    m_Program.display.font_saved = true;
    Video_Init(Arena_Allocator(&m_Arena));
    Text_InitRam();
    Text_InitConsole(TEXT_CONSOLE_DEFAULT_ATTRIBUTE);
    Draw_ClipReset();
    Palette_Bind(Video_SetDac);
    Random_Init(RANDOM_RING_END_ZERO);
    Menu_SetStrategy(&g_TitleMenu);

    Session_Init();
    Session_SetReduceEffects(g_Settings->reduce_effects);
    MUST(Scene_Register(SCENE_LOGO, M_Enter));
    MUST(Present_Init());
    m_Program.initialized = true;
    return OK;
}

// Logs an audio failure and fails the program.
static bool M_CheckAudio(const RESULT result)
{
    const bool success = Result_Log(result, LOG_LEVEL_ERROR);
    m_Program.failed |= !success;
    return success;
}

static bool M_Update(const void *const input)
{
    const INPUT_SAMPLE *const raw = input;
    const bool edge = Wait_HostTick();
    if (edge) {
        Text_AdvanceBlink();
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
        Wait_VSync();
    }
    for (size_t i = 0; i < raw->clock_count; i++) {
        if (raw->clocks[i].key == INPUT_TIME_SCANOUT_KEY) {
            Text_SampleClock(raw->clocks[i].microseconds);
            break;
        }
    }
    Input_Store(raw);
    const bool running = Scene_Update();
    if (running) {
        Text_SetVisible(!Scene_IsOpen(SCENE_LOGO));
    }
    // A quitting tick ends its audio too, to report what its calls hit.
    if (!M_CheckAudio(Audio_End()) || !running) {
        return false;
    }
    const PRESENT_SCANOUT text = g_Text->visible ? Text_Scanout : nullptr;
    Present_Draw(Video_Scanout, text);
    return true;
}

static bool M_FinishTick(void)
{
    if (!m_Program.initialized) {
        return true;
    }
    const bool success = Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR);
    m_Program.failed |= !success;
    return success;
}

static bool M_Tick(const void *const input)
{
    if (m_Program.failed) {
        return false;
    }
    INPUT_SAMPLE raw = *(const INPUT_SAMPLE *)input;
    M_PrepareInput(&raw);
    const bool running = M_CheckAudio(Audio_Begin(raw.clocks, raw.clock_count))
        && M_Update(&raw);
    const bool success = M_FinishTick();
    return running && success;
}

static void M_Shutdown(void)
{
    M_FinishTick();
    Scene_Shutdown();
    m_Program.initialized = false;
    if (m_Program.display.font_saved) {
        Text_SetGaiji(m_Program.display.saved_gaiji);
        m_Program.display.font_saved = false;
    }
    Present_Shutdown();
    Text_SetFallback(nullptr);
    FontAssets_Free(&m_Assets.font);
    Audio_InitMusic(nullptr, nullptr, nullptr, SETTINGS_MUSIC_OFF);
    Audio_InitMidi(nullptr, nullptr, nullptr);
    Data_FreeMidi(&m_MidiAssets);
    PmdOutput_Close(m_Program.audio.output);
    m_Program.audio.output = nullptr;
    if (m_Program.audio.pmd != nullptr) {
        Pmd_Stop(m_Program.audio.pmd);
    }
    Audio_InitEffects(nullptr);
    m_Program.audio.pmd = nullptr;
    Arena_Free(&m_Arena);
    Gameplay_End();
    Text_ShutdownRam();
    Video_Shutdown();
    memset(&m_Assets, 0, sizeof(m_Assets));
    Strings_Free();
    TranslatorImage_Use(nullptr, nullptr);
    Translation_Free(m_Translation);
    m_Translation = nullptr;
}

void Program_EnableLiveClock(void)
{
    m_Program.live_clock_enabled = true;
}

bool Program_Failed(void)
{
    return m_Program.failed;
}

static void M_LoadSettings(const INI *const ini)
{
    Settings_Load(ini);
    MidiSynth_LoadSettings(ini, &m_MidiSettings);
}

const GAME_DESC g_GameDesc = {
    .id = "th02",
    .title = "東方封魔録 ~ the Story of Eastern Wonderland",
    .version = GAME_VERSION,
    .logical_width = VIDEO_WIDTH,
    .logical_height = VIDEO_HEIGHT,
    .input_schema = &g_InputSchema,
    .load_settings = M_LoadSettings,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
