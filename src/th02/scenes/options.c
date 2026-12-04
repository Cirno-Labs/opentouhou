#include "th02/scenes/options.h"

#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/menu.h"
#include "th02/program.h"
#include "th02/scenes/title.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/arena.h"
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
    bool initialized;
    bool input_allowed;
} OPTIONS;

static OPTIONS m_Options;

// Holds the frame wait between steps.
static WAIT m_Wait;

static void M_TextShadow(
    const FONTS_TEXT *const reduction, const size_t text, const int16_t x,
    const int16_t y)
{
    const FONTS_TEXT *const cached = &reduction[text];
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
    const GAIJI *const glyphs, const FONTS_TEXT text[3],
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
    const FONTS_TEXT reduction[3], const int8_t selection,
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
    M_PutRender(
        &g_Settings, g_Program.assets.title.menu.glyphs,
        g_Program.assets.options.reduction, selection, attribute);
}

static void M_Restart(void)
{
    Audio_RestartMusic(g_Settings.music != SETTINGS_MUSIC_OFF);
}

static int32_t M_Ring(
    const int32_t value, const int32_t maximum, const int32_t direction)
{
    const int32_t next = value + direction;
    return next < 0 ? maximum : next > maximum ? 0 : next;
}

static void M_Change(const int32_t direction)
{
    const int8_t selection = Title_GetNav()->selection;
    SETTINGS *const settings = &g_Settings;
    SESSION *const session = &g_Program.run.session;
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
        session->reduce_effects = !session->reduce_effects;
        settings->reduce_effects = session->reduce_effects;
        break;
    }
    M_Put(selection, TRAM_WHITE);
}

static void M_Reset(void)
{
    SETTINGS *const settings = &g_Settings;
    SESSION *const session = &g_Program.run.session;
    settings->difficulty = DIFFICULTY_NORMAL;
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

// Ends the menu on Quit: the main menu resumes at its OPTION item.
static void M_Quit(MENU_NAV *const nav)
{
    nav->selection = 3;
    nav->in_option = false;
    m_Options.initialized = false;
}

// Runs one frame for keys; returns whether the menu quit.
static bool M_Step(const uint16_t keys)
{
    MENU_NAV *const nav = Title_GetNav();
    if (!m_Options.initialized) {
        m_Options.initialized = true;
        m_Options.input_allowed = false;
        TRAM_CONSOLE *const console = &g_Program.display.console;
        M_InitRender(
            g_Program.assets.title.menu.glyphs,
            g_Program.assets.options.reduction, console, console->attribute);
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
                M_Quit(nav);
            }
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            M_Quit(nav);
        }
        if (keys != 0) {
            m_Options.input_allowed = false;
        }
    }
    SESSION *const session = &g_Program.run.session;
    session->frame = (int32_t)((uint32_t)session->frame + 1u);
    nav->idle_frame = (uint16_t)(nav->idle_frame + 1u);
    return !nav->in_option;
}

static void M_Clear(void)
{
    memset(&m_Options, 0, sizeof(m_Options));
}

OPTIONS_SAMPLE Options_GetSample(void)
{
    return (OPTIONS_SAMPLE) {
        .ready = m_Options.initialized,
        .input = m_Options.input_allowed,
    };
}

// Waits out the main menu's frame first, as the menu ran the options
// within its own loop.
static RESULT M_Begin(SCENE)
{
    memset(&m_Wait, 0, sizeof(m_Wait));
    Wait_Delay(&m_Wait, 1);
    return OK;
}

static void M_Update(void)
{
    if (!Wait_Ready(&m_Wait, nullptr, 0)) {
        return;
    }
    Wait_Cancel(&m_Wait);
    if (M_Step(Input_Sense(g_Input))) {
        Scene_Pop();
    } else {
        Wait_Delay(&m_Wait, 1);
    }
}

static const char *const m_Reduction[] = {
    "演出",
    "　通常  ",
    "一部軽減",
};

// Loads the three reduce-effects labels.
static RESULT M_Load(
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    OPTIONS_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Reduction); i++) {
        MUST(Fonts_LoadText(
            font, m_Reduction[i], allocator, &assets->reduction[i]));
    }
    return OK;
}

static RESULT M_Init(void)
{
    M_Clear();
    const FONTS_GLYPH_LOADER font =
        Fonts_GetGlyphLoader(&g_Program.display.font);
    return M_Load(
        &font, Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.options);
}

const SCENE_STRATEGY g_SceneOptions = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
