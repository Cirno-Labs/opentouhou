#include "th03/scenes/title.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/menu.h"
#include "th03/program.h"
#include "th03/scenes/music_room.h"
#include "th03/scenes/selection.h"

#include "core/base/assert.h"
#include "core/base/result.h"
#include "shell/game.h"

#include <string.h>

typedef struct {
    uint8_t first;
    uint8_t count;
    bool repeat;
} GLYPH_RUN;

typedef struct {
    const char *text;
    GLYPH_RUN runs[3];
} LABEL;

typedef enum {
    OPENING_TITLE,
    OPENING_IDLE,
    OPENING_BOX,
    OPENING_MENU,
    OPENING_HANDOFF,
    OPENING_EXIT,
    OPENING_DEMO_FADE,
} OPENING_PHASE;

typedef enum {
    M_BOX_MAIN,
    M_BOX_OPTIONS,
    M_BOX_VERSUS,
    M_BOX_RETURN,
} BOX_TARGET;

typedef enum {
    M_NONE,
    M_STORY,
    M_VERSUS,
    M_MUSIC,
    M_SCORES,
    M_DEMO,
} M_ACTION;

typedef struct {
    M_ACTION action;
    uint8_t versus_choice;
    uint8_t music_toggles;
    bool quit;
    bool sensed;
} M_EVENTS;

typedef struct {
    M_ACTION action;
    bool changed;
    bool quit;
} M_CHOICE;

typedef struct {
    const TITLE_ASSETS *assets;
    WAIT wait;
    PALETTE_FADE fade;
    uint64_t edge;
    OPENING_PHASE phase;
    uint16_t idle_frame;
    int16_t box_left;
    MENU_PAGE drawn_page;
    BOX_TARGET box_target;
    uint16_t keys;
    int8_t return_selection;
    bool reveal;
    bool initial_main;
    bool resumed_iteration;
    bool sampled;
    bool initialize_main;
} OPENING;

static OPENING m_Opening;
static bool m_Started;

// clang-format off
static const LABEL m_Labels[] = {
    { "Start", { { 0x30, 3, false } } },
    { "VS Start", { { 0x33, 6, false } } },
    { "Music room", { { 0x41, 7, false } } },
    { "HiScore", { { 0x82, 5, false } } },
    { "Option", { { 0x3d, 4, false } } },
    { "Quit", { { 0x48, 3, false } } },
    { "Rank", { { 0x6e, 3, false } } },
    { "Music", { { 0x4b, 4, false } } },
    { "Easy", { { 0x71, 3, false } } },
    { "Normal", { { 0x74, 4, false } } },
    { "Hard", { { 0x78, 3, false } } },
    { "Lunatic", { { 0x7b, 4, false } } },
    { "  off   ", { { 0xcf, 2, true }, { 0x5a, 2, false }, { 0xcf, 3, true } } },
    { " FM(86)  ", { { 0xcf, 1, true }, { 0x4f, 4, false }, { 0xcf, 2, true } } },
    { "MIDI(SC-88)", { { 0x53, 7, false } } },
    { "1P vs CPU", { { 0x88, 4, false }, { 0x8c, 4, false } } },
    { "1P vs 2P", { { 0x88, 4, false }, { 0x96, 4, false } } },
    { "CPU vs CPU", { { 0x92, 4, false }, { 0x8c, 4, false } } },
};
// clang-format on

// clang-format off
static const char *const m_MainItems[] = {
    "Start",
    "VS Start",
    "Music room",
    "HiScore",
    "Option",
    "Quit",
};

static const char *const m_VersusItems[] = {
    "1P vs CPU",
    "1P vs 2P",
    "CPU vs CPU",
};
// clang-format on

static const char *const m_Difficulties[] = {
    "Easy",
    "Normal",
    "Hard",
    "Lunatic",
};

static const char *const m_MusicModes[] = {
    "  off   ",
    " FM(86)  ",
    "MIDI(SC-88)",
};

// clang-format off
static const M_ACTION m_MainActions[] = {
    M_STORY,
    M_VERSUS,
    M_MUSIC,
    M_SCORES,
};
// clang-format on

