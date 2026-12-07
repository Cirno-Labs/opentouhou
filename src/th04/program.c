#include "th04/program.h"

#include "th04/assets/loaders/data.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/high_scores.h"
#include "th04/hooks.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/dialogue.h"
#include "th04/scenes/ending.h"
#include "th04/scenes/game_over.h"
#include "th04/scenes/high_scores.h"
#include "th04/scenes/main_menu.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/name_entry.h"
#include "th04/scenes/opening.h"
#include "th04/scenes/pause.h"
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
#include "pc98/present.h"
#include "pc98/zun/palette.h"

#include <string.h>

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
};

static ARENA m_Arena;
static PROGRAM_ASSETS m_Assets;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static struct {
    uint64_t serviced_time;
    uint8_t blink_frame;
    bool initialized;
    bool session_initialized;
    bool scores_loaded;
    bool audio_initialized;
    bool arena_initialized;
    bool font_loaded;
    bool video_initialized;
    bool text_initialized;
    bool presentation_initialized;
} m_Program;

static void M_Shutdown(void)
{
    // Each End does nothing when its screen is not open.
    Selection_End();
    Scores_End();
    MusicRoom_End();
    Pause_End();
    NameEntry_End();
    Cutscene_End();
    StaffRoll_End();
    Verdict_End();
    Congratulations_End();
    GameOver_End();
    Dialogue_End();
    Gameplay_End();
    Ending_End();
    MusicRoom_EndProcess();
    Opening_End();
    Wait_EndProgram();
    if (m_Program.session_initialized
        && g_Session->program == PROGRAM_OPENING) {
        Session_EndOpening();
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
        NameEntryAssets_Free(&m_Assets.name_entry, Arena_Allocator(&m_Arena));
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
    if (m_Program.scores_loaded) {
        HighScores_Unload();
    }
    Input_Clear();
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
    MUST(HighScores_Load());
    m_Program.scores_loaded = true;
    MUST(Audio_InitDriver(
        Shell_GetFiles(), PMD_BOARD_86, false, Audio_IsInitialized()));
    m_Program.audio_initialized = true;
    Session_Init(&g_Settings);
    Session_Announce();
    m_Program.session_initialized = true;
    Arena_Init(&m_Arena, "TH04 assets", 32 * 1024 * 1024);
    m_Program.arena_initialized = true;
    MUST(Fonts_Load(&m_Assets.font));
    m_Program.font_loaded = true;
    MUST(OpeningAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.opening));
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
    MUST(NameEntryAssets_Load(
        Shell_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.name_entry));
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
    Palette_Init(Video_SetDac);
    Menu_Init(&g_MainMenu);
    Random_Init(RANDOM_RING_END_CURSOR);
    Palette_Show();
    MUST(Present_Init());
    m_Program.presentation_initialized = true;
    Wait_BeginApplication();
    Wait_BeginProgram();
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

static RESULT M_Advance(const INPUT_SAMPLE *const sample, bool *const quit)
{
    Input_Store(sample);
    M_Drain(quit);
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
        M_Drain(quit);
        if (*quit) {
            return OK;
        }
        deadline = Audio_GetNextServiceTime();
    }
    MUST(Audio_Advance(endpoint));
    m_Program.serviced_time = endpoint;
    if (Wait_HostTick()) {
        Hooks_CallOnVSync();
        Wait_VSync();
    }
    M_Drain(quit);
    return OK;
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
    if (!Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR)) {
        return false;
    }
    M_SampleBlink(sample->scanout_microseconds);
    const PRESENT_SCANOUT text = g_Text->visible ? Text_Scanout : nullptr;
    Present_Draw(Video_Scanout, text);
    return !quit;
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    memset(out, 0, sizeof(*out));
    out->initialized = m_Program.initialized;
    if (!m_Program.initialized) {
        return;
    }
    out->session = *g_Session;
    out->input = *g_Input;
    out->count1 = Wait_Frames();
    out->count2 = Wait_Count2();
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
