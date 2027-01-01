#include "th05/main_menu.h"

#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/session.h"

#include "core/base/assert.h"
#include "pc98/zun/menu.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    MAIN_GAME,
    MAIN_EXTRA,
    MAIN_SCORES,
    MAIN_MUSIC,
    MAIN_OPTIONS,
    MAIN_QUIT,
    MAIN_COUNT,
} MAIN_CHOICE;

typedef enum {
    OPTION_RANK,
    OPTION_LIVES,
    OPTION_BOMBS,
    OPTION_BGM,
    OPTION_EFFECTS,
    OPTION_TURBO,
    OPTION_RESET,
    OPTION_QUIT,
    OPTION_COUNT,
} OPTION_CHOICE;

#define M_TOP 250
#define M_INACTIVE 8
#define M_ACTIVE 14
#define M_LOCKED 2
#define M_DESCRIPTION 9

static struct {
    const MAIN_MENU_ASSETS *assets;
    const PI_IMAGE *background;
    MAIN_MENU_ACTION pending;
    uint16_t returned_keys;
    bool returned;
    bool extra_unlocked;
    bool quit;
    bool failed;
} m_Menu;

static int16_t M_OptionTop(const int8_t choice)
{
    return choice >= OPTION_QUIT
        ? M_TOP + OPTION_RESET * 16 + (choice - OPTION_RESET) * 20
        : M_TOP + choice * 16;
}

static void M_Restore(
    const int16_t left, const int16_t top, const int16_t width,
    const int16_t height)
{
    // The EGC loop includes its final row, which can erase the next label.
    const int16_t rows =
        top + height < VIDEO_HEIGHT ? height + 1 : VIDEO_HEIGHT - top;
    Video_CopyRect(1, left, top, width, rows, left, top);
}

static void M_Label(
    const int16_t slot, const int16_t left, const int16_t top,
    const uint8_t color)
{
    if (slot < 10) {
        Draw_Mask(&m_Menu.assets->numerals, slot, left, top, color);
    } else {
        Draw_Mask(&m_Menu.assets->labels, slot - 10, left, top, color);
    }
}

// Returns the value that the music row shows: MIDI, which only config.ini
// sets, shows as FM86.
static int32_t M_MenuMusic(const SETTINGS *const options)
{
    return options->music == 3 ? 2 : options->music;
}

static void M_Description(const uint8_t id)
{
    const FONTS_TEXT *const text = &m_Menu.assets->descriptions[id];
    int32_t width = 0;
    for (int32_t i = 0; i < text->count; i++) {
        width += text->glyphs[i].advance;
    }
    M_Restore(0, 384, 640, 16);
    Draw_Text(
        text->glyphs, text->count, 624 - width, 384, M_DESCRIPTION, 2, 16,
        g_Session->options.fix_bold_text);
}

static void M_MainRow(const int8_t choice, const uint8_t color)
{
    const int16_t top = M_TOP + choice * 20;
    M_Restore(256, top, 128, 16);
    M_Label(
        10 + choice, 272, top,
        choice == MAIN_EXTRA && !m_Menu.extra_unlocked ? M_LOCKED : color);
    if (color == M_ACTIVE) {
        Draw_Sprite(&m_Menu.assets->cursors, 0, 256, top);
        Draw_Sprite(&m_Menu.assets->cursors, 1, 352, top);
        M_Description(
            choice == MAIN_GAME ? 22 + g_Session->options.difficulty : choice);
    }
}

static void M_OptionRow(const int8_t choice, const uint8_t color)
{
    const SETTINGS *const options = &g_Session->options;
    const int32_t music = M_MenuMusic(options);
    const int16_t top = M_OptionTop(choice);
    int16_t cursor_left = 224;
    uint8_t description = 0;
    M_Restore(224, top, 192, 16);
    switch (choice) {
    case OPTION_RANK:
        M_Label(16, 224, top, color);
        M_Label(21 + options->difficulty, 320, top, color);
        description = 6 + options->difficulty;
        break;
    case OPTION_LIVES:
        M_Label(17, 224, top, color);
        M_Label(options->lives, 320, top, color);
        description = 10;
        break;
    case OPTION_BOMBS:
        M_Label(18, 224, top, color);
        M_Label(options->bombs, 320, top, color);
        description = 11;
        break;
    case OPTION_BGM:
        M_Label(19, 224, top, color);
        M_Label(music == 0 ? 28 : 24 + music, 320, top, color);
        description = 12 + music;
        break;
    case OPTION_EFFECTS:
        M_Label(20, 224, top, color);
        M_Label(
            options->sound_effects == 0 ? 28 : 31 - options->sound_effects, 320,
            top, color);
        description = 15 + options->sound_effects;
        break;
    case OPTION_TURBO:
        M_Label(33 - options->turbo, 272, top, color);
        cursor_left = 256;
        description = 18 + options->turbo;
        break;
    case OPTION_RESET:
        M_Label(31, 272, top, color);
        cursor_left = 256;
        description = 20;
        break;
    case OPTION_QUIT:
        M_Label(15, 272, top, color);
        cursor_left = 256;
        description = 21;
        break;
    default:
        ASSERT(false);
    }
    if (color == M_ACTIVE) {
        Draw_Sprite(&m_Menu.assets->cursors, 0, cursor_left, top);
        Draw_Sprite(
            &m_Menu.assets->cursors, 1, cursor_left == 256 ? 352 : 384, top);
        M_Description(description);
    }
}

