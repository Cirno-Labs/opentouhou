#include "th04/scenes/cutscene.h"

#include "th04/assets/loaders/scripts.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <stdio.h>
#include <string.h>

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
    CUT_PICTURE_MASK,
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
    const CUTSCENE_ASSETS *assets;
    const CUT_SCRIPT *script;
    const CUT_COMMAND *command;
    const PI_IMAGE *picture;
    PI_IMAGE empty_picture;
    const TEXT_GLYPH *gaiji;
    WAIT wait;
    FADE fade;
    uint8_t background[4][3840];
    int32_t cursor;
    int16_t x;
    int16_t y;
    int16_t interval;
    int16_t timeout;
    int16_t elapsed;
    uint16_t weight;
    uint16_t shake_step;
    uint8_t color;
    uint8_t mask;
    CUT_PHASE phase;
    bool fast_forward;
    bool pixels_owned;
    bool failed;
} m_Cutscene;

static void M_Snapshot(void)
{
    Video_AccessPage(0);
    for (uint8_t plane = 0; plane < 4; plane++) {
        for (uint16_t row = 0; row < 64; row++) {
            for (uint16_t byte = 0; byte < 60; byte++) {
                m_Cutscene.background[plane][row * 60 + byte] =
                    Video_ReadPlaneByte(0, plane, (320 + row) * 80 + 10 + byte);
            }
        }
    }
}

static void M_Restore(void)
{
    for (uint8_t plane = 0; plane < 4; plane++) {
        for (uint16_t row = 0; row < 64; row++) {
            for (uint16_t byte = 0; byte < 60; byte++) {
                Video_WritePlaneByte(
                    plane, (320 + row) * 80 + 10 + byte,
                    m_Cutscene.background[plane][row * 60 + byte]);
            }
        }
    }
}

static void M_ClearBox(void)
{
    m_Cutscene.x = CUT_BOX_LEFT;
    m_Cutscene.y = CUT_BOX_TOP;
    Video_AccessPage(1);
    M_Restore();
    Video_AccessPage(0);
    M_Restore();
}

static void M_BoxMask(const uint8_t mask)
{
    for (uint16_t row = 0; row < 64; row++) {
        const uint8_t bits = (uint8_t)m_BoxMasks[mask][row & 3];
        for (uint16_t x = 0; x < 480; x++) {
            if ((bits & (0x80u >> (x & 7))) != 0) {
                const uint32_t offset = (320 + row) * VIDEO_WIDTH + 80 + x;
                Video_AccessPage(1);
                const uint8_t pixel = g_Video->pages[1][offset];
                Video_AccessPage(0);
                Video_WritePixel(offset, 0, pixel);
            }
        }
    }
    Video_AccessPage(0);
}

static void M_Poll(const INPUT_SAMPLE *const sample, const CUT_PHASE phase)
{
    Input_KeepSample(sample);
    Wait_Delay(&m_Cutscene.wait, 1);
    m_Cutscene.phase = phase;
}

static void M_Key(const INPUT_SAMPLE *const sample, const uint16_t timeout)
{
    if (m_Cutscene.fast_forward) {
        m_Cutscene.phase = CUT_AFTER_KEY;
        return;
    }
    m_Cutscene.timeout = Math16_Wrap(timeout);
    m_Cutscene.elapsed = 0;
    M_Poll(sample, CUT_RELEASE);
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
    Video_AccessPage(1);
    Video_CopyRect(0, 160, 64, 320, 200, 160, 64);
    Video_AccessPage(0);
}