static RESULT M_Picture(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, name, allocator, out));
    FAIL_IF(
        out->width != 640 || out->height != 400,
        "Invalid title picture dimensions");
    return OK;
}

static RESULT M_Bank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

RESULT Title_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Picture(files, "TL01.PI", allocator, &out->title));
    MUST(M_Picture(files, "TL02.PI", allocator, &out->background));
    MUST(M_Bank(files, "OPWIN.BFT", allocator, &out->window));
    FAIL_IF(
        out->window.width != 16 || out->window.height != 128
            || out->window.count != 3 || out->window.bits_per_pixel != 4,
        "Invalid menu window patterns");
    BFNT gaiji;
    MUST(M_Bank(files, "MIKOFT.BFT", allocator, &gaiji));
    MUST(Fonts_LoadGaiji(&gaiji, out->gaiji));
    MUST(Fonts_LoadTramGlyph(font, U' ', &out->space));
    return OK;
}

typedef enum {
    REVEAL_SHIFT,
    REVEAL_BACKGROUND_FADE,
    REVEAL_PAUSE,
    REVEAL_FIRST_FLASH,
    REVEAL_PICTURE_WHITE,
    REVEAL_PICTURE_NORMAL,
    REVEAL_SECOND_FLASH,
    REVEAL_FAST_FADE,
    REVEAL_COMPLETE,
} REVEAL_PHASE;

typedef struct {
    const PI_IMAGE *title;
    const PI_IMAGE *background;
    WAIT wait;
    REVEAL_PHASE phase;
    uint16_t step;
    uint16_t brightness;
    uint16_t shifts[2];
    uint8_t page;
} REVEAL;

static REVEAL m_Reveal;
static const CLIP m_RevealScreen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };

static void M_RevealWait(const uint16_t frames)
{
    Wait_Delay(&m_Reveal.wait, frames);
}

static void M_RevealPage(const uint8_t page, const uint16_t shift)
{
    Video_AccessPage(page);
    Draw_BoxFill(&m_RevealScreen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 15);
    Draw_Picture(m_Reveal.title, -(int16_t)shift, 0, false);
}

static void M_RevealBackground(const uint8_t page)
{
    Video_AccessPage(page);
    Draw_Picture(m_Reveal.background, 0, 0, false);
}

static void M_RevealGray(const uint8_t index, const uint16_t value)
{
    Palette_SetColor(index, (uint8_t)value, (uint8_t)value, (uint8_t)value);
    Palette_Show();
}

static void M_RevealFast(void)
{
    m_Reveal.phase = REVEAL_FAST_FADE;
    Video_ShowPage(0);
    M_RevealBackground(1);
    M_RevealBackground(0);
    Palette_Import(m_Reveal.background->palette);
    Palette_SetTone(0);
    m_Reveal.brightness = 4;
    Audio_StartSong();
}

static void M_RevealBegin(
    const PI_IMAGE *const title, const PI_IMAGE *const background)
{
    memset(&m_Reveal, 0, sizeof(m_Reveal));
    m_Reveal.title = title;
    m_Reveal.background = background;
    Audio_StopSong();
    Audio_LoadSong(MUSIC_OP);
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    if (Session_FlipFastTitle()) {
        M_RevealFast();
    } else {
        m_Reveal.shifts[0] = 2;
        M_RevealPage(1, 0);
        M_RevealPage(0, 2);
        Palette_Import(title->palette);
        M_RevealGray(15, 0);
        M_RevealGray(11, 0);
        Video_ShowPage(1);
    }
    M_RevealWait(1);
}

static void M_RevealReturn(
    const PI_IMAGE *const title, const PI_IMAGE *const background)
{
    memset(&m_Reveal, 0, sizeof(m_Reveal));
    m_Reveal.title = title;
    m_Reveal.background = background;
    Audio_StopSong();
    Audio_LoadSong(MUSIC_OP);
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    M_RevealFast();
    M_RevealWait(1);
}

