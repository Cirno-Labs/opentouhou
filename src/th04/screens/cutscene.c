#include "th04/screens/cutscene.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/loaders/scripts.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    CUT_SKIP,
    CUT_TEXT,
    CUT_LINE,
    CUT_BOX,
    CUT_COLOR,
    CUT_WEIGHT,
    CUT_INTERVAL,
    CUT_PAGE,
    CUT_TONE,
    CUT_BLACK_IN,
    CUT_BLACK_OUT,
    CUT_WHITE_IN,
    CUT_WHITE_OUT,
    CUT_MUSIC_FADE,
    CUT_GAIJI,
    CUT_SHAKE,
    CUT_KEY,
    CUT_CLEAR,
    CUT_PICTURE_LOAD,
    CUT_PICTURE_FREE,
    CUT_PICTURE_PALETTE,
    CUT_PICTURE_SHOW,
    CUT_PICTURE_SHOW_PALETTE,
    CUT_QUARTER,
    CUT_QUARTER_MASKED,
    CUT_DELAY,
    CUT_MEASURE,
    CUT_MUSIC_LOAD,
    CUT_MUSIC_STOP,
    CUT_MUSIC_START,
    CUT_EFFECT,
    CUT_STOP,
} CUT_COMMAND_KIND;

typedef struct {
    CUT_COMMAND_KIND kind;
    uint16_t values[2];
    uint16_t offset;
    bool box;
    bool no_key;
    FONTS_TEXT text;
    PI_IMAGE picture;
    char name[37];
} CUT_COMMAND;

typedef ARRAY(CUT_COMMAND) CUT_COMMANDS;

typedef struct {
    CUT_COMMANDS commands;
} CUT_SCRIPT;

struct CUTSCENE_DATA {
    CUT_SCRIPT scripts[CHARACTER_COUNT][SHOT_COUNT][2];
};

typedef struct {
    READER reader;
    VFS *files;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    uint16_t number_default;
    int16_t x;
    int16_t y;
} CUT_LOADER;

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
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE fade;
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

static bool M_Separator(const uint8_t value)
{
    return value <= 32 || value == 127;
}

static uint8_t M_Lower(const uint8_t value)
{
    return value >= 'A' && value <= 'Z' ? value + 'a' - 'A' : value;
}

static uint8_t M_Peek(CUT_LOADER *const loader)
{
    if (Reader_Remaining(&loader->reader) == 0) {
        return 0;
    }
    const size_t at = Reader_Tell(&loader->reader);
    const uint8_t value = Reader_ReadU8(&loader->reader);
    Reader_Seek(&loader->reader, at);
    return value;
}

static uint16_t M_Number(CUT_LOADER *const loader)
{
    uint16_t number = 0;
    uint8_t digits = 0;
    while (digits < 3) {
        const uint8_t value = M_Peek(loader);
        if (value < '0' || value > '9') {
            break;
        }
        Reader_Skip(&loader->reader, 1);
        number = number * 10 + value - '0';
        digits++;
    }
    return digits == 0 ? loader->number_default : number;
}

static uint16_t M_First(CUT_LOADER *const loader, const uint16_t fallback)
{
    loader->number_default = fallback;
    return M_Number(loader);
}

static uint16_t M_Second(CUT_LOADER *const loader)
{
    if (M_Peek(loader) != ',') {
        return loader->number_default;
    }
    Reader_Skip(&loader->reader, 1);
    return M_Number(loader);
}

static RESULT M_Name(CUT_LOADER *const loader, char out[37])
{
    char bytes[12];
    size_t length = 0;
    while (length < sizeof(bytes)) {
        const uint8_t value = Reader_ReadU8(&loader->reader);
        MUST(Reader_Result(&loader->reader));
        if (M_Separator(value)) {
            break;
        }
        bytes[length++] = (char)value;
    }
    FAIL_IF(length == 0, "Empty cutscene resource name");
    char *text;
    MUST(Cp932_Decode(bytes, length, &text));
    memcpy(out, text, strlen(text) + 1);
    Mem_Free(text);
    return OK;
}

static void M_CompileBox(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    command->box = true;
    if (M_Peek(loader) == '-') {
        Reader_Skip(&loader->reader, 1);
        command->no_key = true;
    } else {
        command->values[0] = M_First(loader, 0);
    }
    loader->x = 80;
    loader->y = 320;
}

