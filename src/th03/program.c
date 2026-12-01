#include "th03/program.h"

#include "th03/assets/data.h"
#include "th03/assets/fonts.h"
#include "th03/assets/saves.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/present.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/hooks.h"
#include "th03/input.h"
#include "th03/screens/cutscene.h"
#include "th03/screens/ending.h"
#include "th03/screens/game_over.h"
#include "th03/screens/music_room.h"
#include "th03/screens/opening.h"
#include "th03/screens/pause.h"
#include "th03/screens/scores.h"
#include "th03/screens/selection.h"
#include "th03/screens/stage_intro.h"
#include "th03/screens/winner.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/assert.h"
#include "pc98/pmd/output.h"

#include <string.h>

typedef enum {
    PROGRAM_TITLE_MENU,
    PROGRAM_SELECTION,
    PROGRAM_STAGE_INTRO,
    PROGRAM_BATTLE,
    PROGRAM_SCORES,
    PROGRAM_WINNER,
    PROGRAM_GAME_OVER,
    PROGRAM_CUTSCENE,
    PROGRAM_ENDING,
    PROGRAM_BONUS,
    PROGRAM_MUSIC_ROOM,
} PROGRAM_SCENE;

typedef struct {
    SESSION session;
    PROGRAM_KIND program;
    PROGRAM_SCENE scene;
    INPUT_FRAME input;
    INPUT_FRAME pause_input;
    bool paused;
    bool initialized;
    WAIT_CLOCK clock;
    bool started;
    bool opening_started;
    ARENA assets;
    MUSIC_ASSETS music;
    HIGH_SCORES scores;
    PMD *pmd;
    PMD_OUTPUT *audio;
    TEXT_FONT font;
    OPENING_ASSETS opening;
    MUSIC_ROOM_ASSETS music_room;
    SELECTION_ASSETS selection;
    STAGE_INTRO_ASSETS stage_intro;
    GAMEPLAY_ASSETS battle;
    SCORES_ASSETS score_assets;
    WINNER_ASSETS winner_assets;
    GAME_OVER_ASSETS game_over;
    CUTSCENE_ASSETS cutscenes;
    ENDING_ASSETS ending;
} PROGRAM;

static const char *const m_DataFiles[] = { DATA_OPENING_ARCHIVE,
                                           DATA_BATTLE_ARCHIVE };
static PROGRAM m_Program;

static void M_Sense(const INPUT_FRAME *const input, const bool interface_input)
{
    m_Program.input = *input;
    if (interface_input) {
        m_Program.input.single |= input->players[0];
    }
}

static RESULT M_Init(void)
{
    memset(&m_Program, 0, sizeof(m_Program));
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    FAIL_IF(
        g_Settings.rank < 0 || g_Settings.rank > 3 || g_Settings.music < 0
            || g_Settings.music > 2 || g_Settings.keys < 0
            || g_Settings.keys > 2,
        "Invalid TH03 settings");
    MUST(Data_MountArchives(Shell_GetFiles()));
    Result_Log(
        Saves_ImportSettings(
            Shell_GetFiles(), Shell_GetUserFiles(), &g_Settings),
        LOG_LEVEL_WARNING);
    Session_Init(&m_Program.session, &g_Settings);
    MUST(Saves_LoadScores(
        Shell_GetFiles(), Shell_GetUserFiles(), &m_Program.scores));
    m_Program.session.characters_unlocked =
        Saves_CharactersUnlocked(&m_Program.scores);
    Arena_Init(&m_Program.assets, "TH03 assets", 32 * 1024 * 1024);
    MUST(Data_LoadMusic(
        Shell_GetFiles(), Arena_Allocator(&m_Program.assets),
        &m_Program.music));
    MUST(Pmd_Init(
        m_Program.music.effects, PMD_BOARD_86, 0,
        Arena_Allocator(&m_Program.assets), &m_Program.pmd));
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Create(
                Arena_Allocator(&m_Program.assets), &m_Program.audio),
            LOG_LEVEL_WARNING);
    }
    Audio_InitEffects(m_Program.pmd);
    MUST(Fonts_Load(&m_Program.font));
    MUST(Opening_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.opening));
    MUST(Selection_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Program.assets),
        &m_Program.selection));
    MUST(StageIntro_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.stage_intro));
    MUST(Gameplay_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.battle));
    MUST(Scores_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.score_assets));
    MUST(Winner_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.winner_assets));
    MUST(GameOver_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.game_over));
    MUST(Cutscene_Load(
        Shell_GetFiles(), &m_Program.font, m_Program.opening.gaiji,
        Arena_Allocator(&m_Program.assets), &m_Program.cutscenes));
    MUST(Ending_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.ending));
    MUST(MusicRoom_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.music_room));
    Video_Init(Arena_Allocator(&m_Program.assets));
    Palette_Init();
    Palette_Show();
    Text_InitRam();
    MUST(Present_Init());
    m_Program.initialized = true;
    return OK;
}