static bool M_RevealUpdate(void)
{
    if (m_Reveal.phase == REVEAL_COMPLETE) {
        return true;
    }
    if (!Wait_Ready(&m_Reveal.wait, false, 0)) {
        return false;
    }
    while (true) {
        switch (m_Reveal.phase) {
        case REVEAL_SHIFT:
            M_RevealGray(15, m_Reveal.brightness);
            if (m_Reveal.brightness <= 128) {
                M_RevealGray(11, m_Reveal.brightness);
            }
            if (m_Reveal.brightness <= 100) {
                Palette_SetTone((int16_t)m_Reveal.brightness);
            }
            m_Reveal.brightness += 2;
            Video_ShowPage(m_Reveal.page);
            m_Reveal.page ^= 1;
            m_Reveal.shifts[m_Reveal.page] += 4;
            M_RevealPage(m_Reveal.page, m_Reveal.shifts[m_Reveal.page]);
            if (++m_Reveal.step < 72) {
                M_RevealWait(1);
                return false;
            }
            m_Reveal.phase = REVEAL_BACKGROUND_FADE;
            break;
        case REVEAL_BACKGROUND_FADE:
            if (m_Reveal.brightness < 255) {
                M_RevealGray(15, m_Reveal.brightness);
                m_Reveal.brightness += 2;
                M_RevealWait(1);
                return false;
            }
            m_Reveal.phase = REVEAL_PAUSE;
            m_Reveal.step = 0;
            M_RevealWait(16);
            return false;
        case REVEAL_PAUSE:
            m_Reveal.phase = REVEAL_FIRST_FLASH;
            Palette_SetTone(200);
            M_RevealWait(1);
            return false;
        case REVEAL_FIRST_FLASH:
            m_Reveal.step++;
            if (m_Reveal.step < 16) {
                Palette_SetTone((m_Reveal.step & 1) != 0 ? 100 : 200);
                M_RevealWait(1);
                return false;
            }
            m_Reveal.phase = REVEAL_PICTURE_WHITE;
            Palette_SetTone(200);
            Audio_StartSong();
            Video_ShowPage(0);
            M_RevealBackground(0);
            Palette_Import(m_Reveal.background->palette);
            Palette_Show();
            M_RevealWait(1);
            return false;
        case REVEAL_PICTURE_WHITE:
            m_Reveal.phase = REVEAL_PICTURE_NORMAL;
            Palette_SetTone(100);
            M_RevealWait(1);
            return false;
        case REVEAL_PICTURE_NORMAL:
            m_Reveal.phase = REVEAL_SECOND_FLASH;
            m_Reveal.step = 0;
            Palette_SetTone(200);
            M_RevealWait(1);
            return false;
        case REVEAL_SECOND_FLASH:
            m_Reveal.step++;
            if (m_Reveal.step < 16) {
                Palette_SetTone((m_Reveal.step & 1) != 0 ? 100 : 200);
                M_RevealWait(1);
                return false;
            }
            M_RevealBackground(1);
            Video_AccessPage(0);
            m_Reveal.phase = REVEAL_COMPLETE;
            break;
        case REVEAL_FAST_FADE:
            if (m_Reveal.brightness <= 100) {
                Palette_SetTone((int16_t)m_Reveal.brightness);
                m_Reveal.brightness += 4;
                M_RevealWait(1);
                return false;
            }
            m_Reveal.phase = REVEAL_COMPLETE;
            break;
        case REVEAL_COMPLETE:
            return true;
        }
    }
}

static void M_Wait(void)
{
    Wait_Delay(&m_Opening.wait, 1);
}

static uint8_t M_Length(const LABEL *const label)
{
    uint8_t count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(label->runs); i++) {
        count += label->runs[i].count;
    }
    return count;
}

static const LABEL *M_Label(const char *const text)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Labels); i++) {
        if (strcmp(m_Labels[i].text, text) == 0) {
            return &m_Labels[i];
        }
    }
    ASSERT(false);
    return nullptr;
}

