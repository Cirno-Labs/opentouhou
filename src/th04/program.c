#include "th04/program.h"

#include "th04/assets/data.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/present.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/hooks.h"
#include "th04/input.h"
#include "th04/saves.h"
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

typedef enum {
    SCENE_OPENING,
    SCENE_SELECTION,
    SCENE_SCORES,
    SCENE_MUSIC,
    SCENE_GAMEPLAY,
    SCENE_PAUSE,
    SCENE_DIALOGUE,
    SCENE_GAME_OVER,
    SCENE_MAIN_END_FADE,
    SCENE_REGISTRATION_DELAY,
    SCENE_REGISTRATION,
    SCENE_CUTSCENE,
    SCENE_STAFF_ROLL,
    SCENE_VERDICT,
    SCENE_CONGRATULATIONS,
} PROGRAM_SCENE;

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
};

static const char *const m_Screens[] = {
    [OPENING_NONE] = "opening",          [OPENING_GAME] = "character selection",
    [OPENING_EXTRA] = "Extra selection", [OPENING_SCORES] = "high scores",
    [OPENING_MUSIC] = "music room",      [OPENING_DEMO] = "attract demo",
};

static struct {
    SESSION session;
    WAIT_CLOCK clock;
    INPUT_FRAME input;
    TEXT_FONT font;
    ARENA arena;
    OPENING_ASSETS opening;
    SELECTION_ASSETS selection;
    SCORES_ASSETS scores;
    MUSIC_ROOM_ASSETS music;
    GAMEPLAY_ASSETS gameplay;
    PAUSE_ASSETS pause;
    DIALOGUE_ASSETS dialogue;
    GAME_OVER_ASSETS game_over;
    REGISTRATION_ASSETS registration;
    CUTSCENE_ASSETS cutscene;
    STAFF_ROLL_ASSETS staff_roll;
    VERDICT_ASSETS verdict;
    CONGRATULATIONS_ASSETS congratulations;
    RUN_STATISTICS statistics;
    PALETTE_FADE main_fade;
    WAIT registration_wait;
    PROGRAM_SCENE scene;
    uint64_t host_ticks;
    uint64_t serviced_time;
    bool initialized;
    bool session_initialized;
    bool scores_initialized;
    bool audio_initialized;
    bool arena_initialized;
    bool font_loaded;
    bool video_initialized;
    bool text_initialized;
    bool presentation_initialized;
    bool opening_started;
    bool music_process_started;
    bool gameplay_started;
    bool dialogue_started;
    bool ending_started;
} m_Program;

