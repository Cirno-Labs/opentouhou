#include "th05/scenes/cutscene.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

// Runs an ending script. Text goes to page 1 and reaches the shown page 0
// only when the text box flips, through four dissolve masks; the box keeps
// the backdrop that the last picture or clear snapped.

#define CUT_KEY_LEFT 576
#define CUT_KEY_GAIJI 0x1c
#define CUT_PICTURE_LEFT 160
#define CUT_PICTURE_TOP 64
#define CUT_COLORS 8

typedef enum {
    CUT_RUN,
    CUT_BOX_MASK,
    CUT_AFTER_BOX,
    CUT_RELEASE,
    CUT_PRESS,
    CUT_AFTER_KEY,
    CUT_FADING,
    CUT_TONE_WAIT,
    CUT_SHAKING,
    CUT_QUARTER_WAIT,
    CUT_PICTURE_MASK,
    CUT_PICTURE_SETTLE,
    CUT_MUSIC_WAIT,
    CUT_COMPLETE,
} CUT_PHASE;

static const uint16_t m_BoxMasks[5][4] = {
    { 0x8888, 0x0000, 0x2222, 0x0000 }, { 0x8888, 0x4444, 0x2222, 0x1111 },
    { 0xaaaa, 0x4444, 0xaaaa, 0x1111 }, { 0xaaaa, 0x4444, 0xaaaa, 0x5555 },
    { 0xffff, 0xffff, 0xffff, 0xffff },
};

