#include "th04/program.h"

#include "th04/assets/loaders/data.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/present.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/hooks.h"
#include "th04/input.h"
#include "th04/saves.h"
#include "th04/scene.h"
#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/dialogue.h"
#include "th04/scenes/game_over.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/opening.h"
#include "th04/scenes/pause.h"
#include "th04/scenes/registration.h"
#include "th04/scenes/scores.h"
#include "th04/scenes/selection.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/verdict.h"
#include "th04/session.h"
#include "th04/settings.h"
#include "th04/version.h"
#include "th04/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/assert.h"

#include <string.h>

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
};

static ARENA m_Arena;
static PROGRAM_ASSETS m_Assets;

PROGRAM_SHARED g_Program;
const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static struct {
    uint64_t serviced_time;
    uint8_t blink_frame;
    bool initialized;
    bool session_initialized;
    bool scores_initialized;
    bool audio_initialized;
    bool arena_initialized;
    bool font_loaded;
    bool video_initialized;
    bool text_initialized;
    bool presentation_initialized;
    bool scenes_initialized;
} m_Program;

static void M_Shutdown(void)
{
    if (m_Program.scenes_initialized) {
        if (Scene_GetTop() == SCENE_SELECTION) {
            Selection_End();
        } else if (Scene_GetTop() == SCENE_SCORES) {
            Scores_End();
        } else if (Scene_GetTop() == SCENE_MUSIC) {
            MusicRoom_End();
        }
        if (Scene_GetTop() == SCENE_PAUSE) {
            Pause_End();
        } else if (Scene_GetTop() == SCENE_REGISTRATION) {
            Registration_End();
        } else if (Scene_GetTop() == SCENE_CUTSCENE) {
            Cutscene_End();
        } else if (Scene_GetTop() == SCENE_STAFF_ROLL) {
            StaffRoll_End();
        } else if (Scene_GetTop() == SCENE_VERDICT) {
            Verdict_End();
        } else if (Scene_GetTop() == SCENE_CONGRATULATIONS) {
            Congratulations_End();
        }
    }
    if (g_Program.run.game_over_started) {
        GameOver_End();
    }
    if (g_Program.run.dialogue_started) {
        Dialogue_End();
    }
    if (g_Program.run.gameplay_started) {
        Gameplay_End();
    }
    if (g_Program.run.ending_started) {
        Saves_EndProcess();
        Audio_EndProcess();
    }
    if (g_Program.run.music_process_started) {
        MusicRoom_EndProcess();
    }
    if (g_Program.run.opening_started) {
        Opening_End();
    }
    Wait_End(&g_Program.run.clock);
    if (m_Program.session_initialized
        && g_Program.run.session.program == PROGRAM_OPENING) {
        Session_EndOpening(&g_Program.run.session);
    }
    if (m_Program.presentation_initialized) {
        Present_Shutdown();
    }
    if (m_Program.text_initialized) {
        Text_ShutdownRam();
    }
    if (m_Program.video_initialized) {
        Video_Shutdown();
    }
    if (m_Program.arena_initialized) {
        DialogueAssets_Free(&m_Assets.dialogue, Arena_Allocator(&m_Arena));
        GameOverAssets_Free(&m_Assets.game_over, Arena_Allocator(&m_Arena));
        RegistrationAssets_Free(
            &m_Assets.registration, Arena_Allocator(&m_Arena));
        CutsceneAssets_Free(&m_Assets.cutscene, Arena_Allocator(&m_Arena));
        StaffRollAssets_Free(&m_Assets.staff_roll, Arena_Allocator(&m_Arena));
        VerdictAssets_Free(&m_Assets.verdict, Arena_Allocator(&m_Arena));
        CongratulationsAssets_Free(
            &m_Assets.congratulations, Arena_Allocator(&m_Arena));
    }
    if (m_Program.font_loaded) {
        Fonts_Free(&m_Assets.font);
    }
    if (m_Program.arena_initialized) {
        Arena_Free(&m_Arena);
    }
    if (m_Program.audio_initialized) {
        Audio_ShutdownDriver();
    }
    if (m_Program.scores_initialized) {
        Saves_Shutdown();
    }
    Result_Ignore(g_Program.run.result);
    memset(&g_Program, 0, sizeof(g_Program));
    memset(&m_Assets, 0, sizeof(m_Assets));
    memset(&m_Arena, 0, sizeof(m_Arena));
    memset(&m_Program, 0, sizeof(m_Program));
}

