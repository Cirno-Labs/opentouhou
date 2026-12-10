#include "th05/scenes/setup.h"

#include "th05/assets/state.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/scene.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    SETUP_FADE_IN,
    SETUP_CHOICE_DROP,
    SETUP_HELP_DROP,
    SETUP_RELEASE,
    SETUP_PRESS,
    SETUP_POST_PRESS,
    SETUP_HELP_ROLL,
    SETUP_CHOICE_ROLL,
    SETUP_BETWEEN,
    SETUP_FADE_OUT,
    SETUP_COMPLETE,
} SETUP_PHASE;

typedef struct {
    int16_t left;
    int16_t top;
    int16_t width;
    int16_t height;
} WINDOW;

static const WINDOW m_Caption = { 96, 80, 28, 2 };
static const WINDOW m_Choice = { 32, 128, 10, 4 };
static const WINDOW m_Help = { 192, 128, 25, 10 };

static struct {
    const SETUP_ASSETS *assets;
    FADE fade;
    WAIT wait;
    VSYNC_WAIT edge;
    SETUP_PHASE phase;
    uint8_t submenu;
    uint8_t selection;
    uint8_t row;
    int32_t bgm;
    int32_t sound_effects;
    bool bgm_committed;
    bool sound_effects_committed;
} m_Setup;

static void M_Restore(
    const WINDOW *const window, const int16_t top, const int16_t height)
{
    Video_CopyRect(
        1, window->left, top, window->width * 16, height, window->left, top);
}

static void M_Row(
    const WINDOW *const window, const int16_t top, const uint16_t left,
    const uint16_t middle, const uint16_t right)
{
    for (int16_t tile = 0; tile < window->width; tile++) {
        const uint16_t image = tile == 0 //
            ? left
            : tile == window->width - 1 //
                ? right
                : middle;
        Draw_Pattern(
            &m_Setup.assets->windows, image, window->left + tile * 16, top);
    }
}

static void M_Drop(const WINDOW *const window)
{
    const int16_t top = window->top + 16 + (m_Setup.row - 1) * 8;
    M_Restore(window, top, 16);
    for (int16_t tile = 0; tile < window->width; tile++) {
        const int16_t x = window->left + tile * 16;
        Draw_Pattern(
            &m_Setup.assets->windows,
            tile == 0 //
                ? 2
                : tile == window->width - 1 //
                    ? 4
                    : 0,
            x, top);
        Draw_Pattern(
            &m_Setup.assets->windows,
            tile == 0 //
                ? 6
                : tile == window->width - 1 //
                    ? 7
                    : 3,
            x, top + 8);
    }
    Wait_Delay(&m_Setup.wait, 1);
}

static void M_Roll(const WINDOW *const window)
{
    const int16_t top =
        window->top + (window->height - 1) * 16 - (m_Setup.row - 1) * 8;
    M_Restore(window, top + 8, 16);
    M_Row(window, top, 6, 3, 7);
    Wait_Delay(&m_Setup.wait, 1);
}

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color)
{
    Draw_Text(
        text->glyphs, text->count, left, top, color, 2, 16,
        g_Session->options.fix_bold_text);
}

static void M_Choice(const uint8_t mode, const uint8_t color)
{
    const uint8_t row = m_Setup.submenu == 0 //
        ? 2 - mode
        : mode == 1 //
            ? 0
            : mode == 2 //
                ? 1
                : 2;
    M_Text(
        &m_Setup.assets->choices[m_Setup.submenu][mode], 48, 136 + row * 16,
        color);
}

static void M_Submenu(void)
{
    m_Setup.selection = m_Setup.submenu == 0 ? 2 : 1;
    M_Restore(&m_Caption, m_Caption.top, 32);
    for (int16_t tile = 0; tile < m_Caption.width; tile++) {
        const int16_t x = m_Caption.left + tile * 16;
        Draw_Pattern(
            &m_Setup.assets->windows,
            tile == 0 //
                ? 5
                : tile == m_Caption.width - 1 //
                    ? 8
                    : 1,
            x, m_Caption.top);
        Draw_Pattern(
            &m_Setup.assets->windows,
            tile == 0 //
                ? 6
                : tile == m_Caption.width - 1 //
                    ? 7
                    : 3,
            x, m_Caption.top + 16);
    }
    M_Text(&m_Setup.assets->captions[m_Setup.submenu], 112, 88, 15);
    M_Row(&m_Choice, m_Choice.top, 5, 1, 8);
    m_Setup.row = 1;
    m_Setup.phase = SETUP_CHOICE_DROP;
    M_Drop(&m_Choice);
}

// Steps the wait for a key change: spins on release, sensing each tick
// once, then senses a press after each VSync edge, with no timeout.
static void M_InputWait(
    const SETUP_PHASE phase, const INPUT_SAMPLE *const sample)
{
    m_Setup.phase = phase;
    Input_KeepSample(sample);
    if (m_Setup.phase == SETUP_RELEASE) {
        if (g_Input->actions != 0) {
            return;
        }
        m_Setup.phase = SETUP_PRESS;
    } else if (g_Input->actions != 0) {
        m_Setup.phase = SETUP_POST_PRESS;
        Wait_Delay(&m_Setup.wait, 1);
        return;
    }
    Wait_BeginEdge(&m_Setup.edge);
}