static void M_Opening(void)
{
    Opening_Begin(&m_Program.opening, &m_Program.session, &m_Program.clock);
    m_Program.scene = PROGRAM_TITLE_MENU;
    m_Program.opening_started = true;
}

static void M_Selection(const bool story, const uint8_t versus_choice)
{
    SESSION *const session = &m_Program.session;
    if (story) {
        Session_BeginStory(session);
    } else {
        ASSERT(Result_Ignore(Session_BeginVersus(session, versus_choice)));
    }
    Selection_Begin(
        &m_Program.selection, m_Program.opening.gaiji, session,
        &m_Program.clock,
        story                                     ? SELECTION_STORY
            : session->mode == SESSION_TWO_PLAYER ? SELECTION_TWO_PLAYER
                                                  : SELECTION_VERSUS_CPU);
    m_Program.scene = PROGRAM_SELECTION;
}

static void M_OpeningProcess(void)
{
    Selection_Init();
    MusicRoom_Init();
    Wait_BeginProgram(&m_Program.clock);
    memset(&m_Program.input, 0, sizeof(m_Program.input));
    m_Program.opening_started = false;
    m_Program.program = PROGRAM_OPENING;
    if (m_Program.session.mode >= SESSION_VERSUS_CPU
        && m_Program.session.demo == 0) {
        M_Selection(false, m_Program.session.mode - SESSION_VERSUS_CPU);
    } else {
        M_Opening();
    }
}

static void M_StageIntro(const bool fresh)
{
    SESSION *const session = &m_Program.session;
    if (fresh) {
        if (session->mode == SESSION_STORY) {
            ASSERT(Result_Ignore(Session_ChooseOpponents(session)));
        } else {
            memset(session->scores, 0, sizeof(session->scores));
        }
    }
    if (m_Program.program != PROGRAM_MAINL) {
        Wait_BeginProgram(&m_Program.clock);
        memset(&m_Program.input, 0, sizeof(m_Program.input));
    }
    Audio_StopSong();
    Shell_RequestSaveSettings();
    StageIntro_Begin(
        &m_Program.stage_intro, &m_Program.selection, session,
        &m_Program.clock);
    m_Program.program = PROGRAM_MAINL;
    m_Program.scene = PROGRAM_STAGE_INTRO;
}

static void M_Scores(const bool view)
{
    Audio_StopSong();
    Shell_RequestSaveSettings();
    m_Program.session.show_scores = view;
    if (view) {
        m_Program.session.stage = 255;
    }
    if (m_Program.program != PROGRAM_MAINL) {
        Wait_BeginProgram(&m_Program.clock);
        memset(&m_Program.input, 0, sizeof(m_Program.input));
    }
    Scores_Begin(
        &m_Program.score_assets, &m_Program.scores, &m_Program.session,
        &m_Program.clock);
    m_Program.program = PROGRAM_MAINL;
    m_Program.scene = PROGRAM_SCORES;
}

static void M_Dialogue(const uint8_t part, const INPUT_FRAME *const input)
{
    const int32_t character =
        Session_GetCharacter(m_Program.session.paletted[0]);
    ASSERT(character >= 0 && part < 2);
    Video_SetMode(VIDEO_400_LINES);
    Video_AccessPage(0);
    Video_ShowPage(0);
    Video_Clear();
    Text_Clear(TEXT_WHITE);
    Cutscene_Begin(
        &m_Program.cutscenes.dialogue[character][part], &m_Program.clock);
    m_Program.scene = PROGRAM_CUTSCENE;
    m_Program.program = PROGRAM_MAINL;
    const CUTSCENE_EVENTS events = Cutscene_Update(input);
    if (events.sensed) {
        M_Sense(input, true);
    }
    if (events.complete) {
        M_StageIntro(false);
    }
}