static bool M_InOptions(void)
{
    return g_Menu->page == MENU_PAGE_OPTIONS;
}

static void M_Row(const int8_t choice, const uint8_t color)
{
    if (M_InOptions()) {
        M_OptionRow(choice, color);
    } else {
        M_MainRow(choice, color);
    }
}

static void M_ShowMain(const int8_t selection)
{
    const uint8_t skip = m_Menu.extra_unlocked ? 0 : 1u << MAIN_EXTRA;
    Menu_Begin(MENU_PAGE_MAIN, MAIN_COUNT, selection, skip, false);
}

static void M_ShowOptions(const int8_t selection)
{
    Menu_Begin(MENU_PAGE_OPTIONS, OPTION_COUNT, selection, 0, false);
}

static void M_Redraw(void)
{
    const int8_t count = M_InOptions() ? OPTION_COUNT : MAIN_COUNT;
    if (M_InOptions()) {
        M_Restore(272, M_TOP, 160, 144);
    } else {
        M_Restore(192, M_TOP, 288, 160);
    }
    for (int8_t choice = 0; choice < count; choice++) {
        M_Row(choice, choice == g_Menu->selection ? M_ACTIVE : M_INACTIVE);
    }
}

static void M_Step(const int8_t from, const int8_t to)
{
    M_Row(from, M_INACTIVE);
    M_Row(to, M_ACTIVE);
    Audio_ForceEffect(AUDIO_EFFECT_SHOT);
}

static RESULT M_RestartSong(void)
{
    Audio_StopSong();
    MUST(Audio_Configure(&g_Session->options));
    Audio_LoadSong(MUSIC_OP);
    Audio_StartSong();
    return OK;
}

static void M_LeaveOptions(void)
{
    M_ShowMain(MAIN_OPTIONS);
}

static RESULT M_ChangeOption(const bool right)
{
    const int8_t selection = g_Menu->selection;
    SETTINGS options = g_Session->options;
    switch (selection) {
    case OPTION_RANK:
        options.difficulty = (options.difficulty + (right ? 1 : 3)) % 4;
        break;
    case OPTION_LIVES:
        options.lives = (options.lives - 1 + (right ? 1 : 5)) % 6 + 1;
        break;
    case OPTION_BOMBS:
        options.bombs = (options.bombs + (right ? 1 : 3)) % 4;
        break;
    case OPTION_BGM:
        options.music = (M_MenuMusic(&options) + (right ? 1 : 2)) % 3;
        break;
    case OPTION_EFFECTS:
        options.sound_effects = (options.sound_effects + (right ? 2 : 1)) % 3;
        break;
    case OPTION_TURBO:
        options.turbo = !options.turbo;
        break;
    default:
        break;
    }
    Session_ApplyOptions(&options);
    if (selection == OPTION_BGM) {
        MUST(M_RestartSong());
    } else if (selection == OPTION_EFFECTS) {
        MUST(Audio_Configure(&g_Session->options));
    }
    M_OptionRow(selection, M_ACTIVE);
    return OK;
}

static RESULT M_Options(const MENU_EVENTS *const events)
{
    bool right = events->adjust == 1 || events->adjust == MENU_ADJUST_BOTH;
    const bool left =
        events->adjust == -1 || events->adjust == MENU_ADJUST_BOTH;
    if (events->chosen == OPTION_RESET) {
        SETTINGS options = g_Session->options;
        options.difficulty = 1;
        options.lives = 3;
        options.bombs = 3;
        options.music = 2;
        options.sound_effects = 1;
        options.turbo = true;
        Session_ApplyOptions(&options);
        MUST(M_RestartSong());
        M_ShowOptions(OPTION_RESET);
    } else if (events->chosen == OPTION_QUIT) {
        Audio_ForceEffect(AUDIO_EFFECT_ITEM);
        M_LeaveOptions();
    } else if (events->chosen >= 0) {
        right = true;
    }
    if (right) {
        MUST(M_ChangeOption(true));
    }
    if (left) {
        MUST(M_ChangeOption(false));
    }
    if (events->cancel) {
        M_LeaveOptions();
    }
    return OK;
}