static void M_Text(
    const LABEL *const label, uint8_t column, const uint8_t row,
    const uint8_t attribute)
{
    for (size_t i = 0; i < ARRAY_SIZE(label->runs); i++) {
        const GLYPH_RUN run = label->runs[i];
        for (uint8_t glyph = 0; glyph < run.count; glyph++) {
            Text_PutGlyph(
                column, row,
                &m_Opening.assets->gaiji[run.first + (run.repeat ? 0 : glyph)],
                attribute);
            column += 2;
        }
    }
}

static void M_Centered(
    const char *const text, const int16_t center, const uint8_t line,
    const int8_t shift, const uint8_t attribute)
{
    const LABEL *const label = M_Label(text);
    const int16_t left = center - ((int16_t)M_Length(label) + shift) * 8;
    M_Text(label, left / 8, 17 + line, attribute);
}

static void M_Render(void)
{
    const MENU *const menu = g_Menu;
    Text_Clear(TEXT_WHITE);
    if (menu->page == MENU_PAGE_MAIN) {
        for (uint8_t i = 0; i < ARRAY_SIZE(m_MainItems); i++) {
            M_Centered(
                m_MainItems[i], 228, i, i == 0 ? 0 : -1,
                menu->selection == i ? TEXT_WHITE : TEXT_BLACK);
        }
    } else if (menu->page == MENU_PAGE_OPTIONS) {
        const SETTINGS *const settings = &g_Session->options;
        M_Centered(
            "Rank", 228, 0, 0, menu->selection == 0 ? TEXT_WHITE : TEXT_BLACK);
        for (uint8_t i = 0; i < 8; i++) {
            Text_PutGlyph(37 + i, 17, &m_Opening.assets->space, TEXT_WHITE);
        }
        M_Centered(
            m_Difficulties[settings->difficulty], 340, 0, 1,
            menu->selection == 0 ? TEXT_WHITE : TEXT_BLACK);
        M_Centered(
            "Music", 228, 2, -1,
            menu->selection == 1 ? TEXT_WHITE : TEXT_BLACK);
        M_Text(
            M_Label(m_MusicModes[settings->music]), 35, 19,
            menu->selection == 1 ? TEXT_WHITE : TEXT_BLACK);
        M_Centered(
            "Quit", 280, 4, 0, menu->selection == 2 ? TEXT_WHITE : TEXT_BLACK);
    } else {
        for (uint8_t i = 0; i < ARRAY_SIZE(m_VersusItems); i++) {
            M_Centered(
                m_VersusItems[i], 280, i + 1, 0,
                menu->selection == i ? TEXT_WHITE : TEXT_BLACK);
        }
    }
    m_Opening.drawn_page = menu->page;
}

static void M_Column(const int16_t left)
{
    Video_AccessPage(0);
    Video_CopyRect(1, left, 256, 16, 144, left, 256);
}

static void M_Box(const BOX_TARGET target)
{
    m_Opening.box_target = target;
    m_Opening.phase = OPENING_BOX;
    if (target == M_BOX_MAIN) {
        Video_AccessPage(0);
        Draw_Pattern(&m_Opening.assets->window, 0, 160, 256);
        m_Opening.box_left = 176;
    } else {
        Text_Clear(TEXT_WHITE);
        m_Opening.box_left = target == M_BOX_RETURN ? 384 : 288;
    }
}

static void M_FinishIteration(void)
{
    m_Opening.sampled = false;
    if (g_Menu->page != MENU_PAGE_VERSUS) {
        Session_AdvanceSeed();
    }
    M_Wait();
}

static void M_Start(void)
{
    const TITLE_ASSETS *const assets = &g_Assets->title;
    memset(&m_Opening, 0, sizeof(m_Opening));
    m_Opening.assets = assets;
    m_Opening.initial_main = true;
    Menu_End();
    M_RevealBegin(&assets->title, &assets->background);
}

static void M_Return(void)
{
    m_Opening.phase = OPENING_TITLE;
    m_Opening.idle_frame = 0;
    m_Opening.reveal = false;
    m_Opening.initial_main = false;
    m_Opening.resumed_iteration = true;
    m_Opening.sampled = false;
    Wait_Cancel(&m_Opening.wait);
    M_RevealReturn(&m_Opening.assets->title, &m_Opening.assets->background);
}