static void M_Ending(void)
{
    const int32_t character =
        Session_GetCharacter(m_Program.session.paletted[0]);
    ASSERT(character >= 0);
    Ending_Begin(
        &m_Program.ending, &m_Program.cutscenes.endings[character],
        &m_Program.session, &m_Program.clock);
    m_Program.scene = PROGRAM_ENDING;
    m_Program.program = PROGRAM_MAINL;
}

static void M_Bonus(const INPUT_FRAME *const input)
{
    Video_AccessPage(1);
    Video_Clear();
    Video_AccessPage(0);
    Video_Clear();
    Video_ShowPage(0);
    Cutscene_Begin(&m_Program.cutscenes.bonus, &m_Program.clock);
    m_Program.scene = PROGRAM_BONUS;
    const CUTSCENE_EVENTS events = Cutscene_Update(input);
    if (events.sensed) {
        M_Sense(input, true);
    }
    if (events.complete) {
        M_OpeningProcess();
    }
}

static void M_AfterWinner(const INPUT_FRAME *const input)
{
    switch (Session_NextScene(&m_Program.session)) {
    case SESSION_NEXT_BATTLE:
        M_StageIntro(false);
        break;
    case SESSION_DIALOGUE:
        M_Dialogue(0, input);
        break;
    case SESSION_FINAL_DIALOGUE:
        M_Dialogue(1, input);
        break;
    case SESSION_MATCH_OVER:
        if (m_Program.session.mode == SESSION_STORY) {
            M_Scores(false);
        } else {
            M_OpeningProcess();
        }
        break;
    case SESSION_ENDING:
        M_Ending();
        break;
    }
}

static void M_PostMatch(const INPUT_FRAME *const input)
{
    const uint8_t played[2] = { m_Program.session.paletted[0],
                                m_Program.session.paletted[1] };
    Wait_BeginProgram(&m_Program.clock);
    Audio_ResetEffects();
    memset(&m_Program.input, 0, sizeof(m_Program.input));
    const SESSION_ROUTE route = Session_NextScene(&m_Program.session);
    if (route == SESSION_FINAL_DIALOGUE || route == SESSION_ENDING) {
        M_AfterWinner(input);
        return;
    }
    Audio_LoadSong(MUSIC_WIN);
    Winner_Begin(
        &m_Program.winner_assets, &m_Program.selection, &m_Program.session,
        played, &m_Program.clock);
    m_Program.program = PROGRAM_MAINL;
    m_Program.scene = PROGRAM_WINNER;
}

// Runs the battle, or its pause, up to the next original wait.
static GAMEPLAY_EVENTS M_Battle(const INPUT_FRAME *const frame)
{
    bool sensed = false;
    if (m_Program.paused) {
        const PAUSE_EVENTS pause = Pause_Update(frame);
        if (pause.sensed) {
            m_Program.pause_input = *frame;
            sensed = true;
        }
        if (pause.result == PAUSE_WAIT) {
            return (GAMEPLAY_EVENTS) { .input = m_Program.pause_input,
                                       .sensed = sensed };
        }
        m_Program.paused = false;
        Gameplay_Resume(pause.result == PAUSE_QUIT, &m_Program.pause_input);
    }
    GAMEPLAY_EVENTS events = Gameplay_Update(frame);
    events.sensed |= sensed;
    if (events.paused) {
        const SESSION *const session = &m_Program.session;
        m_Program.paused = true;
        m_Program.pause_input = events.input;
        if (Pause_Begin(
                session->cpu[0] && session->cpu[1], frame, &m_Program.clock)
                .sensed) {
            m_Program.pause_input = events.input = *frame;
            events.sensed = true;
        }
    }
    return events;
}