static RESULT M_QuarterPixel(
    const uint16_t x, const uint16_t row, uint8_t *const pixel)
{
    const uint16_t quarter = m_Cutscene.command->values[0];
    const size_t sx = quarter == 1 || quarter == 3 ? 320 : 0;
    const size_t sy = quarter == 2 || quarter == 3 ? 200 : 0;
    const PI_IMAGE *const picture = m_Cutscene.picture;
    const size_t offset = (sy + row) * 640 + sx + x;
    FAIL_IF(
        !m_Cutscene.pixels_owned
            || offset >= (size_t)picture->width * picture->height,
        "Cutscene quarter reads unowned picture pixels at byte %u",
        m_Cutscene.command->offset);
    *pixel = picture->pixels[offset];
    return OK;
}

static RESULT M_Quarter(void)
{
    Video_ShowPage(1);
    Video_AccessPage(0);
    if (m_Cutscene.command->kind == CUT_QUARTER
        && m_Cutscene.command->values[0] >= 4) {
        const CLIP clip = { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT };
        Draw_BoxFill(&clip, 160, 64, 479, 263, 0);
    } else {
        for (uint16_t row = 0; row < 200; row++) {
            for (uint16_t x = 0; x < 320; x++) {
                uint8_t pixel = 0;
                MUST(M_QuarterPixel(x, row, &pixel));
                Video_WritePixel((64 + row) * VIDEO_WIDTH + 160 + x, 0, pixel);
            }
        }
    }
    Video_ShowPage(0);
    M_CopyPicture();
    return OK;
}

static RESULT M_PictureMask(void)
{
    Video_ShowPage(1);
    Video_AccessPage(0);
    for (uint16_t row = 0; row < 200; row++) {
        const uint16_t mask = m_PictureMasks[m_Cutscene.mask][row & 3];
        for (uint16_t x = 0; x < 320; x++) {
            uint8_t pixel = 0;
            MUST(M_QuarterPixel(x, row, &pixel));
            Video_WritePixel(400 * VIDEO_WIDTH + x, 0, pixel);
        }
        for (uint16_t x = 0; x < 320; x++) {
            const uint8_t bits = (uint8_t)(mask >> ((x & 8) != 0 ? 8 : 0));
            if ((bits & (0x80u >> (x & 7))) != 0) {
                Video_WritePixel(
                    (64 + row) * VIDEO_WIDTH + 160 + x, 0,
                    g_Video->pages[0][400 * VIDEO_WIDTH + x]);
            }
        }
    }
    Video_ShowPage(0);
    M_CopyPicture();
    return OK;
}

