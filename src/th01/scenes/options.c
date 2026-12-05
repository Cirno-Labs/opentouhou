#include "th01/scenes/options.h"

#include "th01/assets/state.h"
#include "th01/menu.h"
#include "th01/music.h"
#include "th01/program.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/sound.h"
#include "th01/wait.h"

#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

#define M_TRACK_COUNT 15

typedef enum {
    M_OPTIONS,
    M_MUSIC,
    M_WAIT_OPTIONS,
    M_WAIT_MAIN,
    M_DONE,
} M_PHASE;

// clang-format off
static const char *const m_OptionItems[5] = {
    "　ＲＡＮＫ　 ",
    " ＭＵＳＩＣ  ",
    "ＰＬＡＹＥＲ ",
    "Ｍ．ＴＥＳＴ ",
    "　ＱＵＩＴ　 ",
};

// clang-format on

static const char *const m_MusicItems[2] = {
    "ＭＵＳＩＣ　Ｎｏ．",
    "　　Ｑｕｉｔ      ",
};

static const char *const m_Ranks[4] = {
    " EASY ",
    "NORMAL",
    " HARD ",
    "LUNATIC",
};

static const char *const m_MusicModes[2] = {
    "  OFF ",
    "  FM  ",
};

// clang-format off
static const char *const m_Lives[5] = {
    "   3  ",
    "   4  ",
    "   5  ",
    "   6  ",
    "   7  ",
};

// clang-format on

// clang-format off
static const char *const m_TrackTitles[15] = {
    "    A Sacret Lot",
    "      風の神社     ",
    "     永遠の巫女    ",
    "  Highly Responsive",
    "     東方怪奇談    ",
    "  Oriental Magician",
    "　  破邪の小太刀　 ",
    " The Legend of KAGE",
    "Positive and Negative",
    "　　  天使伝説　　 ",
    "　　　  魔鏡　　　 ",
    "いざ倒れ逝くその時まで",
    "　　死なばもろとも　　",
    "　　  星幽剣士",
    "　　　アイリス",
};

// clang-format on

static const uint8_t m_Songs[M_TRACK_COUNT] = {
    15, 16, 0, 1, 2, 3, 4, 5, 7, 8, 9, 13, 14, 12, 17,
};

static M_PHASE m_Phase;
static int32_t m_Wait;
static int32_t m_Track;
// The music mode that played as the options began.
static int32_t m_MusicMode;

const int32_t *const g_MusicTestTrack = &m_Track;

RESULT Options_LoadAssets(
    const FONT_ROM *const rom, const ALLOCATOR *const allocator,
    OPTIONS_ASSETS *const out)
{
    const char *const *const groups[] = {
        m_OptionItems, m_MusicItems, m_Ranks,
        m_MusicModes,  m_Lives,      m_TrackTitles,
    };
    const int32_t counts[] = { 5, 2, 4, 2, 5, M_TRACK_COUNT };
    char characters[4096] = "0123456789";
    for (size_t group = 0; group < ARRAY_SIZE(groups); group++) {
        for (int32_t i = 0; i < counts[group]; i++) {
            strcat(characters, groups[group][i]);
        }
    }
    return GameText_Load(rom, characters, allocator, &out->font);
}

void Options_Init(void)
{
    m_Track = 0;
}

static void M_Play(const int32_t track)
{
    Sound_Load(m_Songs[track]);
    Music_Play(m_Songs[track]);
}

static void M_Text(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color)
{
    const GAME_TEXT_STYLE style = { .weight = GAME_TEXT_BLACK };
    GameText_Draw(&g_Assets->options.font, text, left, top, color, &style);
}

static int32_t M_Top(const int32_t count)
{
    return 316 - count * 10;
}

static void M_Choice(const int32_t choice, const uint8_t color)
{
    const bool music = m_Phase == M_MUSIC;
    const int32_t top = music ? M_Top(3) + choice * 40 : M_Top(5) + choice * 20;
    Video_Restore16((GFX_RECT) { 228, top, 176, 16 });
    char text[256];
    if (music) {
        if (choice == 0) {
            Video_Restore16((GFX_RECT) { 228, top + 20, 192, 16 });
            snprintf(text, sizeof(text), "%s%.2d", m_MusicItems[0], m_Track);
            M_Text(text, 228, top, color);
            M_Text(m_TrackTitles[m_Track], 228, top + 20, color);
        } else {
            M_Text(m_MusicItems[1], 228, top, color);
        }
        return;
    }
    const char *value = "";
    if (choice == 0) {
        value = m_Ranks[g_Settings.difficulty];
    } else if (choice == 1) {
        value = m_MusicModes[g_Settings.music];
    } else if (choice == 2) {
        value = m_Lives[g_Settings.lives_extra];
    }
    snprintf(text, sizeof(text), "%s%s", m_OptionItems[choice], value);
    M_Text(text, 228, top, color);
}

