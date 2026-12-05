#include "th04/screens/main_menu.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"
#include "th04/input.h"

#include "core/base/assert.h"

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

typedef struct {
    bool initialized;
    bool input_allowed;
} GATE;

static const char *const m_Descriptions[] = {
    "ゲームを開始します",
    "エキストラステージを開始します",
    "現在のハイスコアを表示します",
    "音楽室に入ります",
    "各種設定を変更出来ます",
    "ＤＯＳに戻ります",
    "難易度をやさしくします　（初心者向け、５面エンド）",
    "難易度を標準にします　　　（一般向け、全６面）　　",
    "難易度を難しくします　　　（アーケーダー向け）　　",
    "難易度を非常に難しくします　（シューター向け）　　",
    "ゲームスタート時の人数を変更出来ます（除くエキストラ）",
    "ボムの使用回数を変更出来ます（除くエキストラ）",
    "ＢＧＭは流れません",
    "ＢＧＭに２６Ｋ音源互換を使用します",
    "ＢＧＭに８６音源互換を使用します",
    "効果音は流れません",
    "効果音にＦＭ音源を使用します",
    "効果音にＢｅｅｐ音源を使用します",
    "敵弾の多い場所で、わざと処理落ち（スロー）させます（初心者用）",
    "処理落ちをマシンのスピードに任せます（標準）",
    "このオプションを全て標準に戻します",
    "オプションを終了します",
    "ゲームを開始します（イージー）",
    "ゲームを開始します（ノーマル）",
    "ゲームを開始します（ハード）",
    "ゲームを開始します（ルナティック）",
};

static struct {
    const MAIN_MENU_ASSETS *assets;
    const PI_IMAGE *background;
    SESSION *session;
    GATE main;
    GATE options;
    MAIN_MENU_ACTION pending;
    uint16_t returned_keys;
    int8_t selection;
    bool returned;
    bool in_options;
    bool extra_unlocked;
    bool quit;
    bool failed;
} m_Menu;

static int16_t M_OptionTop(const int8_t choice)
{
    return choice >= OPTION_QUIT
        ? 224 + OPTION_RESET * 16 + (choice - OPTION_RESET) * 20
        : 224 + choice * 16;
}