static RESULT M_Command(const INPUT_SAMPLE *const sample)
{
    FAIL_IF(
        m_Cutscene.cursor >= m_Cutscene.script->commands.count,
        "Cutscene ended without a stop command");
    Input_KeepSample(sample);
    m_Cutscene.fast_forward = (g_Input->actions & GAME_KEY_CANCEL) != 0;
    m_Cutscene.command =
        &m_Cutscene.script->commands.items[m_Cutscene.cursor++];
    const CUT_COMMAND *const command = m_Cutscene.command;
    const uint16_t value = command->values[0];
    switch (command->kind) {
    case CUT_TEXT: {
        Video_ShowPage(0);
        Video_AccessPage(1);
        const uint16_t scaled = (uint16_t)(m_Cutscene.weight * 2u);
        FAIL_IF(
            scaled >= 16,
            "Cutscene text effect reads an unowned selector at byte %u",
            command->offset);
        Draw_Text(
            command->text.glyphs, command->text.count, m_Cutscene.x,
            m_Cutscene.y, m_Cutscene.color, scaled / 2, 16,
            g_Session->options.fix_bold_text);
        M_Advance();
        break;
    }
    case CUT_GAIJI: {
        Video_AccessPage(1);
        const uint16_t selector = (uint16_t)(value + 0x5680u) & 0xff7fu;
        FAIL_IF(
            (selector >> 8) != 0x56 && (selector >> 8) != 0x57,
            "Cutscene gaiji reads an unowned selector at byte %u",
            command->offset);
        const uint8_t glyph =
            (uint8_t)((selector >> 8 == 0x57 ? 128 : 0) + (selector & 0x7f));
        Draw_GaijiString(
            m_Cutscene.gaiji, m_Cutscene.x, m_Cutscene.y, 16, &glyph, 1,
            m_Cutscene.color);
        M_Advance();
        break;
    }
    case CUT_LINE:
        m_Cutscene.y += 16;
        m_Cutscene.x = 80;
        break;
    case CUT_COLOR:
        m_Cutscene.color = (uint8_t)value;
        break;
    case CUT_WEIGHT:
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
        if (Audio_IsMusicOn()) {
            const uint16_t driver = (uint16_t)(0x200u + value);
            FAIL_IF(
                (driver >> 8) != 2,
                "Cutscene music fade selects an unsupported driver command at "
                "byte %u",
                command->offset);
            Audio_FadeSong((int8_t)(uint8_t)driver);
        }
        break;
    case CUT_SHAKE:
        m_Cutscene.shake_step = 0;
        m_Cutscene.phase = CUT_SHAKING;
        break;
    case CUT_KEY:
        M_Key(sample, value);
        break;
    case CUT_CLEAR:
        Video_AccessPage(1);
        Video_Clear();
        Video_AccessPage(0);
        Video_Clear();
        break;
    case CUT_PICTURE_LOAD:
        m_Cutscene.picture = &command->picture;
        m_Cutscene.pixels_owned = true;
        break;
    case CUT_PICTURE_FREE:
        m_Cutscene.pixels_owned = false;
        break;
    case CUT_PICTURE_PALETTE:
        Palette_Import(m_Cutscene.picture->palette);
        Palette_Show();
        break;
    case CUT_PICTURE_SHOW:
    case CUT_PICTURE_SHOW_PALETTE:
        Video_AccessPage(1);
        if (command->kind == CUT_PICTURE_SHOW_PALETTE) {
            Palette_Import(m_Cutscene.picture->palette);
            Palette_Show();
        }
        FAIL_IF(
            m_Cutscene.picture->height != 0 && !m_Cutscene.pixels_owned,
            "Cutscene reads released picture pixels at byte %u",
            command->offset);
        Draw_Picture(m_Cutscene.picture, 0, 0, UINT16_MAX);
        Video_CopyPage(0);
        M_Snapshot();
        break;
    case CUT_QUARTER:
        MUST(M_Quarter());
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
        Audio_ResetEffects();
        const uint8_t id = (uint8_t)value;
        if (id != UINT8_MAX) {
            FAIL_IF(
                Audio_AreEffectsOn() && id > 16,
                "Invalid cutscene sound effect at byte %u", command->offset);
            Audio_PlayEffect((AUDIO_EFFECT)id);
        }
        Audio_UpdateEffects();
        break;
    }
    case CUT_STOP:
        M_Restore();
        m_Cutscene.phase = CUT_COMPLETE;
        break;
    case CUT_BOX:
    case CUT_DELAY:
    case CUT_MEASURE:
    case CUT_SKIP:
        break;
    }
    if (command->box) {
        m_Cutscene.mask = m_Cutscene.fast_forward ? 4 : 0;
        m_Cutscene.phase = CUT_BOX_MASK;
    }
    return OK;
}

