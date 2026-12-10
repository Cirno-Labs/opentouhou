#include "th05/program.h"

#include "th05/assets/loaders/data.h"
#include "th05/audio.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/scene.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/version.h"
#include "th05/wait.h"

#include "core/audio/device.h"
#include "core/base/assert.h"
#include "core/host.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
    DATA_MUSIC_ARCHIVE,
};

static struct {
    bool initialized;
    bool scores_loaded;
    bool audio_initialized;
    bool video_initialized;
} m_Program;

static void M_Shutdown(void)
{
    Scene_Shutdown();
    Wait_EndProgram();
    if (m_Program.video_initialized) {
        Video_Shutdown();
    }
    if (m_Program.audio_initialized) {
        Audio_ShutdownDriver();
    }
    if (m_Program.scores_loaded) {
        HighScores_Free();
    }
    Input_Clear();
    memset(&m_Program, 0, sizeof(m_Program));
}

static RESULT M_ImportSettings(void)
{
    SETTINGS settings = *g_Settings;
    MUST(Settings_ImportOriginal(
        Host_GetFiles(), Host_GetUserFiles(), &settings));
    Settings_Set(&settings);
    return OK;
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
    MUST(Data_MountArchives(Host_GetFiles()));
    MUST(HighScores_Load());
    m_Program.scores_loaded = true;
    MUST(Audio_InitDriver(
        Host_GetFiles(), PMD_BOARD_86, false, Audio_IsInitialized()));
    m_Program.audio_initialized = true;
    Video_Init(&g_HeapAllocator);
    m_Program.video_initialized = true;
    Palette_Bind(Video_SetDac);
    Random_Init(RANDOM_RING_END_CURSOR);
    Session_Init();
    Session_Announce();
    Palette_Show();
    Wait_BeginApplication();
    MUST(Scene_Register(SCENE_OPENING, nullptr));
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

// Services the sound driver up to the sample's frame time.
static RESULT M_AdvanceAudio(const INPUT_SAMPLE *const sample)
{
    FAIL_IF(
        sample->frame_microseconds < sample->origin_microseconds,
        "TH05 audio clock precedes its origin");
    const uint64_t elapsed =
        sample->frame_microseconds - sample->origin_microseconds;
    return Audio_Advance(elapsed * 1000);
}

static bool M_Tick(const void *const input)
{
    ASSERT(m_Program.initialized);
    const INPUT_SAMPLE *const sample = input;
    Input_Store(sample);
    if (!Result_Log(M_AdvanceAudio(sample), LOG_LEVEL_ERROR)) {
        return false;
    }
    const bool running = Scene_Update();
    if (!Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR)) {
        return false;
    }
    return running;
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