static bool M_Tick(const void *const input)
{
    const INPUT_FRAME frame = Input_Sense(input);
    if (!m_Program.initialized) {
        return false;
    }
    const INPUT_SAMPLE *const samples = input;
    if (samples[0].frame_microseconds < samples[0].origin_microseconds) {
        LOG_ERROR("TH03 audio clock precedes its origin");
        return false;
    }
    const uint64_t elapsed =
        samples[0].frame_microseconds - samples[0].origin_microseconds;
    const bool first_tick = !m_Program.started;
    if (first_tick) {
        Hooks_CallOnStart(&m_Program.session);
        Audio_InitMusic(
            m_Program.pmd, m_Program.audio, &m_Program.music,
            m_Program.session.options.music == 1);
        if (m_Program.session.options.music == 2) {
            LOG_WARNING("TH03 MIDI playback is unavailable");
        }
    }
    if (!Result_Log(Audio_Advance(elapsed), LOG_LEVEL_ERROR)) {
        return false;
    }
    if (first_tick) {
        M_OpeningProcess();
        m_Program.started = true;
    }
    if (Wait_HostTick(&m_Program.clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Program.clock);
        Text_AdvanceBlink();
    }
    bool sensed = false;
    bool quit = false;
    bool save_scores = false;
    INPUT_FRAME sensed_input = frame;
    const bool interface_input = m_Program.scene != PROGRAM_BATTLE
        && (m_Program.scene != PROGRAM_SELECTION
            || Selection_GetKind() != SELECTION_TWO_PLAYER);
    if (m_Program.scene == PROGRAM_MUSIC_ROOM) {
        const MUSIC_ROOM_EVENTS events = MusicRoom_Update(&frame);
        sensed = events.sensed;
        if (events.complete) {
            Opening_Return();
            m_Program.scene = PROGRAM_TITLE_MENU;
        }
    } else if (m_Program.scene == PROGRAM_SCORES) {
        const SCORES_EVENTS events = Scores_Update(&frame);
        sensed = events.sensed;
        save_scores = events.save_scores;
        if (events.complete) {
            m_Program.session.characters_unlocked =
                Saves_CharactersUnlocked(&m_Program.scores);
            if (m_Program.session.stage == 99 && m_Program.session.credits == 3
                && m_Program.session.paletted[0] < 15) {
                M_Bonus(&frame);
            } else if (
                m_Program.session.show_scores
                || m_Program.session.stage == 99) {
                M_OpeningProcess();
            } else {
                GameOver_Begin(
                    &m_Program.game_over, &m_Program.session, &m_Program.clock);
                m_Program.scene = PROGRAM_GAME_OVER;
            }
            sensed = false;
        }
    } else if (m_Program.scene == PROGRAM_ENDING) {
        const ENDING_EVENTS events = Ending_Update(&frame);
        sensed = events.sensed;
        if (events.complete) {
            m_Program.session.stage = 99;
            M_Scores(false);
            sensed = false;
        }
    } else if (
        m_Program.scene == PROGRAM_CUTSCENE
        || m_Program.scene == PROGRAM_BONUS) {
        const CUTSCENE_EVENTS events = Cutscene_Update(&frame);
        sensed = events.sensed;
        if (events.complete) {
            if (m_Program.scene == PROGRAM_BONUS) {
                M_OpeningProcess();
            } else {
                M_StageIntro(false);
            }
            sensed = false;
        }
    } else if (m_Program.scene == PROGRAM_GAME_OVER) {
        const GAME_OVER_EVENTS events = GameOver_Update(&frame);
        sensed = events.sensed;
        if (events.result != GAME_OVER_WAIT) {
            if (events.result == GAME_OVER_RESUME) {
                M_StageIntro(false);
            } else {
                M_OpeningProcess();
            }
            sensed = false;
        }
    } else if (m_Program.scene == PROGRAM_WINNER) {
        WINNER_EVENTS events = Winner_Update(&frame);
        if (events.caption_ready) {
            if (Session_NextScene(&m_Program.session) == SESSION_NEXT_BATTLE) {
                StageIntro_DrawBackground(
                    &m_Program.stage_intro, &m_Program.session);
            }
            events = Winner_Update(&frame);
        }
        sensed = events.sensed;
        if (events.complete) {
            Audio_StopSong();
            M_AfterWinner(&frame);
            sensed = false;
        }
    } else if (m_Program.scene == PROGRAM_STAGE_INTRO) {
        const STAGE_INTRO_EVENTS events = StageIntro_Update(&frame);
        if (events.load_music) {
            Audio_StopSong();
            Audio_LoadSong(events.music);
        }
        if (events.clear_single) {
            m_Program.input.single = 0;
        }
        sensed = events.sensed;
        if (events.complete) {
            m_Program.paused = false;
            Pause_Init();
            if (!Result_Log(
                    Gameplay_Begin(
                        &m_Program.session, &m_Program.stage_intro,
                        &m_Program.battle,
                        &m_Program.stage_intro.enemies[events.enemy],
                        &m_Program.clock),
                    LOG_LEVEL_ERROR)) {
                return false;
            }
            m_Program.program = PROGRAM_MAIN;
            m_Program.scene = PROGRAM_BATTLE;
            memset(&m_Program.input, 0, sizeof(m_Program.input));
            const GAMEPLAY_EVENTS battle = M_Battle(&frame);
            sensed = battle.sensed;
            sensed_input = battle.input;
        }
    } else if (m_Program.scene == PROGRAM_BATTLE) {
        const GAMEPLAY_EVENTS events = M_Battle(&frame);
        sensed = events.sensed;
        sensed_input = events.input;
        if (events.result != GAMEPLAY_RUNNING) {
            Audio_StopSong();
            Gameplay_End();
            if (events.result == GAMEPLAY_COMPLETE) {
                m_Program.session.stage++;
            }
            if (events.result == GAMEPLAY_COMPLETE) {
                M_PostMatch(&frame);
            } else {
                M_OpeningProcess();
            }
            sensed = false;
        }
    } else if (m_Program.scene == PROGRAM_SELECTION) {
        const SELECTION_EVENTS events = Selection_Update(&frame);
        sensed = events.sensed;
        if (events.complete) {
            M_StageIntro(true);
            sensed = false;
        } else if (events.cancelled) {
            if (m_Program.session.mode >= SESSION_VERSUS_CPU) {
                m_Program.session.mode = SESSION_NONE;
            }
            if (m_Program.opening_started) {
                Opening_Return();
                m_Program.scene = PROGRAM_TITLE_MENU;
            } else {
                M_Opening();
            }
        }
    } else {
        int32_t music = m_Program.session.options.music;
        const OPENING_EVENTS events = Opening_Update(&frame, true);
        for (uint8_t i = 0; i < events.music_toggles; i++) {
            music = music == 0 ? 1 : 0;
            Audio_RestartMusic(music == 1);
        }
        sensed = events.sensed;
        quit = events.quit;
        if (events.action == OPENING_STORY || events.action == OPENING_VERSUS) {
            M_Selection(events.action == OPENING_STORY, events.versus_choice);
        } else if (events.action == OPENING_DEMO) {
            M_StageIntro(false);
            sensed = false;
        } else if (events.action == OPENING_MUSIC) {
            MusicRoom_Begin(&m_Program.music_room, &m_Program.clock);
            m_Program.scene = PROGRAM_MUSIC_ROOM;
            sensed |= MusicRoom_Update(&frame).sensed;
        } else if (events.action == OPENING_SCORES) {
            M_Scores(true);
            sensed = false;
        }
    }
    if (sensed) {
        M_Sense(
            &sensed_input,
            interface_input && m_Program.scene != PROGRAM_BATTLE);
    }
    g_Settings = m_Program.session.options;
    if (quit) {
        Shell_RequestSaveSettings();
    }
    Present_Draw();
    if (save_scores
        && !Result_Log(
            Saves_SaveScores(Shell_GetUserFiles(), &m_Program.scores),
            LOG_LEVEL_ERROR)) {
        return false;
    }
    return !quit;
}

