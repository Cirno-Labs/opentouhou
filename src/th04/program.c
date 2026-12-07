#include "th04/program.h"

#include "th04/assets/loaders/data.h"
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
#include "th04/screens/congratulations.h"
#include "th04/screens/cutscene.h"
#include "th04/screens/dialogue.h"
#include "th04/screens/game_over.h"
#include "th04/screens/music_room.h"
#include "th04/screens/opening.h"
#include "th04/screens/pause.h"
#include "th04/screens/registration.h"
#include "th04/screens/scores.h"
#include "th04/screens/selection.h"
#include "th04/screens/staff_roll.h"
#include "th04/screens/verdict.h"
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

PROGRAM_SHARED g_Program;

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
        Dialogue_Free(
            &g_Program.assets.dialogue,
            Arena_Allocator(&g_Program.assets.arena));
        GameOver_Free(
            &g_Program.assets.game_over,
            Arena_Allocator(&g_Program.assets.arena));
        Registration_Free(
            &g_Program.assets.registration,
            Arena_Allocator(&g_Program.assets.arena));
        Cutscene_Free(
            &g_Program.assets.cutscene,
            Arena_Allocator(&g_Program.assets.arena));
        StaffRoll_Free(
            &g_Program.assets.staff_roll,
            Arena_Allocator(&g_Program.assets.arena));
        Verdict_Free(
            &g_Program.assets.verdict,
            Arena_Allocator(&g_Program.assets.arena));
        Congratulations_Free(
            &g_Program.assets.congratulations,
            Arena_Allocator(&g_Program.assets.arena));
    }
    if (m_Program.font_loaded) {
        Fonts_Free(&g_Program.assets.font);
    }
    if (m_Program.arena_initialized) {
        Arena_Free(&g_Program.assets.arena);
    }
    if (m_Program.audio_initialized) {
        Audio_ShutdownDriver();
    }
    if (m_Program.scores_initialized) {
        Saves_Shutdown();
    }
    Result_Ignore(g_Program.run.result);
    memset(&g_Program, 0, sizeof(g_Program));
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
    Arena_Init(&g_Program.assets.arena, "TH04 assets", 32 * 1024 * 1024);
    m_Program.arena_initialized = true;
    MUST(Fonts_Load(&g_Program.assets.font));
    m_Program.font_loaded = true;
    MUST(Opening_Load(
        Shell_GetFiles(), &g_Program.assets.font, &g_Program.run.session,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.opening));
    MUST(Selection_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.selection));
    MUST(Scores_Load(
        Shell_GetFiles(), Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.scores));
    MUST(MusicRoom_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.music));
    MUST(Gameplay_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.gameplay));
    MUST(Dialogue_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.dialogue));
    MUST(Pause_Load(
        &g_Program.assets.font, Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.pause));
    MUST(GameOver_Load(
        &g_Program.assets.font, Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.game_over));
    MUST(Registration_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.registration));
    MUST(Cutscene_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.cutscene));
    MUST(StaffRoll_Load(
        Shell_GetFiles(), Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.staff_roll));
    MUST(Verdict_Load(
        Shell_GetFiles(), &g_Program.assets.font,
        Arena_Allocator(&g_Program.assets.arena), &g_Program.assets.verdict));
    MUST(Congratulations_Load(
        Shell_GetFiles(), Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.congratulations));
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