static int32_t M_Ring(
    const int32_t value, const int32_t delta, const int32_t count)
{
    return (value + delta + count) % count;
}

static void M_Horizontal(const int32_t delta)
{
    const MENU *const menu = g_Menu;
    if (m_Phase == M_MUSIC) {
        if (menu->selection == 0) {
            m_Track = M_Ring(m_Track, delta, M_TRACK_COUNT);
        }
    } else if (menu->selection == 0) {
        g_Settings.difficulty = M_Ring(g_Settings.difficulty, delta, 4);
    } else if (menu->selection == 1) {
        g_Settings.music = M_Ring(g_Settings.music, delta, 2);
    } else if (menu->selection == 2) {
        g_Settings.lives_extra = M_Ring(g_Settings.lives_extra, delta, 5);
    }
    M_Choice(menu->selection, 15);
}

static void M_Enter(const M_PHASE phase, const int32_t selection)
{
    m_Phase = phase;
    Menu_EnterPage(selection);
}

static void M_Menu(void)
{
    const MENU *const menu = g_Menu;
    const bool music = m_Phase == M_MUSIC;
    const int32_t count = music ? 2 : 5;
    const int32_t previous = menu->selection;
    // Senses with the previous page's item count, including the stale music
    // exit 3, then discards the selection.
    Menu_Sense(
        g_Tick->raw, MENU_INPUT_OPTIONS, menu->option_item_count,
        menu->entering ? 0 : menu->selection);
    if (Menu_TakeEntering()) {
        Menu_SettlePage(count, music);
        const int32_t erased = music ? 5 : 4;
        Video_Restore16((GFX_RECT) { 220, M_Top(erased), 176, erased * 20 });
        for (int32_t i = 0; i < count; i++) {
            M_Choice(i, 5);
        }
        M_Choice(menu->selection, 15);
    } else if (previous != menu->selection) {
        M_Choice(previous, 5);
        M_Choice(menu->selection, 15);
    }
    const int32_t slot = music ? 1 : 0;
    if (Menu_PressLeft(slot)) {
        M_Horizontal(-1);
    }
    if (Menu_PressRight(slot)) {
        M_Horizontal(1);
    }
    const bool confirm = menu->input.ok || menu->input.shot;
    if (!music) {
        if ((confirm && menu->selection == 4) || menu->input.cancel) {
            M_Enter(M_WAIT_MAIN, 2);
        }
        if (confirm && menu->selection == 3) {
            M_Enter(M_MUSIC, 0);
        }
    } else {
        if ((confirm && menu->selection == 1) || menu->input.cancel) {
            M_Enter(M_WAIT_OPTIONS, 3);
        }
        const bool locked = Menu_LatchConfirm(confirm);
        if (confirm && menu->selection == 0
            && !(g_Settings.fix_debouncing && locked)) {
            M_Play(m_Track);
        }
    }
    Program_ClearIntro();
    Session_AdvanceFrame();
}

static void M_Wait(void)
{
    if (m_Wait == 0) {
        if (m_Phase == M_WAIT_MAIN && g_Settings.music != m_MusicMode) {
            m_MusicMode = g_Settings.music;
            if (m_MusicMode == SETTINGS_MUSIC_OFF) {
                Music_Stop();
            } else {
                M_Play(0);
            }
        }
        m_Wait = 15;
    }
    if (--m_Wait == 0) {
        m_Phase = m_Phase == M_WAIT_MAIN ? M_DONE : M_OPTIONS;
        Session_AdvanceFrame();
        Wait_ResetFrame();
        Program_ClearIntro();
    }
}

static RESULT M_Begin(const SCENE from)
{
    M_Enter(M_OPTIONS, g_Menu->selection);
    m_Wait = 0;
    m_MusicMode = g_Settings.music;
    return OK;
}

// Pops on the tick after its wait, so that the main menu runs that tick.
static void M_Update(void)
{
    if (!g_Tick->reference_edge) {
        return;
    }
    if (m_Phase == M_DONE) {
        Scene_Pop();
        return;
    }
    if (m_Phase == M_WAIT_OPTIONS || m_Phase == M_WAIT_MAIN) {
        M_Wait();
        return;
    }
    Wait_ResetFrame();
    M_Menu();
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
};
