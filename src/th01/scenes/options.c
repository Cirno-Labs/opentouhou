#include "th01/scenes/options.h"

#include "th01/assets/state.h"
#include "th01/input.h"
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

static const char *const m_Difficulties[4] = {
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
// Holds the music test's confirm from its last update.
static bool m_ConfirmLocked;

const int32_t *const g_MusicTestTrack = &m_Track;

RESULT Options_LoadAssets(
    const FONT_ROM *const rom, const ALLOCATOR *const allocator,
    OPTIONS_ASSETS *const out)
{
    const char *const *const groups[] = {
        m_OptionItems, m_MusicItems, m_Difficulties,
        m_MusicModes,  m_Lives,      m_TrackTitles,
    };
    const int32_t counts[] = { 5, 2, 4, 2, 5, M_TRACK_COUNT };
    char code_points[4096] = "0123456789";
    for (size_t group = 0; group < ARRAY_SIZE(groups); group++) {
        for (int32_t i = 0; i < counts[group]; i++) {
            strcat(code_points, groups[group][i]);
        }
    }
    return Text_Load(rom, code_points, allocator, &out->font);
}

void Options_Init(void)
{
    m_Track = 0;
    m_ConfirmLocked = false;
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
    Text_Draw(&g_Assets->options.font, text, left, top, color, &style);
}

static int32_t M_Top(const int32_t count)
{
    return 316 - count * 10;
}

static void M_Choice(const int32_t choice, const uint8_t color)
{
    const bool music = m_Phase == M_MUSIC;
    const int32_t top = music ? M_Top(3) + choice * 40 : M_Top(5) + choice * 20;
    Video_RestoreRect16((GFX_RECT) { 228, top, 176, 16 });
    char text[256];
    if (music) {
        if (choice == 0) {
            Video_RestoreRect16((GFX_RECT) { 228, top + 20, 192, 16 });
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
        value = m_Difficulties[g_Settings->difficulty];
    } else if (choice == 1) {
        value = m_MusicModes[g_Settings->music];
    } else if (choice == 2) {
        value = m_Lives[g_Settings->lives_extra];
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
    } else {
        SETTINGS settings = *g_Settings;
        if (menu->selection == 0) {
            settings.difficulty = M_Ring(settings.difficulty, delta, 4);
        } else if (menu->selection == 1) {
            settings.music = M_Ring(settings.music, delta, 2);
        } else if (menu->selection == 2) {
            settings.lives_extra = M_Ring(settings.lives_extra, delta, 5);
        }
        Settings_Set(&settings);
    }
    M_Choice(menu->selection, 15);
}

// Shows the page of phase, or of the phase that its wait leads to.
static void M_Enter(const M_PHASE phase)
{
    m_Phase = phase;
    if (phase == M_MUSIC) {
        Menu_Begin(MENU_PAGE_MUSIC, 2, 0, 0, false);
    } else if (phase == M_WAIT_MAIN) {
        Menu_Begin(MENU_PAGE_MAIN, 4, 2, 0, true);
    } else {
        Menu_Begin(MENU_PAGE_OPTIONS, 5, 0, 0, false);
    }
}

static void M_Menu(void)
{
    const bool music = m_Phase == M_MUSIC;
    const int32_t count = music ? 2 : 5;
    const MENU_EVENTS events = Menu_Update(Input_SenseMenu(g_Tick->raw));
    const int8_t selection = g_Menu->selection;
    if (events.redraw) {
        const int32_t erased = music ? 5 : 4;
        Video_RestoreRect16(
            (GFX_RECT) { 220, M_Top(erased), 176, erased * 20 });
        for (int32_t i = 0; i < count; i++) {
            M_Choice(i, 5);
        }
        M_Choice(selection, 15);
    } else if (events.moved_from >= 0) {
        M_Choice(events.moved_from, 5);
        M_Choice(selection, 15);
    }
    if (events.adjust == 1 || events.adjust == MENU_ADJUST_BOTH) {
        M_Horizontal(1);
    }
    if (events.adjust == -1 || events.adjust == MENU_ADJUST_BOTH) {
        M_Horizontal(-1);
    }
    if (!music) {
        if (events.chosen == 4 || events.cancel) {
            M_Enter(M_WAIT_MAIN);
        } else if (events.chosen == 3) {
            M_Enter(M_MUSIC);
        }
    } else {
        const bool quit = events.chosen == 1 || events.cancel;
        if (quit) {
            M_Enter(M_WAIT_OPTIONS);
        }
        const bool locked = m_ConfirmLocked;
        m_ConfirmLocked = events.chosen >= 0;
        if (!quit && events.chosen == 0
            && !(g_Settings->fix_debouncing && locked)) {
            M_Play(m_Track);
        }
    }
    Program_ClearIntro();
    Session_AdvanceFrame();
}

static void M_Wait(void)
{
    if (m_Wait == 0) {
        if (m_Phase == M_WAIT_MAIN && g_Settings->music != m_MusicMode) {
            m_MusicMode = g_Settings->music;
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
    M_Enter(M_OPTIONS);
    m_Wait = 0;
    m_MusicMode = g_Settings->music;
    return OK;
}

// Pops on the tick after its wait, so that the main menu runs that tick.
static void M_Update(void)
{
    if (!g_Tick->reference_edge) {
        return;
    }
    if (m_Phase == M_DONE) {
        Scene_Notify(SCENE_EVENT_DONE);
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
