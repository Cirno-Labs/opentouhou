#include "th04/screens/setup.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"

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

static const char *const m_Captions[2] = {
    "　　　　　使用する音源を選択して下さいね☆",
    "　　　　効果音に使用する音源を選択してね☆",
};

static const char *const m_Choices[2][3] = {
    {
        "　　音楽無し　　",
        "　標準ＦＭ音源　",
        "ステレオＦＭ音源",
    },
    {
        "　 効果音無し 　",
        "　　ＦＭ音源　　",
        "　Ｂｅｅｐ音源　",
    },
};

static const char *const m_HelpText[2][9] = {
    {
        "ステレオＦＭ音源：PC-9801-86(互換)ボード　　　",
        "　　　　　　　　　CanBe内蔵音源など、         ",
        "　　　　　　　ＦＭ６音＋ＳＳＧ３音＋リズム音源",
        "　標準ＦＭ音源：  PC-9801-26K(互換)ボード     ",
        "                  PC-9801DA等に内蔵の音源など ",
        "　　　　　　　　　ＦＭ３音＋ＳＳＧ３音        ",
        "　　音楽無し：　　ＦＭ音源が無い場合          ",
        "                                              ",
        "なお、これらの設定はＯｐｔｉｏｎで変更可能です",
    },
    {
        "　ＦＭ音源　：効果音にＦＭ音源を使用します　　",
        "　　　　　　　ＢＧＭがステレオＦＭ音源時推奨　",
        "　 　 　　（標準ＦＭ音源では、3chを使用します ",
        "　 　　　　 ので、ＢＧＭが正常にきけないかも）",
        "Ｂｅｅｐ音源：効果音にＢｅｅｐ音源を使用します",
        "              ＦＭ音源が無い場合使用します　　",
        " 効果音無し ：何らかの事情で効果音を鳴らしたく",
        "　　　　　　　無い場合                        ",
        "なお、これらの設定はＯｐｔｉｏｎで変更可能です",
    },
};

static struct {
    const SETUP_ASSETS *assets;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    PALETTE_FADE fade;
    WAIT wait;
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
    Wait_Delay(&m_Setup.wait, m_Setup.clock, 1);
}

static void M_Roll(const WINDOW *const window)
{
    const int16_t top =
        window->top + (window->height - 1) * 16 - (m_Setup.row - 1) * 8;
    M_Restore(window, top + 8, 16);
    M_Row(window, top, 6, 3, 7);
    Wait_Delay(&m_Setup.wait, m_Setup.clock, 1);
}

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color)
{
    Draw_Text(text->glyphs, text->count, left, top, color, 2, 16);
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

static void M_InputWait(
    const SETUP_PHASE phase, const INPUT_SAMPLE *const sample)
{
    m_Setup.phase = phase;
    Input_Reset(m_Setup.input, sample);
    Wait_Delay(&m_Setup.wait, m_Setup.clock, 1);
}

static void M_Controls(const INPUT_SAMPLE *const sample)
{
    const uint16_t keys = m_Setup.input->actions;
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

RESULT Setup_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SETUP_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SETUP_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/ms.pi", allocator, &assets.picture));
    FAIL_IF(
        assets.picture.width != VIDEO_WIDTH
            || assets.picture.height != VIDEO_HEIGHT,
        "Setup background must be 640 by 400");
    READER reader;
    MUST(Vfs_Open(files, "op/mswin.bft", VFS_STREAM, &reader));
    const RESULT windows = Bfnt_Load(&reader, allocator, &assets.windows);
    Reader_Close(&reader);
    MUST(windows);
    FAIL_IF(
        assets.windows.width != 16 || assets.windows.height != 16
            || assets.windows.bits_per_pixel != 4 || assets.windows.count < 9,
        "Setup windows require nine four-bit 16 by 16 patterns");
    for (size_t submenu = 0; submenu < 2; submenu++) {
        MUST(Fonts_LoadText(
            font, m_Captions[submenu], allocator, &assets.captions[submenu]));
        for (size_t choice = 0; choice < 3; choice++) {
            MUST(Fonts_LoadText(
                font, m_Choices[submenu][choice], allocator,
                &assets.choices[submenu][choice]));
        }
        for (size_t line = 0; line < 9; line++) {
            MUST(Fonts_LoadText(
                font, m_HelpText[submenu][line], allocator,
                &assets.help[submenu][line]));
        }
    }
    *out = assets;
    return OK;
}

void Setup_Begin(
    const SETUP_ASSETS *const assets, WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Setup.assets == nullptr);
    memset(&m_Setup, 0, sizeof(m_Setup));
    m_Setup.assets = assets;
    m_Setup.clock = clock;
    m_Setup.input = input;
    m_Setup.bgm = 2;
    m_Setup.sound_effects = 1;
    Palette_SetTone(0);
    if (assets->windows.has_palette) {
        Palette_Import(assets->windows.palette);
    }
    Video_AccessPage(1);
    Palette_Import(assets->picture.palette);
    Palette_Show();
    Draw_Picture(&assets->picture, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    Palette_BeginFade(&m_Setup.fade, clock, PALETTE_BLACK_IN, 1);
}

SETUP_EVENTS Setup_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Setup.assets != nullptr);
    if (m_Setup.phase == SETUP_FADE_IN) {
        if (Palette_UpdateFade(&m_Setup.fade, m_Setup.clock)) {
            M_Submenu();
        }
    } else if (m_Setup.phase == SETUP_FADE_OUT) {
        if (Palette_UpdateFade(&m_Setup.fade, m_Setup.clock)) {
            m_Setup.phase = SETUP_COMPLETE;
        }
    } else if (
        m_Setup.phase != SETUP_COMPLETE
        && Wait_IsReady(&m_Setup.wait, m_Setup.clock)) {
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
        case SETUP_PRESS: {
            Input_Accumulate(m_Setup.input, sample);
            if (m_Setup.phase == SETUP_RELEASE) {
                M_InputWait(
                    m_Setup.input->actions == 0 ? SETUP_PRESS : SETUP_RELEASE,
                    sample);
            } else if (m_Setup.input->actions == 0) {
                M_InputWait(SETUP_PRESS, sample);
            } else {
                m_Setup.phase = SETUP_POST_PRESS;
                Wait_Delay(&m_Setup.wait, m_Setup.clock, 1);
            }
            break;
        }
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
                Wait_Delay(&m_Setup.wait, m_Setup.clock, 1);
            } else {
                m_Setup.sound_effects = m_Setup.selection;
                m_Setup.sound_effects_committed = true;
                m_Setup.phase = SETUP_FADE_OUT;
                Palette_BeginFade(
                    &m_Setup.fade, m_Setup.clock, PALETTE_BLACK_OUT, 1);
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
    return (SETUP_EVENTS) {
        .complete = m_Setup.phase == SETUP_COMPLETE,
        .bgm_committed = m_Setup.bgm_committed,
        .sound_effects_committed = m_Setup.sound_effects_committed,
        .bgm = m_Setup.bgm,
        .sound_effects = m_Setup.sound_effects,
    };
}

void Setup_End(void)
{
    memset(&m_Setup, 0, sizeof(m_Setup));
}