static void M_Shutdown(void)
{
    if (m_Program.scene == SCENE_SELECTION) {
        Selection_End();
    } else if (m_Program.scene == SCENE_SCORES) {
        Scores_End();
    } else if (m_Program.scene == SCENE_MUSIC) {
        MusicRoom_End();
    }
    if (m_Program.scene == SCENE_PAUSE) {
        Pause_End();
    } else if (m_Program.scene == SCENE_GAME_OVER) {
        GameOver_End();
    } else if (m_Program.scene == SCENE_REGISTRATION) {
        Registration_End();
    } else if (m_Program.scene == SCENE_CUTSCENE) {
        Cutscene_End();
    } else if (m_Program.scene == SCENE_STAFF_ROLL) {
        StaffRoll_End();
    } else if (m_Program.scene == SCENE_VERDICT) {
        Verdict_End();
    } else if (m_Program.scene == SCENE_CONGRATULATIONS) {
        Congratulations_End();
    }
    if (m_Program.dialogue_started) {
        Dialogue_End();
    }
    if (m_Program.gameplay_started) {
        Gameplay_End();
    }
    if (m_Program.ending_started) {
        Saves_EndProcess();
        Audio_EndProcess();
    }
    if (m_Program.music_process_started) {
        MusicRoom_EndProcess();
    }
    if (m_Program.opening_started) {
        Opening_End();
    }
    Wait_End(&m_Program.clock);
    if (m_Program.session_initialized
        && m_Program.session.program == PROGRAM_OPENING) {
        Session_EndOpening(&m_Program.session);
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
        Dialogue_Free(&m_Program.dialogue, Arena_Allocator(&m_Program.arena));
        GameOver_Free(&m_Program.game_over, Arena_Allocator(&m_Program.arena));
        Registration_Free(
            &m_Program.registration, Arena_Allocator(&m_Program.arena));
        Cutscene_Free(&m_Program.cutscene, Arena_Allocator(&m_Program.arena));
        StaffRoll_Free(
            &m_Program.staff_roll, Arena_Allocator(&m_Program.arena));
        Verdict_Free(&m_Program.verdict, Arena_Allocator(&m_Program.arena));
        Congratulations_Free(
            &m_Program.congratulations, Arena_Allocator(&m_Program.arena));
    }
    if (m_Program.font_loaded) {
        Fonts_Free(&m_Program.font);
    }
    if (m_Program.arena_initialized) {
        Arena_Free(&m_Program.arena);
    }
    if (m_Program.audio_initialized) {
        Audio_ShutdownDriver();
    }
    if (m_Program.scores_initialized) {
        Saves_Shutdown();
    }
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
    Session_Init(&m_Program.session, &g_Settings);
    m_Program.session_initialized = true;
    Arena_Init(&m_Program.arena, "TH04 assets", 32 * 1024 * 1024);
    m_Program.arena_initialized = true;
    MUST(Fonts_Load(&m_Program.font));
    m_Program.font_loaded = true;
    MUST(Opening_Load(
        Shell_GetFiles(), &m_Program.font, &m_Program.session,
        Arena_Allocator(&m_Program.arena), &m_Program.opening));
    MUST(Selection_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.selection));
    MUST(Scores_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Program.arena),
        &m_Program.scores));
    MUST(MusicRoom_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.music));
    MUST(Gameplay_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.gameplay));
    MUST(Dialogue_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.dialogue));
    MUST(Pause_Load(
        &m_Program.font, Arena_Allocator(&m_Program.arena), &m_Program.pause));
    MUST(GameOver_Load(
        &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.game_over));
    MUST(Registration_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.registration));
    MUST(Cutscene_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.cutscene));
    MUST(StaffRoll_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Program.arena),
        &m_Program.staff_roll));
    MUST(Verdict_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.verdict));
    MUST(Congratulations_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Program.arena),
        &m_Program.congratulations));
    Video_Init(&g_HeapAllocator);
    m_Program.video_initialized = true;
    Text_InitRam();
    m_Program.text_initialized = true;
    Palette_Init();
    Palette_Show();
    MUST(Present_Init());
    m_Program.presentation_initialized = true;
    Wait_Init(&m_Program.clock);
    Wait_Begin(&m_Program.clock, 0);
    m_Program.opening_started = true;
    MUST(Opening_Begin(
        &m_Program.opening, &m_Program.session, &m_Program.clock,
        &m_Program.input));
    MusicRoom_BeginProcess();
    m_Program.music_process_started = true;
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

static RESULT M_StartGameplay(const bool demo)
{
    const bool extra = m_Program.session.stage == STAGE_EXTRA;
    const CHARACTER character = m_Program.session.character;
    const SHOT_TYPE shot = m_Program.session.shot;
    MusicRoom_EndProcess();
    m_Program.music_process_started = false;
    if (!demo) {
        Audio_FadeSong(10);
    }
    Opening_End();
    m_Program.opening_started = false;
    Wait_End(&m_Program.clock);
    if (demo) {
        Session_BeginDemo(&m_Program.session);
    } else if (extra) {
        Session_BeginExtra(&m_Program.session, character, shot);
    } else {
        Session_BeginNormal(&m_Program.session, character, shot);
    }
    m_Program.scene = SCENE_GAMEPLAY;
    m_Program.gameplay_started = true;
    MUST(Gameplay_Begin(
        &m_Program.gameplay, &m_Program.session, &m_Program.clock,
        &m_Program.input));
    Dialogue_Begin(&m_Program.dialogue, &m_Program.clock, &m_Program.input);
    m_Program.dialogue_started = true;
    return OK;
}

static void M_ClearVideo(void)
{
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
}