static RESULT M_Load(void)
{
    FAIL_IF(
        g_Settings.rank < 0 || g_Settings.rank > 3 || g_Settings.lives < 1
            || g_Settings.lives > 6 || g_Settings.bombs < 0
            || g_Settings.bombs > 2 || g_Settings.bgm < 0 || g_Settings.bgm > 2
            || g_Settings.sound_effects < 0 || g_Settings.sound_effects > 2,
        "Invalid TH04 settings");
    MUST(Settings_ImportOriginal(Shell_GetFiles(), Shell_GetUserFiles()));
    MUST(Data_MountArchives(Shell_GetFiles()));
    MUST(Saves_Init(Shell_GetFiles(), Shell_GetUserFiles()));
    m_Program.scores_initialized = true;
    MUST(Audio_InitDriver(
        Shell_GetFiles(), PMD_BOARD_86, false, Audio_IsInitialized()));
    m_Program.audio_initialized = true;
    Session_Init(&g_Program.run.session, &g_Settings);
    m_Program.session_initialized = true;
    Arena_Init(&m_Arena, "TH04 assets", 32 * 1024 * 1024);
    m_Program.arena_initialized = true;
    MUST(Fonts_Load(&m_Assets.font));
    m_Program.font_loaded = true;
    MUST(OpeningAssets_Load(
        Shell_GetFiles(), &m_Assets.font, &g_Program.run.session,
        Arena_Allocator(&m_Arena), &m_Assets.opening));
    MUST(SelectionAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.selection));
    MUST(ScoresAssets_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.scores));
    MUST(MusicRoomAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.music));
    MUST(GameplayAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.gameplay));
    MUST(DialogueAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.dialogue));
    MUST(PauseAssets_Load(
        &m_Assets.font, Arena_Allocator(&m_Arena), &m_Assets.pause));
    MUST(GameOverAssets_Load(
        &m_Assets.font, Arena_Allocator(&m_Arena), &m_Assets.game_over));
    MUST(RegistrationAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.registration));
    MUST(CutsceneAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.cutscene));
    MUST(StaffRollAssets_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.staff_roll));
    MUST(VerdictAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.verdict));
    MUST(CongratulationsAssets_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Arena),
        &m_Assets.congratulations));
    Video_Init(&g_HeapAllocator);
    m_Program.video_initialized = true;
    Text_InitRam();
    m_Program.text_initialized = true;
    Palette_Init();
    Palette_Show();
    MUST(Present_Init());
    m_Program.presentation_initialized = true;
    Wait_Init(&g_Program.run.clock);
    Wait_Begin(&g_Program.run.clock, 0);
    m_Program.scenes_initialized = true;
    MUST(Scene_Register(SCENE_OPENING, nullptr));
    if (!IS_OK(g_Program.run.result)) {
        const RESULT result = g_Program.run.result;
        g_Program.run.result = OK;
        return result;
    }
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

static RESULT M_Drain(const INPUT_SAMPLE *const sample, bool *const quit)
{
    g_Program.run.sample = sample;
    while (true) {
        const SCENE bottom = Scene_Get();
        const SCENE top = Scene_GetTop();
        if (IS_OK(g_Program.run.result)) {
            *quit = !Scene_Update();
        }
        if (!IS_OK(g_Program.run.result)) {
            const RESULT result = g_Program.run.result;
            g_Program.run.result = OK;
            return result;
        }
        if (*quit || (bottom == Scene_Get() && top == Scene_GetTop())) {
            return OK;
        }
    }
}

static RESULT M_Advance(const INPUT_SAMPLE *const sample, bool *const quit)
{
    MUST(M_Drain(sample, quit));
    if (*quit) {
        return OK;
    }
    FAIL_IF(
        sample->frame_microseconds < sample->origin_microseconds,
        "TH04 audio clock precedes its origin");
    const uint64_t elapsed =
        sample->frame_microseconds - sample->origin_microseconds;
    const uint64_t endpoint = elapsed * 1000;
    uint64_t deadline = Audio_GetNextServiceTime();
    while (deadline < endpoint) {
        FAIL_IF(
            deadline < m_Program.serviced_time,
            "TH04 sound deadline moved backward");
        MUST(Audio_Advance(deadline));
        m_Program.serviced_time = deadline;
        const uint64_t next = Audio_GetNextServiceTime();
        FAIL_IF(next <= deadline, "TH04 sound deadline did not advance");
        MUST(M_Drain(sample, quit));
        if (*quit) {
            return OK;
        }
        deadline = Audio_GetNextServiceTime();
    }
    MUST(Audio_Advance(endpoint));
    m_Program.serviced_time = endpoint;
    if (Wait_HostTick(&g_Program.run.clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&g_Program.run.clock);
    }
    return M_Drain(sample, quit);
}

static void M_SampleBlink(const uint64_t microseconds)
{
    // The 21.0526 MHz dot clock scans 848 by 440 dots per refresh.
    // The display starts its first refresh at time zero.
    const uint64_t frames = microseconds / 1865600000ULL * 105263ULL
        + microseconds % 1865600000ULL * 105263ULL / 1865600000ULL;
    const uint8_t phase = (frames + 1) & 127;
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
    M_SampleBlink(sample->scanout_microseconds);
    Present_Draw();
    return !quit;
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    memset(out, 0, sizeof(*out));
    out->initialized = m_Program.initialized;
    if (!m_Program.initialized) {
        return;
    }
    out->session = g_Program.run.session;
    out->input = g_Program.run.input;
    out->count1 = g_Program.run.clock.count1;
    out->count2 = g_Program.run.clock.count2;
    out->random = *g_Random;
    Gameplay_GetView(&out->gameplay);
}

const GAME_DESC g_GameDesc = {
    .id = "th04",
    .title = "東方幻想郷 ~ Lotus Land Story",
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
