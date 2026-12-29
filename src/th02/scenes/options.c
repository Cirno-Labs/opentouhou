#include "th02/scenes/options.h"

#include "th02/assets/state.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/settings.h"
#include "th02/strings.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "pc98/zun/menu.h"
#include "pc98/zun/palette.h"

#include <string.h>

static const STRING m_Labels[] = {
    STRING_OPTION_RANK,
    STRING_OPTION_MUSIC,
    STRING_OPTION_PLAYER,
    STRING_OPTION_BOMB,
};

static const STRING m_Difficulties[] = {
    STRING_OPTION_DIFFICULTY_EASY,
    STRING_OPTION_DIFFICULTY_NORMAL,
    STRING_OPTION_DIFFICULTY_HARD,
    STRING_OPTION_DIFFICULTY_LUNATIC,
};

static const STRING m_Modes[] = {
    STRING_OPTION_MUSIC_OFF,
    STRING_OPTION_MUSIC_FM,
    STRING_OPTION_MUSIC_MIDI,
};

static const STRING m_Reduction[] = {
    STRING_OPTION_EFFECTS,
    STRING_OPTION_EFFECTS_NORMAL,
    STRING_OPTION_EFFECTS_REDUCED,
};

static WAIT m_Wait;

// Whether the effects row draws in gaiji letters, set by M_InitRender.
static bool m_GaijiReduction;

// The original sets the effects row in kanji with the text font. A
// translation that spells it in gaiji letters draws it like the other rows.
static bool M_GaijiReduction(void)
{
    for (size_t i = 0; i < 3; i++) {
        if (!Text_IsGaijiLabel(g_Strings[m_Reduction[i]])) {
            return false;
        }
    }
    return true;
}

static void M_TextShadow(
    const FONTS_TEXT *const reduction, const size_t text, const int16_t x,
    const int16_t y)
{
    const FONTS_TEXT *const cached = &reduction[text];
    Draw_Text(
        cached->glyphs, cached->count, x, y, 0, g_Settings->fix_bold_text);
}

static void M_Value(
    const TEXT_GLYPH *const glyphs, const int16_t selection,
    const char *const value, const int16_t length, const int16_t excess,
    const uint16_t attribute)
{
    const int16_t x = 400 - length * 8;
    const int16_t y = 256 + selection * 16;
    Text_PutLabel(x / 8, y / 16, value, attribute);
    Video_RestoreRect16(x, y + 4, length * 16 + excess, 16);
    Draw_Label(glyphs, x + 4, y + 4, 16, value, 0);
}

static void M_InitRender(
    const TEXT_GLYPH *const glyphs, const FONTS_TEXT text[3])
{
    Text_ClearConsole();
    Video_ShowPage(1);
    Video_CopyPage(0);
    m_GaijiReduction = M_GaijiReduction();
    for (size_t i = 0; i < 4; i++) {
        Draw_Label(glyphs, 196, 260 + i * 16, 16, g_Strings[m_Labels[i]], 0);
    }
    if (m_GaijiReduction) {
        Draw_Label(glyphs, 196, 324, 16, g_Strings[STRING_OPTION_EFFECTS], 0);
    } else {
        M_TextShadow(text, 0, 196, 324);
    }
    Draw_Label(glyphs, 284, 340, 16, g_Strings[STRING_OPTION_RESET], 0);
    Draw_Label(glyphs, 292, 372, 16, g_Strings[STRING_OPTION_QUIT], 0);
    Video_ShowPage(0);
}

static void M_PutRender(
    const SETTINGS *const settings, const TEXT_GLYPH *const glyphs,
    const FONTS_TEXT reduction[3], const int8_t selection,
    const uint16_t attribute)
{
    if (selection >= 0 && selection < 4) {
        Text_PutLabel(
            24, 16 + selection, g_Strings[m_Labels[selection]], attribute);
        if (selection == 0) {
            const STRING difficulty = m_Difficulties[settings->difficulty];
            M_Value(glyphs, 0, g_Strings[difficulty], 8, 0, attribute);
        } else if (selection == 1) {
            ASSERT(settings->music >= 0 && settings->music < 3);
            const STRING mode = m_Modes[settings->music];
            M_Value(glyphs, 1, g_Strings[mode], 3, 16, attribute);
        } else {
            const int32_t digit =
                selection == 2 ? settings->lives + 1 : settings->bombs;
            ASSERT(digit >= 0 && digit <= 5);
            Text_PutGaiji(49, 16 + selection, GAIJI_DIGIT_0 + digit, attribute);
            Video_RestoreRect16(392, 260 + selection * 16, 32, 16);
            Draw_Gaiji(
                glyphs, 396, 260 + selection * 16, GAIJI_DIGIT_0 + digit, 0,
                false);
        }
    } else if (selection == 4) {
        const size_t value = settings->reduce_effects ? 2 : 1;
        if (m_GaijiReduction) {
            const char *const label = g_Strings[STRING_OPTION_EFFECTS];
            Text_PutLabel(24, 20, label, attribute);
            const char *const mode = g_Strings[m_Reduction[value]];
            M_Value(glyphs, 4, mode, 8, 0, attribute);
            return;
        }
        Text_PutText(24, 20, &reduction[0].tram, UINT16_MAX, attribute);
        Text_PutText(45, 20, &reduction[value].tram, UINT16_MAX, attribute);
        Video_RestoreRect16(360, 324, 128, 16);
        M_TextShadow(reduction, value, 364, 324);
    } else if (selection == 5) {
        Text_PutLabel(35, 21, g_Strings[STRING_OPTION_RESET], attribute);
    } else if (selection == 6) {
        Text_PutLabel(36, 23, g_Strings[STRING_OPTION_QUIT], attribute);
    }
}

