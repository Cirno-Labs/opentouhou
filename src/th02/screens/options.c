#include "th02/screens/options.h"

#include "th02/audio.h"
#include "th02/display/video.h"
#include "th02/input.h"

#include "core/base/assert.h"

#include <string.h>

static const char *const m_Labels[] = {
    "RANK",
    "MUSIC",
    "PLAYER",
    "BOMB",
};

static const char m_Reset[] = "RESET";
static const char m_Quit[] = "QUIT";
static const char *const m_Modes[] = {
    "OFF ",
    " FM ",
    "MIDI",
};

typedef struct {
    const OPTIONS_CONTEXT *context;
    bool initialized;
    bool input_allowed;
} OPTIONS;

static OPTIONS m_Options;

static void M_TextShadow(
    const OPTIONS_TEXT *const reduction, const size_t text, const int16_t x,
    const int16_t y)
{
    const OPTIONS_TEXT *const cached = &reduction[text];
    Draw_Text(cached->glyphs, cached->count, x, y, 0);
}

static void M_Value(
    const GAIJI *const glyphs, const int16_t selection, const char *const value,
    const int16_t length, const int16_t excess, const uint16_t attribute)
{
    const int16_t x = 400 - length * 8;
    const int16_t y = 256 + selection * 16;
    const TEXT_GAIJI text = Text_ToGaiji(value);
    Text_PutGaijiString(x / 8, y / 16, text.glyphs, attribute);
    ASSERT(g_DrawGrcg->mode == 0);
    Video_RestoreRect16(x, y + 4, length * 16 + excess, 16);
    Draw_GaijiString(glyphs, x + 4, y + 4, 16, text.glyphs, 0);
}

static void M_InitRender(
    const GAIJI *const glyphs, const OPTIONS_TEXT text[3],
    TRAM_CONSOLE *const console, const uint8_t clear_attribute)
{
    Menu_Clear(console, clear_attribute);
    Video_ShowPage(1);
    Draw_ChargerDisable();
    Video_CopyPage(0);
    for (size_t i = 0; i < 4; i++) {
        Draw_GaijiString(
            glyphs, 196, 260 + i * 16, 16, Text_ToGaiji(m_Labels[i]).glyphs, 0);
    }
    M_TextShadow(text, 0, 196, 324);
    Draw_GaijiString(glyphs, 284, 340, 16, Text_ToGaiji(m_Reset).glyphs, 0);
    Draw_GaijiString(glyphs, 292, 372, 16, Text_ToGaiji(m_Quit).glyphs, 0);
    Video_ShowPage(0);
}

static void M_PutRender(
    const SETTINGS *const settings, const GAIJI *const glyphs,
    const OPTIONS_TEXT reduction[3], const int8_t selection,
    const uint16_t attribute)
{
    if (selection >= 0 && selection < 4) {
        Text_PutGaijiString(
            24, 16 + selection, Text_ToGaiji(m_Labels[selection]).glyphs,
            attribute);
        if (selection == 0) {
            M_Value(
                glyphs, 0, Menu_GetDifficultyName(settings->difficulty), 8, 0,
                attribute);
        } else if (selection == 1) {
            ASSERT(settings->music >= 0 && settings->music < 3);
            M_Value(glyphs, 1, m_Modes[settings->music], 3, 16, attribute);
        } else {
            const int32_t digit =
                selection == 2 ? settings->lives + 1 : settings->bombs;
            ASSERT(digit >= 0 && digit <= 5);
            Text_PutGaiji(49, 16 + selection, GAIJI_DIGIT_0 + digit, attribute);
            ASSERT(g_DrawGrcg->mode == 0);
            Video_RestoreRect16(392, 260 + selection * 16, 32, 16);
            Draw_Gaiji(
                glyphs, 396, 260 + selection * 16, GAIJI_DIGIT_0 + digit, 0,
                false);
        }
    } else if (selection == 4) {
        const size_t value = settings->reduce_effects ? 2 : 1;
        Text_PutText(24, 20, &reduction[0].cells, UINT16_MAX, attribute);
        Text_PutText(45, 20, &reduction[value].cells, UINT16_MAX, attribute);
        ASSERT(g_DrawGrcg->mode == 0);
        Video_RestoreRect16(360, 324, 128, 16);
        M_TextShadow(reduction, value, 364, 324);
    } else if (selection == 5) {
        Text_PutGaijiString(35, 21, Text_ToGaiji(m_Reset).glyphs, attribute);
    } else if (selection == 6) {
        Text_PutGaijiString(36, 23, Text_ToGaiji(m_Quit).glyphs, attribute);
    }
}

static void M_Put(const int8_t selection, const uint16_t attribute)
{
    if (m_Options.context->assets != nullptr
        && m_Options.context->text != nullptr) {
        M_PutRender(
            m_Options.context->settings, m_Options.context->assets->glyphs,
            m_Options.context->text, selection, attribute);
    }
}