static const uint16_t m_PictureMasks[4][4] = {
    { 0x0000, 0x1111, 0x0000, 0x4444 },
    { 0x8888, 0x1111, 0x2222, 0x4444 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static struct {
    const CUT_SCRIPT *script;
    const CUT_COMMAND *command;
    const PI_IMAGE *picture;
    const TEXT_GLYPH *gaiji;
    WAIT wait;
    FADE fade;
    int32_t cursor;
    int16_t x;
    int16_t y;
    int16_t interval;
    int16_t timeout;
    uint16_t frame;
    uint16_t weight;
    uint16_t shake_step;
    uint16_t color_keys[CUT_COLORS];
    uint8_t color_values[CUT_COLORS];
    uint8_t colors;
    uint8_t color;
    uint8_t mask;
    CUT_PHASE phase;
    bool endless;
    bool fast_forward;
    bool failed;
} m_Cutscene;

static void M_Sense(const INPUT_SAMPLE *const sample)
{
    Input_Clear();
    Input_KeepSample(sample);
}

static void M_BoxMask(const uint8_t mask)
{
    for (uint16_t row = 0; row < CUT_BOX_BOTTOM - CUT_BOX_TOP; row++) {
        const uint8_t bits = (uint8_t)m_BoxMasks[mask][row & 3];
        for (uint16_t x = 0; x < CUT_BOX_RIGHT - CUT_BOX_LEFT; x++) {
            if ((bits & (0x80u >> (x & 7))) != 0) {
                const uint32_t offset =
                    (CUT_BOX_TOP + row) * VIDEO_WIDTH + CUT_BOX_LEFT + x;
                Video_AccessPage(0);
                Video_WritePixel(offset, 0, g_Video->pages[1][offset]);
            }
        }
    }
    Video_AccessPage(0);
}

static void M_ResetCursor(void)
{
    m_Cutscene.x = CUT_BOX_LEFT;
    m_Cutscene.y = CUT_BOX_TOP;
}

static void M_ClearBox(void)
{
    M_ResetCursor();
    Video_AccessPage(1);
    Video_RestoreRect16(
        CUT_BOX_LEFT, CUT_BOX_TOP, CUT_BOX_RIGHT - CUT_BOX_LEFT,
        CUT_BOX_BOTTOM - CUT_BOX_TOP);
    Video_AccessPage(0);
}

// Waits for OK, Shot or Cancel after all keys are released, animating the
// Return key gaiji; frames 0 waits forever.
static void M_Key(const uint16_t frames)
{
    m_Cutscene.endless = frames == 0;
    m_Cutscene.timeout = frames == 0 ? 999 : Math16_Wrap(frames);
    m_Cutscene.frame = 0;
    m_Cutscene.phase = CUT_RELEASE;
}

// Moves the pen past the glyph command just drawn, to the next row at the
// right edge or when the word that follows does not fit before the edge.
static void M_Advance(void)
{
    const TEXT_GLYPH *const cell = CutsceneAssets_GetCell(m_Cutscene.command);
    m_Cutscene.x += cell->advance;
    const int32_t word =
        CutsceneAssets_GetWordWidth(m_Cutscene.script, m_Cutscene.cursor);
    const bool wrap = Glyphs_ShouldWrapAfter(
        cell, m_Cutscene.x, word, CUT_NAME_LEFT, CUT_BOX_RIGHT);
    if (m_Cutscene.x >= CUT_BOX_RIGHT || wrap) {
        m_Cutscene.y += 16;
        m_Cutscene.x = CUT_NAME_LEFT;
    }
}

static void M_CopyPicture(void)
{
    Video_AccessPage(0);
    Video_CopyRect(
        1, CUT_PICTURE_LEFT, CUT_PICTURE_TOP, 320, 200, CUT_PICTURE_LEFT,
        CUT_PICTURE_TOP);
}

static RESULT M_QuarterPixel(
    const uint16_t quarter, const uint16_t x, const uint16_t row,
    uint8_t *const pixel)
{
    const size_t sx = quarter == 1 || quarter == 3 ? 320 : 0;
    const size_t sy = quarter == 2 || quarter == 3 ? 200 : 0;
    const PI_IMAGE *const picture = m_Cutscene.picture;
    const size_t offset = (sy + row) * 640 + sx + x;
    FAIL_IF(
        picture == nullptr
            || offset >= (size_t)picture->width * picture->height,
        "Cutscene quarter reads unloaded picture pixels at byte %u",
        m_Cutscene.command->offset);
    *pixel = picture->pixels[offset];
    return OK;
}

// Puts a quarter of the picture on page 1, through the picture mask cel
// when mask is below 4; quarter 4 and above fill the area black instead.
static RESULT M_PutQuarter(const uint16_t quarter, const uint8_t mask)
{
    Video_AccessPage(1);
    if (quarter >= 4) {
        const CLIP clip = { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT };
        Draw_BoxFill(
            &clip, CUT_PICTURE_LEFT, CUT_PICTURE_TOP, CUT_PICTURE_LEFT + 319,
            CUT_PICTURE_TOP + 199, 0);
        return OK;
    }
    for (uint16_t row = 0; row < 200; row++) {
        const uint8_t bits =
            mask < 4 ? (uint8_t)m_PictureMasks[mask][row & 3] : 0xff;
        for (uint16_t x = 0; x < 320; x++) {
            if ((bits & (0x80u >> (x & 7))) == 0) {
                continue;
            }
            uint8_t pixel = 0;
            MUST(M_QuarterPixel(quarter, x, row, &pixel));
            const uint32_t offset =
                (CUT_PICTURE_TOP + row) * VIDEO_WIDTH + CUT_PICTURE_LEFT + x;
            Video_WritePixel(offset, 0, pixel);
        }
    }
    return OK;
}

static void M_BeginBox(void)
{
    m_Cutscene.mask = m_Cutscene.fast_forward ? 4 : 0;
    m_Cutscene.phase = CUT_BOX_MASK;
}

static void M_Text(const CUT_COMMAND *const command)
{
    Video_ShowPage(0);
    Video_AccessPage(1);
    if (m_Cutscene.x == CUT_BOX_LEFT) {
        for (uint8_t i = 0; i < m_Cutscene.colors; i++) {
            if (m_Cutscene.color_keys[i] == command->code) {
                m_Cutscene.color = m_Cutscene.color_values[i];
                break;
            }
        }
    }
    Draw_Text(
        command->text.glyphs, command->text.count, m_Cutscene.x, m_Cutscene.y,
        m_Cutscene.color, (uint8_t)m_Cutscene.weight, 16,
        g_Session->options.fix_bold_text);
    Video_AccessPage(0);
}

static RESULT M_Command(const INPUT_SAMPLE *const sample)
{
    FAIL_IF(
        m_Cutscene.cursor >= m_Cutscene.script->commands.count,
        "Cutscene ended without a stop command");
    M_Sense(sample);
    m_Cutscene.fast_forward = (g_Input->actions & GAME_KEY_CANCEL) != 0;
    m_Cutscene.command =
        &m_Cutscene.script->commands.items[m_Cutscene.cursor++];
    const CUT_COMMAND *const command = m_Cutscene.command;
    const uint16_t value = command->values[0];
    switch (command->kind) {
    case CUT_TEXT:
        M_Text(command);
        M_Advance();
        break;
    case CUT_GAIJI: {
        Video_ShowPage(0);
        Video_AccessPage(1);
        const uint8_t glyph = (uint8_t)value;
        Draw_GaijiString(
            m_Cutscene.gaiji, m_Cutscene.x, m_Cutscene.y, 16, &glyph, 1,
            m_Cutscene.color);
        M_Advance();
        break;
    }
    case CUT_LINE:
        m_Cutscene.y += 16;
        m_Cutscene.x = CUT_BOX_LEFT;
        break;
    case CUT_COLOR:
        m_Cutscene.color = (uint8_t)value;
        break;
    case CUT_COLOR_MAP:
        ASSERT(m_Cutscene.colors < CUT_COLORS);
        m_Cutscene.color_keys[m_Cutscene.colors] = command->code;
        m_Cutscene.color_values[m_Cutscene.colors++] = (uint8_t)value;
        break;
    case CUT_WEIGHT:
        FAIL_IF(
            value >= 8, "Cutscene selects an unknown text effect at byte %u",
            command->offset);
        m_Cutscene.weight = value;
        break;
    case CUT_INTERVAL:
        m_Cutscene.interval = Math16_Wrap(value);
        break;
    case CUT_PAGE:
        Video_ShowPage(value & 1);
        break;
    case CUT_TONE:
        if (m_Cutscene.fast_forward) {
            Palette_SetTone(Math16_Wrap(value));
        } else {
            Wait_Delay(&m_Cutscene.wait, 1);
            m_Cutscene.phase = CUT_TONE_WAIT;
        }
        break;
    case CUT_BLACK_IN:
    case CUT_BLACK_OUT:
    case CUT_WHITE_IN:
    case CUT_WHITE_OUT:
        Fade_Begin(
            &m_Cutscene.fade,
            command->kind == CUT_BLACK_IN //
                ? PALETTE_FADE_FROM_BLACK
                : command->kind == CUT_BLACK_OUT //
                    ? PALETTE_FADE_TO_BLACK
                    : command->kind == CUT_WHITE_IN //
                        ? PALETTE_FADE_FROM_WHITE
                        : PALETTE_FADE_TO_WHITE,
            Math16_Wrap(value));
        m_Cutscene.phase = CUT_FADING;
        break;
    case CUT_MUSIC_FADE:
        FAIL_IF(
            value > UINT8_MAX,
            "Cutscene music fade selects another driver command at byte %u",
            command->offset);
        if (Audio_IsMusicOn()) {
            Audio_FadeSong((int8_t)(uint8_t)value);
        }
        break;
    case CUT_SHAKE:
        m_Cutscene.shake_step = 0;
        m_Cutscene.phase = CUT_SHAKING;
        break;
    case CUT_CLEAR:
        Video_AccessPage(1);
        Video_Clear();
        Video_AccessPage(0);
        Video_Clear();
        Video_Snap();
        break;
    case CUT_PICTURE_LOAD:
        m_Cutscene.picture = &command->picture;
        break;
    case CUT_PICTURE_FREE:
        m_Cutscene.picture = nullptr;
        break;
    case CUT_PICTURE_PALETTE:
    case CUT_PICTURE_SHOW:
    case CUT_PICTURE_SHOW_PALETTE:
        FAIL_IF(
            m_Cutscene.picture == nullptr,
            "Cutscene uses an unloaded picture at byte %u", command->offset);
        if (command->kind != CUT_PICTURE_SHOW) {
            Palette_Import(m_Cutscene.picture->palette);
            Palette_Show();
        }
        if (command->kind != CUT_PICTURE_PALETTE) {
            Video_AccessPage(1);
            Draw_Picture(m_Cutscene.picture, 0, 0);
            Video_CopyPage(0);
            Video_Snap();
        }
        break;
    case CUT_QUARTER:
        Wait_Delay(&m_Cutscene.wait, 1);
        m_Cutscene.phase = CUT_QUARTER_WAIT;
        break;
    case CUT_QUARTER_MASKED:
        m_Cutscene.mask = 0;
        m_Cutscene.phase = CUT_PICTURE_MASK;
        break;
    case CUT_MUSIC_LOAD: {
        Audio_StopSong();
        MUSIC_ID song;
        MUST(Audio_FindSong(command->name, &song));
        Audio_LoadSong(song);
        Audio_StartSong();
        break;
    }
    case CUT_MUSIC_STOP:
        Audio_StopSong();
        break;
    case CUT_MUSIC_START:
        Audio_StartSong();
        break;
    case CUT_EFFECT: {
        const uint8_t id = (uint8_t)value;
        FAIL_IF(
            Audio_AreEffectsOn() && id > 16,
            "Invalid cutscene sound effect at byte %u", command->offset);
        Audio_ForceEffect((AUDIO_EFFECT)id);
        break;
    }
    case CUT_STOP:
        m_Cutscene.phase = CUT_COMPLETE;
        break;
    case CUT_BOX:
    case CUT_KEY:
    case CUT_DELAY:
    case CUT_MEASURE:
    case CUT_SKIP:
        break;
    }
    if (command->box) {
        M_BeginBox();
    }
    return OK;
}

static void M_AfterBox(void)
{
    const CUT_COMMAND *const command = m_Cutscene.command;
    const bool wait = !m_Cutscene.fast_forward;
    m_Cutscene.phase = CUT_RUN;
    switch (command->kind) {
    case CUT_DELAY:
        if (wait) {
            Wait_Delay(&m_Cutscene.wait, command->values[0]);
        }
        break;
    case CUT_MEASURE:
        if (wait && Audio_IsMusicOn()) {
            m_Cutscene.phase = CUT_MUSIC_WAIT;
        } else if (wait) {
            Wait_Delay(&m_Cutscene.wait, command->values[1]);
        }
        break;
    case CUT_KEY:
        if (wait) {
            M_Key(command->values[0]);
        }
        break;
    case CUT_TEXT:
    case CUT_GAIJI:
        if (wait) {
            M_Key(0);
        } else {
            M_ResetCursor();
        }
        break;
    default:
        if (wait && !command->no_key) {
            M_Key(command->values[0]);
        } else {
            M_ClearBox();
        }
        break;
    }
}

static void M_AfterKey(void)
{
    m_Cutscene.phase = CUT_RUN;
    switch (m_Cutscene.command->kind) {
    case CUT_KEY:
        break;
    case CUT_TEXT:
    case CUT_GAIJI:
        M_ResetCursor();
        break;
    default:
        M_ClearBox();
        break;
    }
}

static bool M_Press(const INPUT_SAMPLE *const sample)
{
    M_Sense(sample);
    Video_AccessPage(0);
    Video_RestoreRect16(CUT_KEY_LEFT, m_Cutscene.y, 16, 16);
    const uint16_t keys = GAME_KEY_OK | GAME_KEY_SHOT | GAME_KEY_CANCEL;
    if (m_Cutscene.timeout <= 0 || (g_Input->actions & keys) != 0) {
        return true;
    }
    const uint8_t glyph = (uint8_t)(CUT_KEY_GAIJI + m_Cutscene.frame / 8 % 4);
    Draw_GaijiString(
        m_Cutscene.gaiji, CUT_KEY_LEFT, m_Cutscene.y, 16, &glyph, 1, 15);
    m_Cutscene.frame++;
    if (!m_Cutscene.endless) {
        m_Cutscene.timeout--;
    }
    Wait_Delay(&m_Cutscene.wait, 1);
    return false;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_Ready(&m_Cutscene.wait)) {
            return OK;
        }
        m_Cutscene.wait.kind = WAIT_READY;
        switch (m_Cutscene.phase) {
        case CUT_RUN:
            MUST(M_Command(sample));
            break;
        case CUT_BOX_MASK:
            if (m_Cutscene.mask < 4) {
                M_BoxMask(m_Cutscene.mask++);
                Wait_Delay(&m_Cutscene.wait, (uint16_t)m_Cutscene.interval);
            } else {
                M_BoxMask(4);
                Wait_Delay(&m_Cutscene.wait, 1);
                m_Cutscene.phase = CUT_AFTER_BOX;
            }
            break;
        case CUT_AFTER_BOX:
            M_AfterBox();
            break;
        case CUT_RELEASE:
            M_Sense(sample);
            if (g_Input->actions != 0) {
                Wait_Delay(&m_Cutscene.wait, 1);
            } else {
                m_Cutscene.phase = CUT_PRESS;
            }
            break;
        case CUT_PRESS:
            if (M_Press(sample)) {
                m_Cutscene.phase = CUT_AFTER_KEY;
            }
            break;
        case CUT_AFTER_KEY:
            M_AfterKey();
            break;
        case CUT_FADING:
            if (!Fade_Update(&m_Cutscene.fade)) {
                return OK;
            }
            m_Cutscene.phase = CUT_RUN;
            break;
        case CUT_TONE_WAIT:
            Palette_SetTone(Math16_Wrap(m_Cutscene.command->values[0]));
            m_Cutscene.phase = CUT_RUN;
            break;
        case CUT_SHAKING:
            if (m_Cutscene.shake_step > m_Cutscene.command->values[0]) {
                Video_ScrollUp(0);
                m_Cutscene.phase = CUT_RUN;
            } else {
                Video_ScrollUp((m_Cutscene.shake_step++ & 1) != 0 ? 4 : 396);
                if (!m_Cutscene.fast_forward) {
                    Wait_Delay(&m_Cutscene.wait, 1);
                }
            }
            break;
        case CUT_QUARTER_WAIT:
            Video_ShowPage(0);
            MUST(M_PutQuarter(m_Cutscene.command->values[0], 4));
            M_CopyPicture();
            m_Cutscene.phase = CUT_RUN;
            break;
        case CUT_PICTURE_MASK: {
            const uint16_t quarter = m_Cutscene.command->values[0];
            if (m_Cutscene.mask < 4) {
                MUST(M_PutQuarter(quarter, m_Cutscene.mask++));
                M_CopyPicture();
                if (!m_Cutscene.fast_forward) {
                    Wait_Delay(&m_Cutscene.wait, m_Cutscene.command->values[1]);
                }
            } else {
                MUST(M_PutQuarter(quarter, 4));
                Wait_Delay(&m_Cutscene.wait, 1);
                m_Cutscene.phase = CUT_PICTURE_SETTLE;
            }
            break;
        }
        case CUT_PICTURE_SETTLE:
            M_CopyPicture();
            m_Cutscene.phase = CUT_RUN;
            break;
        case CUT_MUSIC_WAIT:
            if (Audio_GetSongMeasure() < m_Cutscene.command->values[0]) {
                return OK;
            }
            m_Cutscene.phase = CUT_RUN;
            break;
        case CUT_COMPLETE:
            return OK;
        }
    }
}