// Changes a setting of the options by delta.
static void M_Adjust(const int8_t delta, M_EVENTS *const events)
{
    if (g_Menu->selection == 0) {
        Session_ChangeDifficulty(delta);
    } else if (g_Menu->selection == 1) {
        Session_ToggleMusic();
        events->music_toggles++;
    }
}

// Applies what the menu reported for page: moves to the options and back,
// changes the settings, or picks the action that hands over.
static M_CHOICE M_Choose(
    const MENU_PAGE page, const MENU_EVENTS control, M_EVENTS *const events)
{
    M_CHOICE choice = { .changed = control.moved_from >= 0 };
    if (page == MENU_PAGE_OPTIONS) {
        if (control.adjust == 1 || control.adjust == MENU_ADJUST_BOTH) {
            M_Adjust(1, events);
        }
        if (control.adjust == -1 || control.adjust == MENU_ADJUST_BOTH) {
            M_Adjust(-1, events);
        }
        choice.changed |= control.adjust != 0;
        if (control.cancel || control.chosen == 2) {
            Menu_Begin(MENU_PAGE_MAIN, 6, 4, 0, false);
        }
    } else if (page == MENU_PAGE_VERSUS) {
        if (control.chosen >= 0) {
            choice.action = M_VERSUS;
        }
    } else {
        if (control.chosen >= 0 && control.chosen < 4) {
            choice.action = m_MainActions[control.chosen];
        } else if (control.chosen == 4) {
            Menu_Begin(MENU_PAGE_OPTIONS, 3, 0, 0, false);
        } else if (control.chosen == 5) {
            choice.quit = true;
        }
        choice.quit |= control.cancel && choice.action == M_NONE;
    }
    return choice;
}