static void M_Put(const int8_t selection, const uint16_t attribute)
{
    M_PutRender(
        g_Settings, g_Assets->title.glyphs, g_Assets->options.reduction,
        selection, attribute);
}

static void M_Restart(void)
{
    Audio_RestartMusic(g_Settings->music != SETTINGS_MUSIC_OFF);
}

static int32_t M_Ring(
    const int32_t value, const int32_t maximum, const int32_t direction)
{
    const int32_t next = value + direction;
    return next < 0 ? maximum : next > maximum ? 0 : next;
}

static void M_Change(const int32_t direction)
{
    const int8_t selection = g_Menu->selection;
    SETTINGS settings = *g_Settings;
    M_Put(selection, TEXT_YELLOW);
    switch (selection) {
    case 0:
        settings.difficulty = M_Ring(settings.difficulty, 3, direction);
        break;
    case 1:
        settings.music = M_Ring(settings.music, 2, direction);
        break;
    case 2:
        settings.lives = M_Ring(settings.lives, 4, direction);
        break;
    case 3:
        settings.bombs = M_Ring(settings.bombs, 3, direction);
        break;
    case 4:
        Session_SetReduceEffects(!g_Session->reduce_effects);
        settings.reduce_effects = g_Session->reduce_effects;
        break;
    }
    Settings_Set(&settings);
    if (selection == 1) {
        M_Restart();
    }
    M_Put(selection, TEXT_WHITE);
}

static void M_Reset(void)
{
    SETTINGS settings = *g_Settings;
    settings.difficulty = DIFFICULTY_NORMAL;
    settings.music = SETTINGS_MUSIC_FM;
    settings.lives = 2;
    settings.bombs = 3;
    settings.reduce_effects = false;
    Settings_Set(&settings);
    M_Restart();
    Session_ResetOptions();
    for (int8_t i = 0; i < 5; i++) {
        M_Put(i, TEXT_YELLOW);
    }
}

static bool M_Step(const uint16_t keys)
{
    const MENU_EVENTS menu = Menu_Update(keys);
    const int8_t selection = g_Menu->selection;
    if (menu.redraw) {
        M_InitRender(g_Assets->title.glyphs, g_Assets->options.reduction);
        for (int8_t i = 0; i < 7; i++) {
            M_Put(i, selection == i ? TEXT_WHITE : TEXT_YELLOW);
        }
    }
    if (menu.moved_from >= 0) {
        M_Put(menu.moved_from, TEXT_YELLOW);
        M_Put(selection, TEXT_WHITE);
    }
    if (menu.adjust == 1 || menu.adjust == MENU_ADJUST_BOTH) {
        M_Change(1);
    }
    if (menu.adjust == -1 || menu.adjust == MENU_ADJUST_BOTH) {
        M_Change(-1);
    }
    if (menu.chosen == 5) {
        M_Reset();
    }
    Session_AdvanceFrame();
    return menu.chosen == 6 || menu.cancel;
}

static RESULT M_Begin(SCENE)
{
    memset(&m_Wait, 0, sizeof(m_Wait));
    Wait_Delay(&m_Wait, 1);
    return OK;
}

static void M_Update(void)
{
    if (!Wait_Ready(&m_Wait)) {
        return;
    }
    Wait_Cancel(&m_Wait);
    if (M_Step(Input_Sense(g_InputSample))) {
        Scene_Notify(SCENE_EVENT_DONE);
    } else {
        Wait_Delay(&m_Wait, 1);
    }
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
};