static void M_Restart(void)
{
    Audio_RestartMusic(
        m_Options.context->settings->music != SETTINGS_MUSIC_OFF);
}

static int32_t M_Ring(
    const int32_t value, const int32_t maximum, const int32_t direction)
{
    const int32_t next = value + direction;
    return next < 0 ? maximum : next > maximum ? 0 : next;
}

static void M_Change(const int32_t direction)
{
    const int8_t selection = m_Options.context->nav->selection;
    SETTINGS *const settings = m_Options.context->settings;
    M_Put(selection, TRAM_YELLOW);
    switch (selection) {
    case 0:
        settings->difficulty = M_Ring(settings->difficulty, 3, direction);
        break;
    case 1:
        settings->music = M_Ring(settings->music, 2, direction);
        M_Restart();
        break;
    case 2:
        settings->lives = M_Ring(settings->lives, 4, direction);
        break;
    case 3:
        settings->bombs = M_Ring(settings->bombs, 3, direction);
        break;
    case 4:
        m_Options.context->session->reduce_effects =
            !m_Options.context->session->reduce_effects;
        settings->reduce_effects = m_Options.context->session->reduce_effects;
        break;
    }
    M_Put(selection, TRAM_WHITE);
}

static void M_Reset(void)
{
    SETTINGS *const settings = m_Options.context->settings;
    SESSION *const session = m_Options.context->session;
    settings->difficulty = SETTINGS_DIFFICULTY_NORMAL;
    settings->music = SETTINGS_MUSIC_FM;
    M_Restart();
    settings->lives = 2;
    settings->bombs = 3;
    session->unused_2 = 1;
    session->reduce_effects = false;
    settings->reduce_effects = false;
    for (int8_t i = 0; i < 5; i++) {
        M_Put(i, TRAM_YELLOW);
    }
}

static OPTIONS_EVENTS M_Report(OPTIONS_EVENTS events)
{
    events.sample.ready = m_Options.initialized;
    events.sample.input = m_Options.input_allowed;
    return events;
}

static void M_Quit(void)
{
    m_Options.context->nav->selection = 3;
    m_Options.context->nav->in_option = false;
    m_Options.initialized = false;
}

void Options_Init(void)
{
    memset(&m_Options, 0, sizeof(m_Options));
}

void Options_Begin(const OPTIONS_CONTEXT *const context)
{
    memset(&m_Options, 0, sizeof(m_Options));
    m_Options.context = context;
}

OPTIONS_EVENTS Options_Update(const uint16_t keys)
{
    OPTIONS_EVENTS events = {};
    MENU_NAV *const nav = m_Options.context->nav;
    if (!nav->in_option) {
        return M_Report(events);
    }
    if (!m_Options.initialized) {
        m_Options.initialized = true;
        m_Options.input_allowed = false;
        if (m_Options.context->assets != nullptr
            && m_Options.context->text != nullptr) {
            M_InitRender(
                m_Options.context->assets->glyphs, m_Options.context->text,
                m_Options.context->console, m_Options.context->clear_attribute);
        }
        for (int8_t i = 0; i < 7; i++) {
            M_Put(i, nav->selection == i ? TRAM_WHITE : TRAM_YELLOW);
        }
    }
    if (keys == 0) {
        m_Options.input_allowed = true;
    }
    if (m_Options.input_allowed) {
        if ((keys & GAME_KEY_UP) != 0) {
            M_Put(nav->selection, TRAM_YELLOW);
            Menu_Move(nav, 6, -1);
            M_Put(nav->selection, TRAM_WHITE);
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            M_Put(nav->selection, TRAM_YELLOW);
            Menu_Move(nav, 6, 1);
            M_Put(nav->selection, TRAM_WHITE);
        }
        if ((keys & GAME_KEY_RIGHT) != 0) {
            M_Change(1);
        }
        if ((keys & GAME_KEY_LEFT) != 0) {
            M_Change(-1);
        }
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            if (nav->selection == 5) {
                M_Reset();
            } else if (nav->selection == 6) {
                M_Quit();
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            M_Quit();
        }
        if (keys != 0) {
            m_Options.input_allowed = false;
        }
    }
    m_Options.context->session->frame =
        (int32_t)((uint32_t)m_Options.context->session->frame + 1u);
    *m_Options.context->idle_frame =
        (uint16_t)(*m_Options.context->idle_frame + 1u);
    events.wait_frame = true;
    events.return_main = !nav->in_option;
    return M_Report(events);
}

// The options menu's three reduce-effects labels from OP.EXE.
static const char *const m_Reduction[] = {
    "演出",
    "　通常  ",
    "一部軽減",
};

RESULT Options_Load(
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    OPTIONS_TEXT out[3])
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Reduction); i++) {
        MUST(Fonts_LoadText(font, m_Reduction[i], allocator, &out[i]));
    }
    return OK;
}