static void M_CompileAdvance(
    CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    loader->x += 16;
    if (loader->x >= 560) {
        loader->y += 16;
        loader->x = 144;
        if (loader->y >= 384) {
            command->box = true;
            loader->x = 80;
            loader->y = 320;
        }
    }
}

static RESULT M_Opcode(CUT_LOADER *const loader, CUT_COMMAND *const command)
{
    const uint8_t op = M_Lower(Reader_ReadU8(&loader->reader));
    const uint8_t sub = M_Peek(loader);
    switch (op) {
    case 'n':
        loader->y += 16;
        loader->x = 80;
        command->kind = CUT_LINE;
        if (loader->y < 384) {
            break;
        }
        [[fallthrough]];
    case 's':
        command->kind = CUT_BOX;
        M_CompileBox(loader, command);
        break;
    case 'c':
        command->kind = CUT_COLOR;
        command->values[0] = M_First(loader, 15);
        break;
    case 'b':
        command->kind = CUT_WEIGHT;
        command->values[0] = M_First(loader, 2);
        break;
    case 'v':
        if (sub == 'p') {
            Reader_Skip(&loader->reader, 1);
            command->kind = CUT_PAGE;
            command->values[0] = M_First(loader, 0);
        } else {
            command->kind = CUT_INTERVAL;
            command->values[0] = M_First(loader, 1);
        }
        break;
    case 'w':
        if (M_Lower(sub) == 'i' || M_Lower(sub) == 'o') {
            Reader_Skip(&loader->reader, 1);
            command->kind = M_Lower(sub) == 'i' ? CUT_WHITE_IN : CUT_WHITE_OUT;
            command->values[0] = M_First(loader, 1);
        } else {
            command->box = true;
            loader->number_default = 64;
            if (M_Lower(sub) == 'm') {
                Reader_Skip(&loader->reader, 1);
                if (M_Peek(loader) == 'k') {
                    Reader_Skip(&loader->reader, 1);
                }
                command->kind = CUT_MEASURE;
                command->values[0] = M_Number(loader);
                command->values[1] = M_Second(loader);
            } else {
                if (M_Lower(sub) == 'k') {
                    Reader_Skip(&loader->reader, 1);
                }
                command->kind = CUT_DELAY;
                command->values[0] = M_Number(loader);
            }
        }
        break;
    case 't':
        command->kind = CUT_TONE;
        command->values[0] = M_First(loader, 100);
        break;
    case 'f':
        if (sub == 'i' || sub == 'o' || sub == 'm') {
            Reader_Skip(&loader->reader, 1);
            command->kind = sub == 'i' //
                ? CUT_BLACK_IN
                : sub == 'o' //
                    ? CUT_BLACK_OUT
                    : CUT_MUSIC_FADE;
            command->values[0] = M_First(loader, 1);
        }
        break;
    case 'g':
        if (sub == 'a') {
            Reader_Skip(&loader->reader, 1);
            command->kind = CUT_GAIJI;
            command->values[0] = M_First(loader, 0);
            M_CompileAdvance(loader, command);
        } else {
            command->kind = CUT_SHAKE;
            command->values[0] = M_First(loader, 8);
        }
        break;
    case 'k':
        command->kind = CUT_KEY;
        command->values[0] = M_First(loader, 0);
        break;
    case '@':
        command->kind = CUT_CLEAR;
        break;
    case 'p':
        if (sub == '=' || sub == '@' || sub == '-' || sub == 'p'
            || sub == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = sub == '=' //
                ? CUT_PICTURE_SHOW_PALETTE
                : sub == '@' //
                    ? CUT_PICTURE_SHOW
                    : sub == '-' //
                        ? CUT_PICTURE_FREE
                        : sub == 'p' //
                            ? CUT_PICTURE_PALETTE
                            : CUT_PICTURE_LOAD;
            if (sub == ',') {
                MUST(M_Name(loader, command->name));
                char path[48];
                snprintf(path, sizeof(path), "op/%s", command->name);
                MUST(Pictures_Load(
                    loader->files, path, loader->allocator, &command->picture));
                FAIL_IF(
                    command->picture.width > VIDEO_WIDTH
                        || command->picture.height > VIDEO_HEIGHT,
                    "Cutscene picture exceeds 640 by 400: %s", path);
            }
        }
        break;
    case '=':
        loader->number_default = 4;
        if (sub == '=') {
            Reader_Skip(&loader->reader, 1);
            command->kind = CUT_QUARTER_MASKED;
            command->values[0] = M_Number(loader);
            loader->number_default = 1;
            command->values[1] = M_Second(loader);
        } else {
            command->kind = CUT_QUARTER;
            command->values[0] = M_Number(loader);
        }
        break;
    case 'm':
        if (sub == '$' || sub == '*' || sub == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = sub == '$' //
                ? CUT_MUSIC_STOP
                : sub == '*' //
                    ? CUT_MUSIC_START
                    : CUT_MUSIC_LOAD;
            if (sub == ',') {
                MUST(M_Name(loader, command->name));
            }
        }
        break;
    case 'e':
        command->kind = CUT_EFFECT;
        command->values[0] = M_Number(loader);
        break;
    case '$':
        command->kind = CUT_STOP;
        break;
    }
    return Reader_Result(&loader->reader);
}