static void M_Controls(const INPUT_SAMPLE *const sample)
{
    const uint16_t keys = g_Input->actions;
    if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
        m_Setup.phase = SETUP_HELP_ROLL;
        m_Setup.row = 1;
        M_Roll(&m_Help);
        return;
    }
    const uint16_t increment =
        m_Setup.submenu == 0 ? GAME_KEY_UP : GAME_KEY_DOWN;
    const uint16_t decrement =
        m_Setup.submenu == 0 ? GAME_KEY_DOWN : GAME_KEY_UP;
    if ((keys & increment) != 0) {
        M_Choice(m_Setup.selection, 0);
        m_Setup.selection = (m_Setup.selection + 1) % 3;
        M_Choice(m_Setup.selection, 15);
    }
    if ((keys & decrement) != 0) {
        M_Choice(m_Setup.selection, 0);
        m_Setup.selection = (m_Setup.selection + 2) % 3;
        M_Choice(m_Setup.selection, 15);
    }
    M_InputWait(SETUP_RELEASE, sample);
}

static RESULT M_Begin(const SCENE from)
{
    const SETUP_ASSETS *const assets = &g_Assets->opening.setup;
    ASSERT(m_Setup.assets == nullptr && assets->picture.pixels != nullptr);
    memset(&m_Setup, 0, sizeof(m_Setup));
    m_Setup.assets = assets;
    m_Setup.bgm = 2;
    m_Setup.sound_effects = 1;
    Palette_SetTone(0);
    if (assets->windows.has_palette) {
        Palette_Import(assets->windows.palette);
    }
    Video_AccessPage(1);
    Palette_Import(assets->picture.palette);
    Palette_Show();
    Draw_Picture(&assets->picture, 0, 0);
    Video_CopyPage(0);
    Fade_Begin(&m_Setup.fade, PALETTE_FADE_FROM_BLACK, 1);
    return OK;
}

static void M_Step(const INPUT_SAMPLE *const sample)
{
    if (m_Setup.phase == SETUP_FADE_IN) {
        if (Fade_Update(&m_Setup.fade)) {
            M_Submenu();
        }
    } else if (m_Setup.phase == SETUP_FADE_OUT) {
        if (Fade_Update(&m_Setup.fade)) {
            m_Setup.phase = SETUP_COMPLETE;
        }
    } else if (m_Setup.phase != SETUP_COMPLETE && Wait_Ready(&m_Setup.wait)) {
        switch (m_Setup.phase) {
        case SETUP_CHOICE_DROP:
            if (++m_Setup.row < m_Choice.height * 2 - 3) {
                M_Drop(&m_Choice);
            } else {
                for (uint8_t mode = 0; mode < 3; mode++) {
                    M_Choice(mode, mode == m_Setup.selection ? 15 : 0);
                }
                M_Row(&m_Help, m_Help.top, 5, 1, 8);
                m_Setup.row = 1;
                m_Setup.phase = SETUP_HELP_DROP;
                M_Drop(&m_Help);
            }
            break;
        case SETUP_HELP_DROP:
            if (++m_Setup.row < m_Help.height * 2 - 3) {
                M_Drop(&m_Help);
            } else {
                for (uint8_t line = 0; line < 9; line++) {
                    M_Text(
                        &m_Setup.assets->help[m_Setup.submenu][line], 208,
                        136 + line * 16, 15);
                }
                M_InputWait(SETUP_RELEASE, sample);
            }
            break;
        case SETUP_RELEASE:
            M_InputWait(SETUP_RELEASE, sample);
            break;
        case SETUP_PRESS:
            if (Wait_EdgeReady(&m_Setup.edge)) {
                M_InputWait(SETUP_PRESS, sample);
            }
            break;
        case SETUP_POST_PRESS:
            M_Controls(sample);
            break;
        case SETUP_HELP_ROLL:
            if (++m_Setup.row < m_Help.height * 2 - 2) {
                M_Roll(&m_Help);
            } else {
                m_Setup.row = 1;
                m_Setup.phase = SETUP_CHOICE_ROLL;
                M_Roll(&m_Choice);
            }
            break;
        case SETUP_CHOICE_ROLL:
            if (++m_Setup.row < m_Choice.height * 2 - 2) {
                M_Roll(&m_Choice);
            } else if (m_Setup.submenu == 0) {
                m_Setup.bgm = m_Setup.selection;
                m_Setup.bgm_committed = true;
                m_Setup.phase = SETUP_BETWEEN;
                Wait_Delay(&m_Setup.wait, 1);
            } else {
                m_Setup.sound_effects = m_Setup.selection;
                m_Setup.sound_effects_committed = true;
                m_Setup.phase = SETUP_FADE_OUT;
                Fade_Begin(&m_Setup.fade, PALETTE_FADE_TO_BLACK, 1);
            }
            break;
        case SETUP_BETWEEN:
            Video_CopyPage(0);
            m_Setup.submenu = 1;
            M_Submenu();
            break;
        default:
            ASSERT(false);
        }
    }
}

static void M_Commit(void)
{
    const bool complete = m_Setup.phase == SETUP_COMPLETE;
    SETTINGS settings = g_Session->options;
    if (m_Setup.bgm_committed) {
        settings.bgm = m_Setup.bgm;
    }
    if (m_Setup.sound_effects_committed) {
        settings.sound_effects = m_Setup.sound_effects;
    }
    if (complete) {
        settings.rank = 1;
        settings.setup_complete = true;
    }
    Session_ApplyOptions(&settings);
    Settings_Set(&settings);
}

static void M_Update(void)
{
    ASSERT(m_Setup.assets != nullptr);
    M_Step(g_InputSample);
    M_Commit();
    if (m_Setup.phase == SETUP_COMPLETE) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static void M_End(const SCENE next)
{
    memset(&m_Setup, 0, sizeof(m_Setup));
}

const SCENE_STRATEGY g_SceneSetup = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