static RESULT M_ReturnOpening(const RUN_STATISTICS *const statistics)
{
    Dialogue_End();
    m_Program.dialogue_started = false;
    Gameplay_End();
    m_Program.gameplay_started = false;
    Session_ReturnToOpening(&m_Program.session, statistics);
    M_ClearVideo();
    Palette_Init();
    Palette_Show();
    Wait_Begin(&m_Program.clock, 0);
    m_Program.scene = SCENE_OPENING;
    m_Program.opening_started = true;
    MUST(Opening_Begin(
        &m_Program.opening, &m_Program.session, &m_Program.clock,
        &m_Program.input));
    MusicRoom_BeginProcess();
    m_Program.music_process_started = true;
    return OK;
}

static RESULT M_ReturnFromMaine(void)
{
    Saves_EndProcess();
    Audio_EndProcess();
    m_Program.ending_started = false;
    Session_EndEnding(&m_Program.session);
    M_ClearVideo();
    Text_Clear(0);
    Palette_Init();
    Palette_Show();
    Wait_Begin(&m_Program.clock, 0);
    m_Program.scene = SCENE_OPENING;
    m_Program.opening_started = true;
    MUST(Opening_Begin(
        &m_Program.opening, &m_Program.session, &m_Program.clock,
        &m_Program.input));
    MusicRoom_BeginProcess();
    m_Program.music_process_started = true;
    return OK;
}

static void M_DelayRegistration(void)
{
    Wait_Delay(&m_Program.registration_wait, &m_Program.clock, 100);
    m_Program.scene = SCENE_REGISTRATION_DELAY;
}

static void M_StartVerdict(void)
{
    Verdict_Begin(
        &m_Program.verdict, &m_Program.session, m_Program.opening.gaiji,
        &m_Program.clock, &m_Program.input);
    m_Program.scene = SCENE_VERDICT;
}

static void M_StartCongratulations(void)
{
    Congratulations_Begin(
        &m_Program.congratulations, &m_Program.session, &m_Program.clock,
        &m_Program.input);
    m_Program.scene = SCENE_CONGRATULATIONS;
}

static void M_FadeMainEnding(void)
{
    Audio_FadeSong(4);
    Palette_BeginFade(
        &m_Program.main_fade, &m_Program.clock, PALETTE_BLACK_OUT, 16);
    m_Program.scene = SCENE_MAIN_END_FADE;
}

static RESULT M_StartMaine(void)
{
    Dialogue_End();
    m_Program.dialogue_started = false;
    Gameplay_End();
    m_Program.gameplay_started = false;
    M_ClearVideo();
    Text_Clear(0);
    Session_EndGameplay(
        &m_Program.session, &m_Program.statistics,
        m_Program.session.end_sequence);
    Palette_Init();
    Wait_Begin(&m_Program.clock, 0);
    Text_SetFont(&m_Program.font, m_Program.opening.gaiji);
    MUST(Audio_BeginProcess(PROGRAM_ENDING, &m_Program.session.options));
    Saves_BeginProcess(PROGRAM_ENDING);
    m_Program.ending_started = true;
    if (m_Program.session.end_sequence == END_SEQUENCE_SCORE
        || m_Program.session.end_sequence == END_SEQUENCE_EXTRA) {
        M_DelayRegistration();
    } else {
        Cutscene_Begin(
            &m_Program.cutscene, &m_Program.session, m_Program.opening.gaiji,
            &m_Program.clock, &m_Program.input);
        m_Program.scene = SCENE_CUTSCENE;
    }
    return OK;
}