static RESULT M_Compile(CUT_LOADER *const loader, CUT_SCRIPT *const script)
{
    while (Reader_Remaining(&loader->reader) != 0) {
        CUT_COMMAND *const command = Array_AddOne(&script->commands);
        memset(command, 0, sizeof(*command));
        command->offset = (uint16_t)Reader_Tell(&loader->reader);
        const uint8_t value = Reader_ReadU8(&loader->reader);
        if (M_Separator(value)) {
            continue;
        }
        if (value == '\\') {
            MUST(M_Opcode(loader, command));
            if (command->kind == CUT_STOP) {
                return OK;
            }
        } else {
            const char unit[2] = {
                (char)value,
                (char)Reader_ReadU8(&loader->reader),
            };
            MUST(Reader_Result(&loader->reader));
            char *text;
            MUST(Cp932_Decode(unit, sizeof(unit), &text));
            const RESULT result = Fonts_LoadText(
                loader->font, text, loader->allocator, &command->text);
            Mem_Free(text);
            MUST(result);
            command->kind = CUT_TEXT;
            M_CompileAdvance(loader, command);
        }
    }
    return FAIL("Cutscene lacks a stop command");
}

static RESULT M_LoadScript(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const char *const path,
    CUT_SCRIPT *const script)
{
    Array_Init(&script->commands, allocator);
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    SCRIPT_TEXT source;
    RESULT result = Scripts_LoadText(&reader, &g_HeapAllocator, &source);
    Reader_Close(&reader);
    MUST(result);
    char *bytes;
    result = Cp932_Encode(source.text, source.size, &bytes);
    Scripts_FreeText(&source, &g_HeapAllocator);
    MUST(result);
    const size_t size = strlen(bytes);
    if (size > 8192) {
        Mem_Free(bytes);
        return FAIL("Cutscene exceeds 8192 encoded bytes: %s", path);
    }
    CUT_LOADER loader = {
        .files = files,
        .font = font,
        .allocator = allocator,
        .x = 80,
        .y = 320,
    };
    Reader_OpenBuffer(&loader.reader, bytes, size, path);
    result = M_Compile(&loader, script);
    Reader_Close(&loader.reader);
    Mem_Free(bytes);
    return result;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    CUTSCENE_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t shot = 0; shot < SHOT_COUNT; shot++) {
            for (size_t ending = 0; ending < 2; ending++) {
                char path[32];
                snprintf(
                    path, sizeof(path), "op/_ED%zu%zu%zu.TXT", character, shot,
                    ending);
                MUST(M_LoadScript(
                    files, font, allocator, path,
                    &data->scripts[character][shot][ending]));
            }
        }
    }
    return OK;
}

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
    m_Cutscene.x = 80;
    m_Cutscene.y = 320;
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
    Input_Reset(m_Cutscene.input, sample);
    Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, 1);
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

