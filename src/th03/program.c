#include "th03/program.h"

#include "th03/assets/data.h"
#include "th03/assets/fonts.h"
#include "th03/assets/opening.h"
#include "th03/assets/saves.h"
#include "th03/display/palette.h"
#include "th03/display/present.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/hooks.h"
#include "th03/input.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/base/arena.h"
#include "core/base/assert.h"

#include <string.h>

typedef struct {
    PROGRAM_VIEW view;
    WAIT_CLOCK clock;
    bool started;
    bool opening_started;
    ARENA assets;
    MUSIC_ASSETS music;
    TEXT_FONT font;
    OPENING_ASSETS opening;
    SELECTION_ASSETS selection;
    STAGE_INTRO_ASSETS stage_intro;
} PROGRAM;

static const char *const m_DataFiles[] = { DATA_OPENING_ARCHIVE,
                                           DATA_BATTLE_ARCHIVE };
static PROGRAM m_Program;

static RESULT M_Init(void)
{
    memset(&m_Program, 0, sizeof(m_Program));
    FAIL_IF(
        g_Settings.rank < 0 || g_Settings.rank > 3 || g_Settings.music < 0
            || g_Settings.music > 2 || g_Settings.keys < 0
            || g_Settings.keys > 2,
        "Invalid TH03 settings");
    Session_Init(&m_Program.view.session, &g_Settings);
    MUST(Data_MountArchives(Shell_GetFiles()));
    Arena_Init(&m_Program.assets, "TH03 assets", 32 * 1024 * 1024);
    MUST(Data_LoadMusic(
        Shell_GetFiles(), Arena_Allocator(&m_Program.assets),
        &m_Program.music));
    Result_Log(
        Saves_LoadUnlocks(
            Shell_GetFiles(), Shell_GetUserFiles(),
            &m_Program.view.session.characters_unlocked),
        LOG_LEVEL_WARNING);
    MUST(Fonts_Open(&m_Program.font));
    MUST(Opening_LoadAssets(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.opening));
    MUST(Selection_LoadAssets(
        Shell_GetFiles(), Arena_Allocator(&m_Program.assets),
        &m_Program.selection));
    MUST(StageIntro_LoadAssets(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.stage_intro));
    Video_Init(Arena_Allocator(&m_Program.assets));
    Palette_Init();
    Palette_Show();
    Text_InitRam();
    Selection_Init();
    MUST(Present_Init());
    m_Program.view.initialized = true;
    return OK;
}

static void M_Opening(void)
{
    Opening_Begin(
        &m_Program.opening, &m_Program.view.session, &m_Program.clock);
    m_Program.view.scene = PROGRAM_TITLE_MENU;
    m_Program.opening_started = true;
}

static void M_Selection(const bool story, const uint8_t versus_choice)
{
    SESSION *const session = &m_Program.view.session;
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
    m_Program.view.scene = PROGRAM_SELECTION;
}

static void M_StageIntro(void)
{
    SESSION *const session = &m_Program.view.session;
    if (session->mode == SESSION_STORY) {
        ASSERT(Result_Ignore(Session_ChooseOpponents(session)));
    } else {
        memset(session->scores, 0, sizeof(session->scores));
    }
    Wait_BeginProgram(&m_Program.clock);
    Shell_RequestSaveSettings();
    memset(&m_Program.view.input, 0, sizeof(m_Program.view.input));
    StageIntro_Begin(
        &m_Program.stage_intro, &m_Program.selection, session,
        &m_Program.clock);
    m_Program.view.program = PROGRAM_MAINL;
    m_Program.view.scene = PROGRAM_STAGE_INTRO;
}

static bool M_Tick(const void *const input)
{
    const INPUT_FRAME frame = Input_Sense(input);
    if (!m_Program.view.initialized) {
        return false;
    }
    if (!m_Program.started) {
        Hooks_CallOnStart(&m_Program.view.session);
        if (m_Program.view.session.mode >= SESSION_VERSUS_CPU
            && m_Program.view.session.demo == 0) {
            M_Selection(
                false, m_Program.view.session.mode - SESSION_VERSUS_CPU);
        } else {
            M_Opening();
        }
        m_Program.view.program = PROGRAM_OPENING;
        m_Program.started = true;
    }
    m_Program.view.ticks++;
    if (Wait_HostTick(&m_Program.clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Program.clock);
        Text_VSync();
    }
    bool sensed = false;
    bool quit = false;
    const bool interface_input = m_Program.view.scene != PROGRAM_SELECTION
        || Selection_GetView().kind != SELECTION_TWO_PLAYER;
    if (m_Program.view.scene == PROGRAM_STAGE_INTRO) {
        const STAGE_INTRO_EVENTS events = StageIntro_Update(&frame);
        sensed = events.sensed;
    } else if (m_Program.view.scene == PROGRAM_SELECTION) {
        const SELECTION_EVENTS events = Selection_Update(&frame);
        sensed = events.sensed;
        if (events.complete) {
            M_StageIntro();
            sensed = false;
        } else if (events.cancelled) {
            if (m_Program.view.session.mode >= SESSION_VERSUS_CPU) {
                m_Program.view.session.mode = SESSION_NONE;
            }
            if (m_Program.opening_started) {
                Opening_Return();
                m_Program.view.scene = PROGRAM_TITLE_MENU;
            } else {
                M_Opening();
            }
        }
    } else {
        const OPENING_EVENTS events = Opening_Update(&frame, true);
        sensed = events.sensed;
        quit = events.quit;
        if (events.action != OPENING_NONE) {
            m_Program.view.action = events.action;
        }
        if (events.action == OPENING_STORY || events.action == OPENING_VERSUS) {
            M_Selection(events.action == OPENING_STORY, events.versus_choice);
        }
    }
    if (sensed) {
        m_Program.view.input = frame;
        if (interface_input) {
            m_Program.view.input.single |= frame.players[0];
        }
    }
    g_Settings = m_Program.view.session.options;
    if (quit) {
        Shell_RequestSaveSettings();
    }
    Present_Draw();
    return !quit;
}

static void M_Shutdown(void)
{
    Present_Close();
    Fonts_Close(&m_Program.font);
    Arena_Free(&m_Program.assets);
    memset(&m_Program, 0, sizeof(m_Program));
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = m_Program.view;
    if (m_Program.opening_started) {
        out->opening = Opening_GetView();
    }
    if (m_Program.view.scene == PROGRAM_SELECTION) {
        out->selection = Selection_GetView();
    }
    if (m_Program.view.scene == PROGRAM_STAGE_INTRO) {
        out->stage_intro = StageIntro_GetView();
    }
    out->refreshes = m_Program.clock.edges;
    out->count1 = m_Program.clock.count1;
    out->count2 = m_Program.clock.count2;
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