static void M_Restore(
    const int16_t left, const int16_t top, const int16_t width,
    const int16_t height)
{
    // The EGC loop includes its final row, which can erase the next label.
    const int16_t rows = top + height < VIDEO_HEIGHT ? height + 1 : height;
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

static void M_Description(const uint8_t id)
{
    const FONTS_TEXT *const text = &m_Menu.assets->descriptions[id];
    int32_t width = 0;
    for (int32_t i = 0; i < text->count; i++) {
        width += text->glyphs[i].advance;
    }
    M_Restore(0, 384, 640, 16);
    Draw_Text(text->glyphs, text->count, 624 - width, 384, 15, 2, 16);
}

static void M_MainRow(const int8_t choice, const uint8_t color)
{
    const int16_t top = 224 + choice * 20;
    M_Restore(256, top, 128, 16);
    M_Label(
        10 + choice, 272, top,
        choice == MAIN_EXTRA && !m_Menu.extra_unlocked ? 12 : color);
    if (color == 8) {
        Draw_Sprite(&m_Menu.assets->cursors, 0, 256, top);
        Draw_Sprite(&m_Menu.assets->cursors, 1, 352, top);
        M_Description(
            choice == MAIN_GAME ? 22 + m_Menu.session->options.rank : choice);
    }
}

static void M_OptionRow(const int8_t choice, const uint8_t color)
{
    const SETTINGS *const options = &m_Menu.session->options;
    const int16_t top = M_OptionTop(choice);
    int16_t cursor_left = 224;
    uint8_t description = 0;
    M_Restore(224, top, 192, 16);
    switch (choice) {
    case OPTION_RANK:
        M_Label(16, 224, top, color);
        M_Label(21 + options->rank, 320, top, color);
        description = 6 + options->rank;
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
        M_Label(options->bgm == 0 ? 28 : 24 + options->bgm, 320, top, color);
        description = 12 + options->bgm;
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
    if (color == 8) {
        Draw_Sprite(&m_Menu.assets->cursors, 0, cursor_left, top);
        Draw_Sprite(
            &m_Menu.assets->cursors, 1, cursor_left == 256 ? 352 : 384, top);
        M_Description(description);
    }
}

static void M_ForceEffect(const int16_t id)
{
    Audio_ResetEffects();
    Audio_PlayEffect(id);
    Audio_UpdateEffects();
}

static void M_InitMenu(void)
{
    GATE *const gate = m_Menu.in_options ? &m_Menu.options : &m_Menu.main;
    gate->input_allowed = false;
    if (m_Menu.in_options) {
        M_Restore(272, 224, 160, 144);
        for (int8_t choice = 0; choice < OPTION_COUNT; choice++) {
            M_OptionRow(choice, choice == m_Menu.selection ? 8 : 1);
        }
    } else {
        M_Restore(192, 224, 288, 160);
        for (int8_t choice = 0; choice < MAIN_COUNT; choice++) {
            M_MainRow(choice, choice == m_Menu.selection ? 8 : 1);
        }
    }
    gate->initialized = true;
}

static void M_Move(const int8_t direction)
{
    const int8_t count = m_Menu.in_options ? OPTION_COUNT : MAIN_COUNT;
    if (m_Menu.in_options) {
        M_OptionRow(m_Menu.selection, 1);
    } else {
        M_MainRow(m_Menu.selection, 1);
    }
    m_Menu.selection = (m_Menu.selection + direction + count) % count;
    if (!m_Menu.in_options && !m_Menu.extra_unlocked
        && m_Menu.selection == MAIN_EXTRA) {
        m_Menu.selection += direction;
    }
    if (m_Menu.in_options) {
        M_OptionRow(m_Menu.selection, 8);
    } else {
        M_MainRow(m_Menu.selection, 8);
    }
    M_ForceEffect(1);
}

static RESULT M_RestartSong(void)
{
    Audio_StopSong();
    MUST(Audio_Configure(&m_Menu.session->options));
    MUST(Audio_LoadSong("op"));
    Audio_StartSong();
    return OK;
}

static void M_LeaveOptions(void)
{
    m_Menu.options.initialized = false;
    m_Menu.selection = MAIN_OPTIONS;
    m_Menu.in_options = false;
}

static RESULT M_ChangeOption(const bool right)
{
    SETTINGS options = m_Menu.session->options;
    switch (m_Menu.selection) {
    case OPTION_RANK:
        options.rank = (options.rank + (right ? 1 : 3)) % 4;
        break;
    case OPTION_LIVES:
        options.lives = (options.lives - 1 + (right ? 1 : 5)) % 6 + 1;
        break;
    case OPTION_BOMBS:
        options.bombs = (options.bombs + (right ? 1 : 2)) % 3;
        break;
    case OPTION_BGM:
        options.bgm = (options.bgm + (right ? 1 : 2)) % 3;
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
    Session_ApplyOptions(m_Menu.session, &options);
    if (m_Menu.selection == OPTION_BGM) {
        MUST(M_RestartSong());
    }
    M_OptionRow(m_Menu.selection, 8);
    return OK;
}

static RESULT M_Options(const uint16_t keys)
{
    bool right = (keys & GAME_KEY_RIGHT) != 0;
    if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
        if (m_Menu.selection == OPTION_RESET) {
            SETTINGS options = m_Menu.session->options;
            options.rank = 1;
            options.lives = 3;
            options.bombs = 2;
            options.bgm = 2;
            options.sound_effects = 1;
            options.turbo = true;
            Session_ApplyOptions(m_Menu.session, &options);
            MUST(M_RestartSong());
            m_Menu.options.initialized = false;
        } else if (m_Menu.selection == OPTION_QUIT) {
            M_ForceEffect(11);
            M_LeaveOptions();
        } else {
            right = true;
        }
    }
    if (right) {
        MUST(M_ChangeOption(true));
    }
    if ((keys & GAME_KEY_LEFT) != 0) {
        MUST(M_ChangeOption(false));
    }
    if ((keys & GAME_KEY_CANCEL) != 0) {
        M_LeaveOptions();
    }
    if (keys != 0) {
        m_Menu.options.input_allowed = false;
    }
    return OK;
}

static void M_MainSuffix(const uint16_t keys)
{
    if ((keys & GAME_KEY_CANCEL) != 0) {
        m_Menu.quit = true;
    }
    if (keys != 0) {
        m_Menu.main.input_allowed = false;
    }
}

static void M_Main(const uint16_t keys, MAIN_MENU_EVENTS *const out)
{
    if ((keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0) {
        M_ForceEffect(11);
        switch (m_Menu.selection) {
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
            m_Menu.main.initialized = false;
            m_Menu.in_options = true;
            m_Menu.selection = OPTION_RANK;
            break;
        case MAIN_QUIT:
            m_Menu.main.initialized = false;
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
    M_MainSuffix(keys);
}

static void M_Return(void)
{
    m_Menu.main.initialized = false;
    if (m_Menu.pending == MAIN_MENU_SCORES) {
        M_MainSuffix(m_Menu.returned_keys);
    } else {
        Video_AccessPage(1);
        Palette_Import(m_Menu.background->palette);
        Palette_Show();
        Draw_Picture(m_Menu.background, 0, 0, UINT16_MAX);
        Video_CopyPage(0);
        Palette_SetTone(100);
        m_Menu.in_options = false;
        m_Menu.selection =
            m_Menu.pending == MAIN_MENU_EXTRA ? MAIN_EXTRA : MAIN_GAME;
    }
    m_Menu.pending = MAIN_MENU_NONE;
    m_Menu.returned = false;
}

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    const uint16_t width, const uint16_t height, const uint16_t count,
    const CDG_LAYOUT layout, SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count < count
            || out->layout != layout,
        "Invalid OP menu bank: %s", name);
    return OK;
}

RESULT MainMenu_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MAIN_MENU_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MAIN_MENU_ASSETS assets = {};
    MUST(M_LoadBank(
        files, "op/sft1.cd2", allocator, 96, 16, 10, CDG_ALPHA,
        &assets.numerals));
    MUST(M_LoadBank(
        files, "op/sft2.cd2", allocator, 96, 16, 25, CDG_ALPHA,
        &assets.labels));
    MUST(M_LoadBank(
        files, "op/car.cd2", allocator, 32, 16, 2, CDG_ALPHA_COLORS,
        &assets.cursors));
    MUST(M_LoadBank(
        files, "op/sl.cd2", allocator, 256, 244, 2, CDG_COLORS,
        &assets.picture));
    for (size_t i = 0; i < ARRAY_SIZE(m_Descriptions); i++) {
        MUST(Fonts_LoadText(
            font, m_Descriptions[i], allocator, &assets.descriptions[i]));
    }
    *out = assets;
    return OK;
}

void MainMenu_Begin(
    const MAIN_MENU_ASSETS *const assets, const PI_IMAGE *const background,
    SESSION *const session, const bool extra_unlocked)
{
    ASSERT(m_Menu.assets == nullptr);
    memset(&m_Menu, 0, sizeof(m_Menu));
    m_Menu.assets = assets;
    m_Menu.background = background;
    m_Menu.session = session;
    m_Menu.extra_unlocked = extra_unlocked;
}

RESULT MainMenu_Update(const uint16_t keys, MAIN_MENU_EVENTS *const out)
{
    ASSERT(m_Menu.assets != nullptr && !m_Menu.failed);
    ASSERT(m_Menu.pending == MAIN_MENU_NONE || m_Menu.returned);
    memset(out, 0, sizeof(*out));
    out->main_iteration = !m_Menu.in_options;
    if (m_Menu.returned) {
        M_Return();
    } else {
        GATE *const gate = m_Menu.in_options ? &m_Menu.options : &m_Menu.main;
        if (!gate->initialized) {
            M_InitMenu();
        }
        if (keys == 0) {
            gate->input_allowed = true;
        }
        if (gate->input_allowed) {
            if ((keys & GAME_KEY_UP) != 0) {
                M_Move(-1);
            }
            if ((keys & GAME_KEY_DOWN) != 0) {
                M_Move(1);
            }
            if (m_Menu.in_options) {
                const RESULT result = M_Options(keys);
                if (!IS_OK(result)) {
                    m_Menu.failed = true;
                    return result;
                }
            } else {
                M_Main(keys, out);
            }
        }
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
}