static void M_AfterBox(const INPUT_SAMPLE *const sample)
{
    const CUT_COMMAND *const command = m_Cutscene.command;
    m_Cutscene.phase = CUT_RUN;
    if (command->kind == CUT_DELAY || command->kind == CUT_MEASURE) {
        if (!m_Cutscene.fast_forward) {
            if (command->kind == CUT_MEASURE && Audio_IsMusicOn()) {
                m_Cutscene.phase = CUT_MUSIC_WAIT;
            } else {
                Wait_Delay(
                    &m_Cutscene.wait,
                    command->values[command->kind == CUT_MEASURE ? 1 : 0]);
            }
        }
    } else if (command->no_key) {
        M_ClearBox();
    } else {
        M_Key(sample, command->kind == CUT_BOX ? command->values[0] : 0);
    }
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
            M_BoxMask(m_Cutscene.mask);
            if (m_Cutscene.mask++ < 4) {
                Wait_Delay(&m_Cutscene.wait, (uint16_t)m_Cutscene.interval);
            } else {
                m_Cutscene.phase = CUT_AFTER_BOX;
            }
            break;
        case CUT_AFTER_BOX:
            M_AfterBox(sample);
            break;
        case CUT_RELEASE:
        case CUT_PRESS: {
            Input_Accumulate(sample);
            const bool pressed = g_Input->actions != 0;
            if (m_Cutscene.phase == CUT_RELEASE) {
                if (pressed) {
                    M_Poll(sample, CUT_RELEASE);
                    return OK;
                }
                if (m_Cutscene.timeout == 0) {
                    m_Cutscene.timeout = 9999;
                }
                if (m_Cutscene.timeout >= 0) {
                    M_Poll(sample, CUT_PRESS);
                    return OK;
                }
            } else if (!pressed) {
                if (m_Cutscene.timeout != 9999) {
                    m_Cutscene.elapsed++;
                }
                if (m_Cutscene.elapsed < m_Cutscene.timeout) {
                    M_Poll(sample, CUT_PRESS);
                    return OK;
                }
            }
            m_Cutscene.phase = CUT_AFTER_KEY;
            break;
        }
        case CUT_AFTER_KEY:
            if (m_Cutscene.command->box) {
                M_ClearBox();
            }
            m_Cutscene.phase = CUT_RUN;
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
        case CUT_PICTURE_MASK:
            if (m_Cutscene.mask < 4) {
                MUST(M_PictureMask());
                m_Cutscene.mask++;
                if (!m_Cutscene.fast_forward) {
                    Wait_Delay(&m_Cutscene.wait, m_Cutscene.command->values[1]);
                }
            } else {
                MUST(M_Quarter());
                m_Cutscene.phase = CUT_RUN;
            }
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

// Borrows assets and gaiji until End.
// Requires active MAINE audio and initialized graphics and palette.
static void M_Begin(
    const CUTSCENE_ASSETS *const assets, const TEXT_GLYPH gaiji[256])
{
    const SESSION *const session = g_Session;
    ASSERT(m_Cutscene.assets == nullptr && assets->data != nullptr);
    ASSERT(session->character < CHARACTER_COUNT && session->shot < SHOT_COUNT);
    ASSERT(session->ending_type == '0' || session->ending_type == '1');
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
    m_Cutscene.assets = assets;
    m_Cutscene.script =
        &assets->data->scripts[session->character][session->shot]
                              [session->ending_type - '0'];
    m_Cutscene.gaiji = gaiji;
    m_Cutscene.picture = &m_Cutscene.empty_picture;
    m_Cutscene.x = CUT_BOX_LEFT;
    m_Cutscene.y = CUT_BOX_TOP;
    m_Cutscene.interval = 1;
    m_Cutscene.color = 15;
    m_Cutscene.weight = 2;
    M_Snapshot();
}

// Drains ready work through the next original wait or completion. Keeps
// picture metadata after pixel release. Reports unowned effect, CGROM,
// pixel and enabled non-fade driver aliases only at their actual use.
// Failure retains preceding effects and permits only End.
static RESULT M_Step(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Cutscene.assets != nullptr);
    *complete = false;
    FAIL_IF(m_Cutscene.failed, "Cutscene requires End after failure");
    const RESULT result = M_Update(sample);
    m_Cutscene.failed = !IS_OK(result);
    *complete = m_Cutscene.phase == CUT_COMPLETE;
    return result;
}

static void M_End(void)
{
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
}

static void M_SceneUpdate(void)
{
    bool complete;
    const RESULT result = M_Step(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_OPEN_STAFF_ROLL);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->cutscene, g_Assets->opening.gaiji);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneCutscene = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