static void M_Advance(void)
{
    m_Cutscene.x += 16;
    if (m_Cutscene.x >= 560) {
        m_Cutscene.y += 16;
        m_Cutscene.x = 144;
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
    Input_Reset(m_Cutscene.input, sample);
    m_Cutscene.fast_forward =
        (m_Cutscene.input->actions & GAME_KEY_CANCEL) != 0;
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
            m_Cutscene.y, m_Cutscene.color, scaled / 2, 16);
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
        Draw_Gaiji(
            m_Cutscene.gaiji, &glyph, 1, m_Cutscene.x, m_Cutscene.y, 16,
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
            Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, 1);
            m_Cutscene.phase = CUT_TONE_WAIT;
        }
        break;
    case CUT_BLACK_IN:
    case CUT_BLACK_OUT:
    case CUT_WHITE_IN:
    case CUT_WHITE_OUT:
        Palette_BeginFade(
            &m_Cutscene.fade, m_Cutscene.clock,
            command->kind == CUT_BLACK_IN //
                ? PALETTE_BLACK_IN
                : command->kind == CUT_BLACK_OUT //
                    ? PALETTE_BLACK_OUT
                    : command->kind == CUT_WHITE_IN //
                        ? PALETTE_WHITE_IN
                        : PALETTE_WHITE_OUT,
            Math16_Wrap(value));
        m_Cutscene.phase = CUT_FADING;
        break;
    case CUT_MUSIC_FADE:
        if (g_Audio->music != MUSIC_OFF) {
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
    case CUT_MUSIC_LOAD:
        Audio_StopSong();
        MUST(Audio_LoadSong(command->name));
        Audio_StartSong();
        break;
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
                g_Audio->effects != EFFECTS_OFF && id > 16,
                "Invalid cutscene sound effect at byte %u", command->offset);
            Audio_PlayEffect(id);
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
            if (command->kind == CUT_MEASURE && g_Audio->music != MUSIC_OFF) {
                m_Cutscene.phase = CUT_MUSIC_WAIT;
            } else {
                Wait_Delay(
                    &m_Cutscene.wait, m_Cutscene.clock,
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
        if (!Wait_IsReady(&m_Cutscene.wait, m_Cutscene.clock)) {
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
                Wait_Delay(
                    &m_Cutscene.wait, m_Cutscene.clock,
                    (uint16_t)m_Cutscene.interval);
            } else {
                m_Cutscene.phase = CUT_AFTER_BOX;
            }
            break;
        case CUT_AFTER_BOX:
            M_AfterBox(sample);
            break;
        case CUT_RELEASE:
        case CUT_PRESS: {
            Input_Accumulate(m_Cutscene.input, sample);
            const bool pressed = m_Cutscene.input->actions != 0;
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
            if (!Palette_UpdateFade(&m_Cutscene.fade, m_Cutscene.clock)) {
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
                    Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, 1);
                }
            }
            break;
        case CUT_PICTURE_MASK:
            if (m_Cutscene.mask < 4) {
                MUST(M_PictureMask());
                m_Cutscene.mask++;
                if (!m_Cutscene.fast_forward) {
                    Wait_Delay(
                        &m_Cutscene.wait, m_Cutscene.clock,
                        m_Cutscene.command->values[1]);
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

RESULT Cutscene_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        Cutscene_Free(out, allocator);
    }
    return result;
}

void Cutscene_Free(
    CUTSCENE_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Cutscene.assets != assets);
    CUTSCENE_DATA *const data = (CUTSCENE_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            for (size_t shot = 0; shot < SHOT_COUNT; shot++) {
                for (size_t ending = 0; ending < 2; ending++) {
                    CUT_COMMANDS *const commands =
                        &data->scripts[character][shot][ending].commands;
                    for (int32_t i = 0; i < commands->count; i++) {
                        Fonts_FreeText(&commands->items[i].text, allocator);
                        Pictures_Free(&commands->items[i].picture, allocator);
                    }
                    Array_Free(commands);
                }
            }
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}

void Cutscene_Begin(
    const CUTSCENE_ASSETS *const assets, const SESSION *const session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Cutscene.assets == nullptr && assets->data != nullptr);
    ASSERT(session->character < CHARACTER_COUNT && session->shot < SHOT_COUNT);
    ASSERT(session->ending_type == '0' || session->ending_type == '1');
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
    m_Cutscene.assets = assets;
    m_Cutscene.script =
        &assets->data->scripts[session->character][session->shot]
                              [session->ending_type - '0'];
    m_Cutscene.gaiji = gaiji;
    m_Cutscene.clock = clock;
    m_Cutscene.input = input;
    m_Cutscene.picture = &m_Cutscene.empty_picture;
    m_Cutscene.x = 80;
    m_Cutscene.y = 320;
    m_Cutscene.interval = 1;
    m_Cutscene.color = 15;
    m_Cutscene.weight = 2;
    M_Snapshot();
}

RESULT Cutscene_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Cutscene.assets != nullptr);
    *complete = false;
    FAIL_IF(m_Cutscene.failed, "Cutscene requires End after failure");
    const RESULT result = M_Update(sample);
    m_Cutscene.failed = !IS_OK(result);
    *complete = m_Cutscene.phase == CUT_COMPLETE;
    return result;
}

void Cutscene_End(void)
{
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
}
