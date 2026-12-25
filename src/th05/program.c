#include "th05/program.h"

#include "th05/assets/loaders/data.h"
#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/state.h"
#include "th05/assets/translator/apply.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/main_menu.h"
#include "th05/scene.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/strings.h"
#include "th05/version.h"
#include "th05/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/text/translation.h"
#include "pc98/present.h"
#include "pc98/translator/image.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
    DATA_MUSIC_ARCHIVE,
};

static ARENA m_Arena;
static PROGRAM_ASSETS m_Assets;
static TRANSLATION *m_Translation;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static struct {
    uint64_t serviced_time;
    PROGRAM_KIND program;
    uint8_t blink_frame;
    bool initialized;
    bool scores_loaded;
    bool audio_initialized;
    bool arena_initialized;
    bool font_loaded;
    bool video_initialized;
    bool text_initialized;
    bool presentation_initialized;
} m_Program;

const PROGRAM_KIND *const g_ProgramKind = &m_Program.program;

static void M_Shutdown(void)
{
    Scene_Shutdown();
    // MAINE's processes outlive its scenes.
    if (m_Program.program == PROGRAM_ENDING) {
        HighScores_EndProcess();
        Audio_EndProcess();
    }
    Wait_EndProgram();
    if (m_Program.presentation_initialized) {
        Present_Shutdown();
    }
    if (m_Program.text_initialized) {
        Text_ShutdownRam();
    }
    if (m_Program.video_initialized) {
        Video_Shutdown();
    }
    if (m_Program.font_loaded) {
        FontAssets_Free(&m_Assets.font);
    }
    if (m_Program.arena_initialized) {
        Arena_Free(&m_Arena);
    }
    if (m_Program.audio_initialized) {
        Audio_ShutdownDriver();
    }
    if (m_Program.scores_loaded) {
        HighScores_Free();
    }
    Input_Clear();
    memset(&m_Assets, 0, sizeof(m_Assets));
    memset(&m_Arena, 0, sizeof(m_Arena));
    memset(&m_Program, 0, sizeof(m_Program));
    Strings_Free();
    TranslatorImage_Use(nullptr, nullptr);
    Translation_Free(m_Translation);
    m_Translation = nullptr;
}

static RESULT M_ImportSettings(void)
{
    SETTINGS settings = *g_Settings;
    MUST(Settings_ImportOriginal(
        Host_GetFiles(), Host_GetUserFiles(), &settings));
    Settings_Set(&settings);
    return OK;
}

// Names the program that runs scene: OP for the opening, MAIN for gameplay
// and MAINE for the scenes after it.
static PROGRAM_KIND M_Kind(const SCENE scene)
{
    switch (scene) {
    case SCENE_OPENING:
        return PROGRAM_OPENING;
    case SCENE_GAMEPLAY:
        return PROGRAM_MAIN;
    default:
        return PROGRAM_ENDING;
    }
}

// Enters the program that runs the bottom scene, restarting the clock
// when the program changes.
static void M_Enter(const SCENE from)
{
    const PROGRAM_KIND program = M_Kind(g_SceneStack->scenes[0]);
    if (from == SCENE_NONE || program != m_Program.program) {
        Wait_BeginProgram();
    }
    m_Program.program = program;
}

static RESULT M_Load(void)
{
    const SETTINGS *const settings = g_Settings;
    FAIL_IF(
        settings->rank < 0 || settings->rank > 3 || settings->lives < 1
            || settings->lives > 6 || settings->bombs < 0 || settings->bombs > 3
            || settings->bgm < 0 || settings->bgm > 2
            || settings->sound_effects < 0 || settings->sound_effects > 2,
        "Invalid TH05 settings");
    MUST(M_ImportSettings());
    MUST(Translation_Load(
        Host_GetFiles(), TRANSLATION_PATH, &g_HeapAllocator, &m_Translation));
    Strings_Load(m_Translation);
    TranslatorImage_Use(m_Translation, Host_GetFiles());
    MUST(Data_MountArchives(Host_GetFiles()));
    MUST(HighScores_Load());
    m_Program.scores_loaded = true;
    MUST(Audio_InitDriver(
        Host_GetFiles(), PMD_BOARD_86, false, Audio_IsInitialized()));
    m_Program.audio_initialized = true;
    Session_Init();
    Session_Announce();
    Arena_Create(&m_Arena, "TH05 assets", 48 * 1024 * 1024);
    m_Program.arena_initialized = true;
    MUST(FontAssets_Load(&m_Assets.font));
    m_Program.font_loaded = true;
    MUST(OpeningAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.opening));
    MUST(SelectAssets_Load(
        Host_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.selection));
    MUST(MusicRoomAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.music));
    MUST(HighScoresAssets_Load(
        Host_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.scores));
    MUST(GameplayAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.gameplay));
    MUST(DialogueAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.dialogue));
    MUST(PauseAssets_Load(
        &m_Assets.font, Arena_Allocator(&m_Arena), &m_Assets.pause));
    MUST(GameOverAssets_Load(
        &m_Assets.font, Arena_Allocator(&m_Arena), &m_Assets.game_over));
    MUST(NameEntryAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.name_entry));
    MUST(CutsceneAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.cutscene));
    MUST(AllCastAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.all_cast));
    MUST(VerdictAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.verdict));
    MUST(StaffRollAssets_Load(
        Host_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.staff_roll));
    MUST(Translator_Apply(m_Translation, Arena_Allocator(&m_Arena), &m_Assets));
    Translation_WarnUnused(m_Translation);
    Video_Init(&g_HeapAllocator);
    m_Program.video_initialized = true;
    Text_InitRam();
    m_Program.text_initialized = true;
    Palette_Bind(Video_SetDac);
    Menu_SetStrategy(&g_MainMenu);
    Random_Init(RANDOM_RING_END_CURSOR);
    Palette_Show();
    MUST(Present_Init());
    m_Program.presentation_initialized = true;
    Wait_BeginApplication();
    MUST(Scene_Register(SCENE_OPENING, M_Enter));
    m_Program.initialized = true;
    return OK;
}