static void M_Shutdown(void)
{
    Gameplay_End();
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    Audio_InitEffects(nullptr);
    PmdOutput_Free(m_Program.audio);
    Present_Shutdown();
    Fonts_Free(&m_Program.font);
    Arena_Free(&m_Program.assets);
    memset(&m_Program, 0, sizeof(m_Program));
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = (PROGRAM_VIEW) {
        .program = m_Program.program,
        .input = m_Program.input,
        .options = m_Program.session.options,
        .seed = m_Program.session.seed,
        .mode = m_Program.session.mode,
        .paletted = { m_Program.session.paletted[0],
                      m_Program.session.paletted[1] },
        .stage = m_Program.session.stage,
        .lives = m_Program.session.lives,
        .credits = m_Program.session.credits,
        .winner = m_Program.session.winner,
        .count1 = m_Program.clock.count1,
        .count2 = m_Program.clock.count2,
    };
    if (m_Program.scene == PROGRAM_BATTLE) {
        Gameplay_GetView(&out->battle);
    }
}

const GAME_DESC g_GameDesc = {
    .id = "th03",
    .title = "東方夢時空 ~ Phantasmagoria of Dim.Dream",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &g_InputSchema,
    .settings_schema = &g_SettingsSchema,
    .settings = &g_Settings,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