static M_EVENTS M_Step(const INPUT_FRAME *const input)
{
    M_EVENTS events = {};
    if (!Wait_Ready(&m_Opening.wait, false, 0)) {
        return events;
    }
    while (true) {
        switch (m_Opening.phase) {
        case OPENING_TITLE:
            if (!M_RevealUpdate()) {
                return events;
            }
            m_Opening.phase = OPENING_IDLE;
            break;
        case OPENING_IDLE:
            if (m_Opening.reveal) {
                M_Box(M_BOX_MAIN);
                break;
            }
            m_Opening.keys = input->single | input->players[0];
            events.sensed = true;
            Session_AdvanceSeed();
            if (++m_Opening.idle_frame > 520) {
                Session_BeginDemo();
                m_Opening.phase = OPENING_DEMO_FADE;
                m_Opening.edge = g_WaitVSync->edges;
                Wait_Cancel(&m_Opening.wait);
                Palette_BeginFade(&m_Opening.fade, PALETTE_BLACK_OUT, 1);
                return events;
            }
            m_Opening.reveal = m_Opening.keys != 0;
            M_Wait();
            return events;
        case OPENING_BOX: {
            const int16_t x = m_Opening.box_left;
            const bool shrinking = m_Opening.box_target == M_BOX_RETURN;
            const bool complete = shrinking //
                ? x < 280
                : m_Opening.box_target == M_BOX_MAIN //
                    ? x >= 288
                    : x >= 392;
            if (!complete) {
                M_Column(shrinking ? x + 8 : x);
                Draw_Pattern(&m_Opening.assets->window, 2, x, 256);
                m_Opening.box_left += shrinking ? -8 : 8;
                M_Wait();
                return events;
            }
            m_Opening.phase = OPENING_MENU;
            if (m_Opening.box_target == M_BOX_MAIN) {
                Menu_Begin(
                    MENU_PAGE_MAIN, 6, m_Opening.return_selection, 0,
                    m_Opening.initial_main);
                if (m_Opening.resumed_iteration) {
                    m_Opening.resumed_iteration = false;
                    m_Opening.drawn_page = MENU_PAGE_MAIN;
                    m_Opening.initialize_main = true;
                    M_FinishIteration();
                    return events;
                }
                M_Render();
                m_Opening.keys = input->single | input->players[0];
                events.sensed = true;
                m_Opening.sampled = true;
            } else if (m_Opening.box_target == M_BOX_VERSUS) {
                Menu_Begin(MENU_PAGE_VERSUS, 3, 0, 0, true);
                M_Render();
                m_Opening.keys = input->single | input->players[0];
                events.sensed = true;
                m_Opening.sampled = true;
            } else {
                M_Render();
            }
            break;
        }
        case OPENING_MENU: {
            const MENU_PAGE page = g_Menu->page;
            if (!m_Opening.sampled) {
                m_Opening.keys = input->single | input->players[0];
                events.sensed = true;
                m_Opening.sampled = true;
                if (page != m_Opening.drawn_page) {
                    M_Box(
                        page == MENU_PAGE_OPTIONS //
                            ? M_BOX_OPTIONS
                            : M_BOX_RETURN);
                    break;
                }
            }
            if (m_Opening.initialize_main) {
                m_Opening.initialize_main = false;
                M_Render();
            }
            Wait_Cancel(&m_Opening.wait);
            const M_CHOICE choice =
                M_Choose(page, Menu_Update(m_Opening.keys), &events);
            if (choice.changed && g_Menu->page == page) {
                M_Render();
            }
            if (choice.quit) {
                m_Opening.phase = OPENING_EXIT;
                M_FinishIteration();
                return events;
            }
            if (choice.action != M_NONE) {
                const int8_t selection = g_Menu->selection;
                Menu_End();
                if (page == MENU_PAGE_MAIN) {
                    m_Opening.return_selection = selection;
                }
                if (page == MENU_PAGE_MAIN && choice.action == M_VERSUS) {
                    Session_ResetCharacters();
                    M_Box(M_BOX_VERSUS);
                    break;
                }
                events.action = choice.action;
                events.versus_choice = (uint8_t)selection;
                m_Opening.phase = OPENING_HANDOFF;
                return events;
            }
            M_FinishIteration();
            return events;
        }
        case OPENING_DEMO_FADE:
            if (m_Opening.edge == g_WaitVSync->edges) {
                return events;
            }
            m_Opening.edge = g_WaitVSync->edges;
            if (Palette_FadeVSync(&m_Opening.fade)) {
                m_Opening.phase = OPENING_HANDOFF;
                events.action = M_DEMO;
            }
            return events;
        case OPENING_HANDOFF:
            return events;
        case OPENING_EXIT:
            events.quit = true;
            return events;
        }
    }
}

static void M_Run(void)
{
    int32_t music = g_Session->options.music;
    const M_EVENTS events = M_Step(g_Input);
    for (uint8_t i = 0; i < events.music_toggles; i++) {
        music = music == 0 ? 1 : 0;
        Audio_RestartMusic(music == 1);
    }
    if (events.sensed && events.action != M_DEMO && events.action != M_SCORES) {
        Input_Keep(g_Input, true);
    }
    if (events.quit) {
        Shell_RequestSaveSettings();
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (events.action == M_STORY) {
        Session_BeginStory();
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
    } else if (events.action == M_VERSUS) {
        ASSERT(Result_Ignore(Session_BeginVersus(events.versus_choice)));
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
    } else if (events.action == M_DEMO) {
        Scene_Notify(SCENE_EVENT_START);
    } else if (events.action == M_MUSIC) {
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
    } else if (events.action == M_SCORES) {
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Program_Enter(from);
    if (m_Started) {
        M_Return();
    } else {
        M_Start();
        m_Started = true;
    }
    return OK;
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Run,
};

static RESULT M_OpeningBegin(const SCENE from)
{
    Selection_Init();
    MusicRoom_Init();
    Program_Enter(from);
    Input_Reset();
    m_Started = false;
    const SESSION *const session = g_Session;
    if (session->mode >= SESSION_VERSUS_CPU && session->demo == 0) {
        ASSERT(Result_Ignore(
            Session_BeginVersus(session->mode - SESSION_VERSUS_CPU)));
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
    } else {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    return OK;
}

static void M_OpeningUpdate(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_OpeningBegin,
    .update = M_OpeningUpdate,
};