static CUT_ENDING M_Ending(const END_SEQUENCE sequence)
{
    switch (sequence) {
    case END_SEQUENCE_BAD:
        return CUT_ENDING_BAD;
    case END_SEQUENCE_EXTRA:
        return CUT_ENDING_EXTRA;
    default:
        return CUT_ENDING_GOOD;
    }
}

static void M_SceneUpdate(void)
{
    if (m_Cutscene.failed || m_Cutscene.phase == CUT_COMPLETE) {
        return;
    }
    const RESULT result = M_Update(g_InputSample);
    m_Cutscene.failed = !Result_Log(result, LOG_LEVEL_ERROR);
    if (m_Cutscene.failed) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (m_Cutscene.phase == CUT_COMPLETE) {
        const bool extra = g_Session->end_sequence == END_SEQUENCE_EXTRA;
        Scene_Notify(
            extra ? SCENE_EVENT_OPEN_ALL_CAST : SCENE_EVENT_OPEN_STAFF_ROLL);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    const SESSION *const session = g_Session;
    ASSERT(session->character < CHARACTER_COUNT);
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
    const CUT_ENDING ending = M_Ending(session->end_sequence);
    m_Cutscene.script = &g_Assets->cutscene.scripts[ending][session->character];
    m_Cutscene.gaiji = g_Assets->opening.gaiji;
    M_ResetCursor();
    m_Cutscene.interval = 2;
    m_Cutscene.color = 15;
    m_Cutscene.weight = 2;
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
}

const SCENE_STRATEGY g_SceneCutscene = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