static RESULT M_Init(void)
{
    ASSERT(!m_Program.initialized);
    const RESULT result = M_Load();
    if (!IS_OK(result)) {
        M_Shutdown();
    }
    return result;
}

// Returns whether the bottom or the top scene changed since before.
static bool M_Moved(const SCENE_STACK *const before)
{
    const SCENE_STACK *const now = g_SceneStack;
    if (now->depth == 0 || before->depth == 0) {
        return now->depth != before->depth;
    }
    return now->scenes[0] != before->scenes[0]
        || now->scenes[now->depth - 1] != before->scenes[before->depth - 1];
}

static void M_Drain(bool *const quit)
{
    while (true) {
        const SCENE_STACK before = *g_SceneStack;
        *quit = !Scene_Update();
        if (*quit || !M_Moved(&before)) {
            return;
        }
    }
}

// Runs the scenes at each sound deadline up to the sample's frame time,
// then counts the VSync that the frame brings.
static RESULT M_Advance(const INPUT_SAMPLE *const sample, bool *const quit)
{
    Input_Store(sample);
    M_Drain(quit);
    if (*quit) {
        return OK;
    }
    FAIL_IF(
        sample->frame_microseconds < sample->origin_microseconds,
        "TH05 audio clock precedes its origin");
    const uint64_t elapsed =
        sample->frame_microseconds - sample->origin_microseconds;
    const uint64_t endpoint = elapsed * 1000;
    uint64_t deadline = Audio_GetNextServiceTime();
    while (deadline < endpoint) {
        FAIL_IF(
            deadline < m_Program.serviced_time,
            "TH05 sound deadline moved backward");
        MUST(Audio_Advance(deadline));
        m_Program.serviced_time = deadline;
        const uint64_t next = Audio_GetNextServiceTime();
        FAIL_IF(next <= deadline, "TH05 sound deadline did not advance");
        M_Drain(quit);
        if (*quit) {
            return OK;
        }
        deadline = Audio_GetNextServiceTime();
    }
    MUST(Audio_Advance(endpoint));
    m_Program.serviced_time = endpoint;
    if (Wait_HostTick()) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
        Wait_VSync();
    }
    M_Drain(quit);
    return OK;
}

static void M_SampleBlink(const uint64_t microseconds)
{
    // The 21.0526 MHz dot clock scans 848 by 440 dots per refresh. The text
    // GDC counts blink refreshes from power-on and no code resets the count,
    // so its lead on time zero, PMD's start, is boot timing: the 343 DEMO
    // PLAY edges of demo_normal_cycle put it at 47702 to 47757 microseconds.
    const uint64_t time = microseconds + 47730;
    const uint64_t frames = time / 1865600000ULL * 105263ULL
        + time % 1865600000ULL * 105263ULL / 1865600000ULL;
    const uint8_t phase = frames & 127;
    while (m_Program.blink_frame != phase) {
        Text_AdvanceBlink();
        m_Program.blink_frame = (m_Program.blink_frame + 1) & 127;
    }
}

static bool M_Tick(const void *const input)
{
    ASSERT(m_Program.initialized);
    const INPUT_SAMPLE *const sample = input;
    bool quit = false;
    if (!Result_Log(M_Advance(sample, &quit), LOG_LEVEL_ERROR)) {
        return false;
    }
    if (!Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR)) {
        return false;
    }
    M_SampleBlink(sample->scanout_microseconds);
    const PRESENT_SCANOUT text = g_Text->visible ? Text_Scanout : nullptr;
    Present_Draw(Video_Scanout, text);
    return !quit;
}

const GAME_DESC g_GameDesc = {
    .id = "th05",
    .title = "東方怪綺談 ~ Mystic Square",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