static RESULT M_Drain(const INPUT_SAMPLE *const sample, bool *const quit)
{
    while (true) {
        if (m_Program.scene == SCENE_GAME_OVER) {
            GAME_OVER_RESULT result;
            MUST(GameOver_Update(sample, &result));
            if (result == GAME_OVER_WAIT) {
                *quit = false;
                return OK;
            }
            GameOver_End();
            if (result == GAME_OVER_CONTINUE) {
                Gameplay_ResumeGameOver();
                m_Program.scene = SCENE_GAMEPLAY;
            } else if (result == GAME_OVER_BAD_ENDING) {
                Session_PrepareEnding(&m_Program.session, END_SEQUENCE_BAD);
                M_FadeMainEnding();
            } else {
                m_Program.scene = SCENE_REGISTRATION_DELAY;
                MUST(M_StartMaine());
            }
            continue;
        }
        if (m_Program.scene == SCENE_MAIN_END_FADE) {
            if (!Palette_UpdateFade(&m_Program.main_fade, &m_Program.clock)) {
                *quit = false;
                return OK;
            }
            MUST(M_StartMaine());
            continue;
        }
        if (m_Program.scene == SCENE_REGISTRATION_DELAY) {
            if (!Wait_IsReady(&m_Program.registration_wait, &m_Program.clock)) {
                *quit = false;
                return OK;
            }
            Registration_Begin(
                &m_Program.registration, &m_Program.session,
                m_Program.opening.gaiji, &m_Program.clock, &m_Program.input);
            m_Program.scene = SCENE_REGISTRATION;
        }
        if (m_Program.scene == SCENE_REGISTRATION) {
            bool complete;
            MUST(Registration_Update(sample, &complete));
            if (!complete) {
                *quit = false;
                return OK;
            }
            Registration_End();
            if (m_Program.session.end_sequence == END_SEQUENCE_EXTRA) {
                Palette_SetTone(0);
                M_StartCongratulations();
            } else if (m_Program.session.end_sequence == END_SEQUENCE_SCORE) {
                M_StartVerdict();
            } else {
                Audio_FadeSong(4);
                MUST(M_ReturnFromMaine());
            }
            continue;
        }
        if (m_Program.scene == SCENE_CUTSCENE) {
            bool complete;
            MUST(Cutscene_Update(sample, &complete));
            if (!complete) {
                *quit = false;
                return OK;
            }
            Cutscene_End();
            StaffRoll_Begin(&m_Program.staff_roll, &m_Program.clock);
            m_Program.scene = SCENE_STAFF_ROLL;
            continue;
        }
        if (m_Program.scene == SCENE_STAFF_ROLL) {
            bool complete;
            MUST(StaffRoll_Update(&complete));
            if (!complete) {
                *quit = false;
                return OK;
            }
            StaffRoll_End();
            M_StartVerdict();
            continue;
        }
        if (m_Program.scene == SCENE_VERDICT) {
            if (!Verdict_Update(sample)) {
                *quit = false;
                return OK;
            }
            Verdict_End();
            if (m_Program.session.end_sequence == END_SEQUENCE_GOOD
                || (m_Program.session.end_sequence == END_SEQUENCE_BAD
                    && m_Program.session.options.rank == 0)) {
                M_StartCongratulations();
            } else {
                Audio_FadeSong(4);
                if (m_Program.session.end_sequence == END_SEQUENCE_BAD) {
                    M_DelayRegistration();
                } else {
                    MUST(M_ReturnFromMaine());
                }
            }
            continue;
        }
        if (m_Program.scene == SCENE_CONGRATULATIONS) {
            if (!Congratulations_Update(sample)) {
                *quit = false;
                return OK;
            }
            Congratulations_End();
            if (m_Program.session.end_sequence == END_SEQUENCE_EXTRA) {
                M_StartVerdict();
            } else {
                Audio_FadeSong(4);
                M_DelayRegistration();
            }
            continue;
        }
        if (m_Program.scene == SCENE_DIALOGUE) {
            bool complete;
            MUST(Dialogue_Update(sample, &complete));
            if (!complete) {
                *quit = false;
                return OK;
            }
            Gameplay_ResumeDialogue();
            m_Program.scene = SCENE_GAMEPLAY;
        }
        if (m_Program.scene == SCENE_PAUSE) {
            const PAUSE_RESULT result = Pause_Update(sample);
            if (result == PAUSE_WAIT) {
                *quit = false;
                return OK;
            }
            Pause_End();
            Gameplay_ResumePause(result == PAUSE_QUIT);
            m_Program.scene = SCENE_GAMEPLAY;
        }
        if (m_Program.scene == SCENE_GAMEPLAY) {
            GAMEPLAY_EVENTS events;
            MUST(Gameplay_Update(sample, &events));
            switch (events.event) {
            case GAMEPLAY_RUNNING:
                *quit = false;
                return OK;
            case GAMEPLAY_PAUSE:
                Pause_Begin(
                    &m_Program.pause, &m_Program.clock, &m_Program.input);
                m_Program.scene = SCENE_PAUSE;
                continue;
            case GAMEPLAY_RETURN_OPENING:
                MUST(M_ReturnOpening(&events.statistics));
                continue;
            case GAMEPLAY_GAME_OVER:
                m_Program.statistics = events.statistics;
                GameOver_Begin(
                    &m_Program.game_over, &m_Program.session, &m_Program.clock,
                    &m_Program.input);
                m_Program.scene = SCENE_GAME_OVER;
                continue;
            case GAMEPLAY_ENDING:
                m_Program.statistics = events.statistics;
                M_FadeMainEnding();
                continue;
            case GAMEPLAY_DIALOGUE_BEFORE_BOSS:
            case GAMEPLAY_DIALOGUE_AFTER_BOSS:
            case GAMEPLAY_DIALOGUE_BAD_ENDING:
                Dialogue_Start(
                    events.event == GAMEPLAY_DIALOGUE_BAD_ENDING
                        ? m_Program.dialogue.bad[m_Program.session.character]
                        : m_Program.dialogue.stage[m_Program.session.character]
                                                  [events.stage]);
                m_Program.scene = SCENE_DIALOGUE;
                continue;
            }
        }
        if (m_Program.scene == SCENE_SELECTION) {
            const SELECTION_EVENTS selection = Selection_Update(sample);
            if (!selection.complete) {
                *quit = false;
                return OK;
            }
            Selection_End();
            if (!selection.cancelled) {
                MUST(M_StartGameplay(false));
                continue;
            }
            m_Program.scene = SCENE_OPENING;
            Opening_Return();
        } else if (
            m_Program.scene == SCENE_SCORES || m_Program.scene == SCENE_MUSIC) {
            bool complete;
            if (m_Program.scene == SCENE_SCORES) {
                MUST(Scores_Update(sample, &complete));
            } else {
                MUST(MusicRoom_Update(sample, &complete));
            }
            if (!complete) {
                *quit = false;
                return OK;
            }
            if (m_Program.scene == SCENE_SCORES) {
                Scores_End();
            } else {
                MusicRoom_End();
            }
            m_Program.scene = SCENE_OPENING;
            Opening_Return();
        }
        OPENING_EVENTS events;
        MUST(Opening_Update(sample, &events));
        if (events.action == OPENING_GAME || events.action == OPENING_EXTRA) {
            Session_PrepareSelection(
                &m_Program.session, events.action == OPENING_EXTRA);
            Selection_Begin(
                &m_Program.selection, &m_Program.opening.menu.picture,
                &m_Program.session, &m_Program.clock, &m_Program.input,
                g_HighScores->cleared);
            m_Program.scene = SCENE_SELECTION;
            continue;
        }
        if (events.action == OPENING_SCORES) {
            Scores_Begin(
                &m_Program.scores, &m_Program.opening.title.background,
                m_Program.opening.gaiji, &m_Program.opening.score_numerals,
                &m_Program.opening.score_labels, m_Program.session.options.rank,
                &m_Program.clock, &m_Program.input);
            m_Program.scene = SCENE_SCORES;
            continue;
        }
        if (events.action == OPENING_MUSIC) {
            MusicRoom_Begin(
                &m_Program.music, &m_Program.clock, &m_Program.input);
            m_Program.scene = SCENE_MUSIC;
            continue;
        }
        if (events.action == OPENING_DEMO) {
            Session_PrepareDemo(&m_Program.session);
            MUST(M_StartGameplay(true));
            continue;
        }
        FAIL_IF(
            events.action != OPENING_NONE, "TH04 screen not connected: %s",
            m_Screens[events.action]);
        *quit = events.quit;
        return OK;
    }
}

static RESULT M_Advance(const INPUT_SAMPLE *const sample, bool *const quit)
{
    MUST(M_Drain(sample, quit));
    if (*quit) {
        return OK;
    }
    m_Program.host_ticks++;
    const uint64_t endpoint = m_Program.host_ticks / 60 * UINT64_C(1000000000)
        + m_Program.host_ticks % 60 * UINT64_C(1000000000) / 60;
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
    if (Wait_HostTick(&m_Program.clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Program.clock);
        Text_AdvanceBlink();
    }
    return M_Drain(sample, quit);
}

static bool M_Tick(const void *const input)
{
    ASSERT(m_Program.initialized);
    bool quit = false;
    if (!Result_Log(M_Advance(input, &quit), LOG_LEVEL_ERROR)) {
        return false;
    }
    Present_Draw();
    return !quit;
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