static void M_Main(const MENU_EVENTS *const events, MAIN_MENU_EVENTS *const out)
{
    if (events->chosen >= 0) {
        Audio_ForceEffect(AUDIO_EFFECT_ITEM);
        switch (events->chosen) {
        case MAIN_GAME:
            m_Menu.pending = MAIN_MENU_GAME;
            break;
        case MAIN_EXTRA:
            m_Menu.pending = MAIN_MENU_EXTRA;
            break;
        case MAIN_SCORES:
            m_Menu.pending = MAIN_MENU_SCORES;
            break;
        case MAIN_MUSIC:
            m_Menu.pending = MAIN_MENU_MUSIC;
            break;
        case MAIN_OPTIONS:
            M_ShowOptions(OPTION_RANK);
            break;
        case MAIN_QUIT:
            M_ShowMain(MAIN_QUIT);
            m_Menu.quit = true;
            break;
        default:
            ASSERT(false);
        }
        if (m_Menu.pending != MAIN_MENU_NONE) {
            out->action = m_Menu.pending;
            return;
        }
    }
    if (events->cancel) {
        m_Menu.quit = true;
    }
}

static void M_Return(void)
{
    if (m_Menu.pending == MAIN_MENU_SCORES) {
        if ((m_Menu.returned_keys & GAME_KEY_CANCEL) != 0) {
            m_Menu.quit = true;
        }
        M_ShowMain(g_Menu->selection);
    } else {
        Video_AccessPage(1);
        Palette_Import(m_Menu.background->palette);
        Palette_Show();
        Draw_Picture(m_Menu.background, 0, 0);
        Video_CopyPage(0);
        Palette_SetTone(100);
        int8_t selection = MAIN_GAME;
        if (m_Menu.pending == MAIN_MENU_EXTRA) {
            selection = MAIN_EXTRA;
        } else if (m_Menu.pending == MAIN_MENU_MUSIC) {
            selection = MAIN_MUSIC;
        }
        M_ShowMain(selection);
    }
    m_Menu.pending = MAIN_MENU_NONE;
    m_Menu.returned = false;
}

const MENU_STRATEGY g_MainMenu = {
    .up = GAME_KEY_UP,
    .down = GAME_KEY_DOWN,
    .left = GAME_KEY_LEFT,
    .right = GAME_KEY_RIGHT,
    .confirm = GAME_KEY_OK | GAME_KEY_SHOT,
    .cancel = GAME_KEY_CANCEL,
    .keep_idle = MENU_PAGE_NONE,
};

void MainMenu_Begin(
    const MAIN_MENU_ASSETS *const assets, const PI_IMAGE *const background,
    const bool extra_unlocked)
{
    ASSERT(m_Menu.assets == nullptr);
    memset(&m_Menu, 0, sizeof(m_Menu));
    m_Menu.assets = assets;
    m_Menu.background = background;
    m_Menu.extra_unlocked = extra_unlocked;
    M_ShowMain(MAIN_GAME);
}

RESULT MainMenu_Update(const uint16_t keys, MAIN_MENU_EVENTS *const out)
{
    ASSERT(m_Menu.assets != nullptr && !m_Menu.failed);
    ASSERT(m_Menu.pending == MAIN_MENU_NONE || m_Menu.returned);
    memset(out, 0, sizeof(*out));
    const bool in_options = M_InOptions();
    out->main_iteration = !in_options;
    if (m_Menu.returned) {
        M_Return();
        out->quit = m_Menu.quit;
        return OK;
    }
    const MENU_EVENTS events = Menu_Update(keys);
    const int8_t selection = g_Menu->selection;
    if (events.redraw) {
        M_Redraw();
    }
    if (events.turned_at >= 0) {
        M_Step(selection, events.turned_at);
        M_Step(events.turned_at, selection);
    } else if (events.moved_from >= 0) {
        M_Step(events.moved_from, selection);
    }
    if (in_options) {
        const RESULT result = M_Options(&events);
        if (!IS_OK(result)) {
            m_Menu.failed = true;
            return result;
        }
    } else {
        M_Main(&events, out);
    }
    out->quit = m_Menu.quit;
    return OK;
}

void MainMenu_Return(const uint16_t returned_keys)
{
    ASSERT(m_Menu.assets != nullptr && !m_Menu.failed);
    ASSERT(m_Menu.pending != MAIN_MENU_NONE && !m_Menu.returned);
    m_Menu.returned_keys = returned_keys;
    m_Menu.returned = true;
}

void MainMenu_End(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    Menu_End();
}
