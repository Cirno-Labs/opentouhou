#include "th03/screens/opening.h"

#include "th03/display/draw.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include "core/base/assert.h"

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
    M_BOX_MAIN,
    M_BOX_OPTIONS,
    M_BOX_VERSUS,
    M_BOX_RETURN,
} BOX_TARGET;

typedef struct {
    const OPENING_ASSETS *assets;
    SESSION *session;
    WAIT_CLOCK *clock;
    WAIT wait;
    OPENING_VIEW view;
    MAIN_MENU_KIND drawn_kind;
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
static const LABEL m_Labels[] = {
    { "Start", { { 0x30, 3, false } } },
    { "VS Start", { { 0x33, 6, false } } },
    { "Music room", { { 0x41, 7, false } } },
    { "HiScore", { { 0x82, 5, false } } },
    { "Option", { { 0x3d, 4, false } } },
    { "Quit", { { 0x48, 3, false } } },
    { "Rank", { { 0x6e, 3, false } } },
    { "Music", { { 0x4b, 4, false } } },
    { "KeyConfig", { { 0x5c, 6, false } } },
    { "Easy", { { 0x71, 3, false } } },
    { "Normal", { { 0x74, 4, false } } },
    { "Hard", { { 0x78, 3, false } } },
    { "Lunatic", { { 0x7b, 4, false } } },
    { "  off   ",
      { { 0xcf, 2, true }, { 0x5a, 2, false }, { 0xcf, 3, true } } },
    { " FM(86)  ",
      { { 0xcf, 1, true }, { 0x4f, 4, false }, { 0xcf, 2, true } } },
    { "MIDI(SC-88)", { { 0x53, 7, false } } },
    { "Key vs Key",
      { { 0x68, 2, false }, { 0x6c, 2, false }, { 0x68, 2, false } } },
    { "Joy vs Key",
      { { 0x6a, 2, false }, { 0x6c, 2, false }, { 0x68, 2, false } } },
    { "Key vs Joy",
      { { 0x68, 2, false }, { 0x6c, 2, false }, { 0x6a, 2, false } } },
    { "1P vs CPU", { { 0x88, 4, false }, { 0x8c, 4, false } } },
    { "1P vs 2P", { { 0x88, 4, false }, { 0x96, 4, false } } },
    { "CPU vs CPU", { { 0x92, 4, false }, { 0x8c, 4, false } } },
};

static void M_Wait(void)
{
    Wait_Delay(&m_Opening.wait, m_Opening.clock, 1);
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
    const MAIN_MENU_VIEW menu = MainMenu_GetView();
    Text_Clear(TEXT_WHITE);
    if (menu.kind == MAIN_MENU_MAIN) {
        static const char *const items[] = { "Start",      "VS Start",
                                             "Music room", "HiScore",
                                             "Option",     "Quit" };
        for (uint8_t i = 0; i < ARRAY_SIZE(items); i++) {
            M_Centered(
                items[i], 228, i, i == 0 ? 0 : -1,
                menu.selection == i ? TEXT_WHITE : TEXT_BLACK);
        }
    } else if (menu.kind == MAIN_MENU_OPTIONS) {
        static const char *const ranks[] = { "Easy", "Normal", "Hard",
                                             "Lunatic" };
        static const char *const keys[] = { "Key vs Key", "Joy vs Key",
                                            "Key vs Joy" };
        static const char *const music[] = { "  off   ", " FM(86)  ",
                                             "MIDI(SC-88)" };
        const SETTINGS *const settings = &m_Opening.session->options;
        M_Centered(
            "Rank", 228, 0, 0, menu.selection == 0 ? TEXT_WHITE : TEXT_BLACK);
        for (uint8_t i = 0; i < 8; i++) {
            Text_PutGlyph(37 + i, 17, &m_Opening.assets->space, TEXT_WHITE);
        }
        M_Centered(
            ranks[settings->rank], 340, 0, 1,
            menu.selection == 0 ? TEXT_WHITE : TEXT_BLACK);
        M_Centered(
            "Music", 228, 2, -1, menu.selection == 1 ? TEXT_WHITE : TEXT_BLACK);
        M_Text(
            M_Label(music[settings->music]), 35, 19,
            menu.selection == 1 ? TEXT_WHITE : TEXT_BLACK);
        M_Centered(
            "KeyConfig", 228, 4, -1,
            menu.selection == 2 ? TEXT_WHITE : TEXT_BLACK);
        M_Centered(
            keys[settings->keys], 340, 4, -1,
            menu.selection == 2 ? TEXT_WHITE : TEXT_BLACK);
        M_Centered(
            "Quit", 280, 5, 0, menu.selection == 3 ? TEXT_WHITE : TEXT_BLACK);
    } else {
        static const char *const items[] = { "1P vs CPU", "1P vs 2P",
                                             "CPU vs CPU" };
        for (uint8_t i = 0; i < ARRAY_SIZE(items); i++) {
            M_Centered(
                items[i], 280, i + 1, 0,
                menu.selection == i ? TEXT_WHITE : TEXT_BLACK);
        }
    }
    m_Opening.drawn_kind = menu.kind;
}

static void M_Column(const int16_t left)
{
    Video_AccessPage(0);
    Video_CopyRect(1, left, 256, 16, 144, left, 256);
}

static void M_Box(const BOX_TARGET target)
{
    m_Opening.box_target = target;
    m_Opening.view.phase = OPENING_BOX;
    if (target == M_BOX_MAIN) {
        Video_AccessPage(0);
        Draw_Pattern(&m_Opening.assets->window, 0, 160, 256);
        m_Opening.view.box_left = 176;
    } else {
        Text_Clear(TEXT_WHITE);
        m_Opening.view.box_left = target == M_BOX_RETURN ? 384 : 288;
    }
}

static void M_FinishIteration(void)
{
    m_Opening.sampled = false;
    if (MainMenu_GetView().kind != MAIN_MENU_VERSUS) {
        m_Opening.session->seed++;
    }
    M_Wait();
}

void Opening_Begin(
    const OPENING_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock)
{
    memset(&m_Opening, 0, sizeof(m_Opening));
    m_Opening.assets = assets;
    m_Opening.session = session;
    m_Opening.clock = clock;
    m_Opening.initial_main = true;
    MainMenu_Begin(MAIN_MENU_MAIN, 0, false);
    Title_Begin(assets, session, clock);
}

void Opening_Return(void)
{
    m_Opening.view.phase = OPENING_TITLE;
    m_Opening.view.idle_frame = 0;
    m_Opening.reveal = false;
    m_Opening.initial_main = false;
    m_Opening.resumed_iteration = true;
    m_Opening.sampled = false;
    Wait_Cancel(&m_Opening.wait);
    Title_BeginReturn(m_Opening.assets, m_Opening.clock);
}

OPENING_VIEW Opening_GetView(void)
{
    OPENING_VIEW view = m_Opening.view;
    view.menu = MainMenu_GetView();
    view.title = Title_GetView();
    return view;
}

OPENING_EVENTS Opening_Update(
    const INPUT_FRAME *const input, const bool music_available)
{
    OPENING_EVENTS events = {};
    if (!Wait_Ready(&m_Opening.wait, m_Opening.clock, false, 0)) {
        return events;
    }
    while (true) {
        switch (m_Opening.view.phase) {
        case OPENING_TITLE:
            if (!Title_Update()) {
                return events;
            }
            m_Opening.view.phase = OPENING_IDLE;
            break;
        case OPENING_IDLE:
            if (m_Opening.reveal) {
                M_Box(M_BOX_MAIN);
                break;
            }
            m_Opening.keys = input->single | input->players[0];
            events.sensed = true;
            m_Opening.session->seed++;
            if (++m_Opening.view.idle_frame > 520) {
                m_Opening.view.phase = OPENING_HANDOFF;
                events.action = OPENING_DEMO;
                return events;
            }
            m_Opening.reveal = m_Opening.keys != 0;
            M_Wait();
            return events;
        case OPENING_BOX: {
            const int16_t x = m_Opening.view.box_left;
            const bool shrinking = m_Opening.box_target == M_BOX_RETURN;
            const bool complete = shrinking          ? x < 280
                : m_Opening.box_target == M_BOX_MAIN ? x >= 288
                                                     : x >= 392;
            if (!complete) {
                M_Column(shrinking ? x + 8 : x);
                Draw_Pattern(&m_Opening.assets->window, 2, x, 256);
                m_Opening.view.box_left += shrinking ? -8 : 8;
                M_Wait();
                return events;
            }
            m_Opening.view.phase = OPENING_MENU;
            if (m_Opening.box_target == M_BOX_MAIN) {
                MainMenu_Begin(
                    MAIN_MENU_MAIN, m_Opening.return_selection,
                    m_Opening.initial_main);
                if (m_Opening.resumed_iteration) {
                    m_Opening.resumed_iteration = false;
                    m_Opening.drawn_kind = MAIN_MENU_MAIN;
                    m_Opening.initialize_main = true;
                    M_FinishIteration();
                    return events;
                }
                M_Render();
                m_Opening.keys = input->single | input->players[0];
                events.sensed = true;
                m_Opening.sampled = true;
            } else if (m_Opening.box_target == M_BOX_VERSUS) {
                MainMenu_Begin(MAIN_MENU_VERSUS, 0, true);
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
            const MAIN_MENU_VIEW menu = MainMenu_GetView();
            if (!m_Opening.sampled) {
                m_Opening.keys = input->single | input->players[0];
                events.sensed = true;
                m_Opening.sampled = true;
                if (menu.kind != m_Opening.drawn_kind) {
                    M_Box(
                        menu.kind == MAIN_MENU_OPTIONS ? M_BOX_OPTIONS
                                                       : M_BOX_RETURN);
                    break;
                }
            }
            if (m_Opening.initialize_main) {
                m_Opening.initialize_main = false;
                M_Render();
            }
            Wait_Cancel(&m_Opening.wait);
            const MAIN_MENU_EVENTS control = MainMenu_Update(
                m_Opening.keys, m_Opening.session, music_available);
            events.music_toggles += control.music_toggles;
            if (control.changed && !control.menu_changed) {
                M_Render();
            }
            if (control.quit) {
                m_Opening.view.phase = OPENING_EXIT;
                M_FinishIteration();
                return events;
            }
            if (control.action != MAIN_MENU_NONE) {
                if (menu.kind == MAIN_MENU_MAIN) {
                    m_Opening.return_selection = MainMenu_GetView().selection;
                }
                if (control.action == MAIN_MENU_VS) {
                    m_Opening.session->paletted[0] =
                        m_Opening.session->paletted[1] = 1;
                    M_Box(M_BOX_VERSUS);
                    break;
                }
                static const OPENING_ACTION actions[] = {
                    [MAIN_MENU_STORY] = OPENING_STORY,
                    [MAIN_MENU_MUSIC] = OPENING_MUSIC,
                    [MAIN_MENU_SCORES] = OPENING_SCORES,
                    [MAIN_MENU_VS_START] = OPENING_VERSUS,
                };
                events.action = actions[control.action];
                events.versus_choice = (uint8_t)MainMenu_GetView().selection;
                m_Opening.view.phase = OPENING_HANDOFF;
                return events;
            }
            M_FinishIteration();
            return events;
        }
        case OPENING_HANDOFF:
            return events;
        case OPENING_EXIT:
            events.quit = true;
            return events;
        }
    }
}
