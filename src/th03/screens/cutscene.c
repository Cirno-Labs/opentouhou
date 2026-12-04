#include "th03/screens/cutscene.h"

#include "th03/assets/pictures.h"
#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/video.h"
#include "th03/session.h"
#include "th03/settings.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/string.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    CUTSCENE_RUN,
    CUTSCENE_DELAYING,
    CUTSCENE_RELEASING,
    CUTSCENE_PRESSING,
    CUTSCENE_WAITING_OK,
    CUTSCENE_WAITING_MEASURE,
    CUTSCENE_FADING,
    CUTSCENE_DONE,
} CUTSCENE_PHASE;

typedef enum {
    CUTSCENE_AFTER_NONE,
    CUTSCENE_AFTER_CLEAR,
    CUTSCENE_AFTER_GLYPH,
    CUTSCENE_AFTER_TONE,
    CUTSCENE_AFTER_MASK,
    CUTSCENE_AFTER_SHAKE,
    CUTSCENE_AFTER_SPEEDUP,
} CUTSCENE_AFTER;

typedef struct {
    const CUTSCENE_SCRIPT *script;
    const PI_IMAGE *picture;
    WAIT_CLOCK *clock;
    WAIT wait;
    PALETTE_FADE fade;
    uint64_t edge;
    CUTSCENE_PHASE phase;
    CUTSCENE_AFTER after;
    int32_t command;
    int16_t x;
    int16_t y;
    uint16_t interval;
    uint16_t timeout;
    uint16_t elapsed;
    uint16_t step;
    uint16_t last;
    uint16_t mask_delay;
    uint16_t tone;
    uint16_t keys;
    uint8_t quarter;
    uint8_t color;
    uint8_t weight;
    uint8_t speedup;
    bool fast;
    bool measure_key;
    bool confirm_held;
    uint8_t box[480 * 64];
} CUTSCENE;

typedef struct {
    char name[13];
    PI_IMAGE *image;
} CUTSCENE_PICTURE;

typedef ARRAY(CUTSCENE_PICTURE) PICTURE_ARRAY;
typedef ARRAY(CUTSCENE_COMMAND) COMMAND_ARRAY;

typedef struct {
    READER *reader;
    VFS *files;
    const TEXT_FONT *font;
    const TEXT_GLYPH *gaiji;
    const ALLOCATOR *allocator;
    PICTURE_ARRAY *pictures;
    uint16_t number_default;
    bool carry;
} SCRIPT_LOADER;

static CUTSCENE m_Cutscene;
static const uint16_t m_Masks[4][4] = {
    { 0, 0x1111, 0, 0x4444 },
    { 0x8888, 0x1111, 0x2222, 0x4444 },
    { 0xaaaa, 0x5555, 0xaaaa, 0x5555 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static const CLIP m_Screen = { 0, 0, 639, 399 };

static uint8_t M_Peek(READER *const reader)
{
    if (Reader_Remaining(reader) == 0) {
        return 0;
    }
    const size_t position = Reader_Tell(reader);
    const uint8_t value = Reader_ReadU8(reader);
    Reader_Seek(reader, position);
    return value;
}

static bool M_Digit(const uint8_t value)
{
    return value >= '0' && value <= '9';
}

static uint16_t M_Number(SCRIPT_LOADER *const loader)
{
    uint16_t value = 0;
    uint8_t digits = 0;
    while (digits < 3 && M_Digit(M_Peek(loader->reader))) {
        value = value * 10 + Reader_ReadU8(loader->reader) - '0';
        digits++;
    }
    loader->carry = digits >= 2;
    return digits == 0 ? loader->number_default : value;
}

static uint16_t M_First(SCRIPT_LOADER *const loader, const uint16_t fallback)
{
    loader->number_default = fallback;
    return M_Number(loader);
}

static uint16_t M_Second(SCRIPT_LOADER *const loader)
{
    if (M_Peek(loader->reader) != ',') {
        return loader->number_default;
    }
    Reader_Skip(loader->reader, 1);
    return M_Number(loader);
}

static RESULT M_Filename(READER *const reader, char out[13])
{
    size_t length = 0;
    while (length < 12) {
        const uint8_t value = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        if (value <= 32 || value == 127) {
            break;
        }
        FAIL_IF(value >= 128, "Invalid cutscene resource name");
        out[length++] = (char)value;
    }
    out[length] = '\0';
    FAIL_IF(length == 0, "Empty cutscene resource name");
    return OK;
}

static RESULT M_Picture(SCRIPT_LOADER *const loader, const PI_IMAGE **const out)
{
    char name[13];
    MUST(M_Filename(loader->reader, name));
    for (int32_t i = 0; i < loader->pictures->count; i++) {
        const CUTSCENE_PICTURE *const picture = &loader->pictures->items[i];
        if (Str_EqualIgnoreCase(picture->name, name)) {
            *out = picture->image;
            return OK;
        }
    }
    CUTSCENE_PICTURE picture = {};
    memcpy(picture.name, name, strlen(name) + 1);
    picture.image = Allocator_AllocZ(loader->allocator, sizeof(*picture.image));
    MUST(Pictures_Load(loader->files, name, loader->allocator, picture.image));
    FAIL_IF(
        picture.image->width != 640 || picture.image->height != 400,
        "Invalid cutscene picture geometry: %s", name);
    Array_Append(loader->pictures, picture);
    *out = picture.image;
    return OK;
}

static uint8_t M_Lower(const uint8_t value)
{
    return value >= 'A' && value <= 'Z' ? value + 'a' - 'A' : value;
}

static RESULT M_LoadCommand(
    SCRIPT_LOADER *const loader, CUTSCENE_COMMAND *const op)
{
    READER *const reader = loader->reader;
    const uint8_t command = M_Lower(Reader_ReadU8(reader));
    switch (command) {
    case 'n':
        op->kind = CUTSCENE_LINE;
        break;
    case 's':
        if (M_Peek(reader) == '-') {
            Reader_Skip(reader, 1);
            op->kind = CUTSCENE_CLEAR_TEXT;
        } else {
            op->kind = CUTSCENE_PAGE;
            op->value = M_First(loader, 0);
        }
        break;
    case 'c':
        op->kind = CUTSCENE_COLOR;
        op->value = M_First(loader, 15);
        break;
    case 'b':
        op->kind = CUTSCENE_WEIGHT;
        op->value = M_First(loader, 2);
        break;
    case 'w': {
        const uint8_t kind = M_Lower(M_Peek(reader));
        if (kind == 'i' || kind == 'o') {
            Reader_Skip(reader, 1);
            op->kind = kind == 'i' ? CUTSCENE_WHITE_IN : CUTSCENE_WHITE_OUT;
            op->value = M_First(loader, 1);
            break;
        }
        bool key = kind == 'k';
        if (kind == 'm') {
            Reader_Skip(reader, 1);
            key = M_Peek(reader) == 'k';
        }
        if (key) {
            Reader_Skip(reader, 1);
        }
        op->value = M_First(loader, 64);
        if (kind == 'm') {
            op->kind = key ? CUTSCENE_MEASURE_OK : CUTSCENE_MEASURE;
            op->second = M_Second(loader);
        } else {
            op->kind = key ? CUTSCENE_WAIT_OK : CUTSCENE_DELAY;
        }
        break;
    }
    case 'v':
        if (M_Peek(reader) == 'p') {
            Reader_Skip(reader, 1);
            op->kind = CUTSCENE_SHOW_PAGE;
            op->value = M_First(loader, 0);
        } else {
            op->kind = CUTSCENE_INTERVAL;
            op->value = M_First(loader, 1);
        }
        break;
    case 't':
        op->kind = CUTSCENE_TONE;
        op->value = M_First(loader, 100);
        break;
    case 'f': {
        const uint8_t kind = Reader_ReadU8(reader);
        FAIL_IF(
            kind != 'i' && kind != 'o' && kind != 'm', "Invalid cutscene fade");
        op->kind = kind == 'm' //
            ? CUTSCENE_MUSIC_FADE
            : kind == 'i' //
                ? CUTSCENE_BLACK_IN
                : CUTSCENE_BLACK_OUT;
        op->value = M_First(loader, 1);
        break;
    }
    case 'g':
        if (M_Peek(reader) == 'a') {
            Reader_Skip(reader, 1);
            const uint16_t id = M_First(loader, 0);
            const uint16_t back = (uint16_t)(id - 1 + loader->carry);
            FAIL_IF(id >= 256 || back >= 256, "Invalid cutscene gaiji");
            op->kind = CUTSCENE_GAIJI;
            op->data.gaiji[0] = &loader->gaiji[id];
            op->data.gaiji[1] = &loader->gaiji[back];
        } else {
            op->kind = CUTSCENE_SHAKE;
            op->value = M_First(loader, 8);
        }
        break;
    case 'k':
        op->kind = CUTSCENE_KEY;
        M_First(loader, 0);
        break;
    case '@':
        op->kind = CUTSCENE_CLEAR;
        break;
    case 'p': {
        const uint8_t kind = Reader_ReadU8(reader);
        switch (kind) {
        case ',':
            op->kind = CUTSCENE_PICTURE_SELECT;
            MUST(M_Picture(loader, &op->data.picture));
            break;
        case '=':
            op->kind = CUTSCENE_PICTURE_SHOW;
            break;
        case '@':
            op->kind = CUTSCENE_PICTURE_KEEP_PALETTE;
            break;
        case '-':
            op->kind = CUTSCENE_PICTURE_RELEASE;
            break;
        case 'p':
            op->kind = CUTSCENE_PICTURE_PALETTE;
            break;
        default:
            return FAIL("Invalid cutscene picture command");
        }
        break;
    }
    case '=':
        if (M_Peek(reader) == '=') {
            Reader_Skip(reader, 1);
            op->kind = CUTSCENE_MASKED_QUARTER;
            op->value = M_First(loader, 4);
            loader->number_default = 1;
            op->second = M_Second(loader);
            FAIL_IF(op->value >= 4, "Invalid masked cutscene quarter");
        } else {
            op->kind = CUTSCENE_QUARTER;
            op->value = M_First(loader, 4);
        }
        break;
    case 'm': {
        const uint8_t kind = Reader_ReadU8(reader);
        if (kind == ',') {
            char path[13];
            MUST(M_Filename(reader, path));
            op->kind = CUTSCENE_MUSIC_SWITCH;
            MUST(Data_FindMusic(path, &op->data.song));
        } else {
            FAIL_IF(
                kind != '$' && kind != '*', "Invalid cutscene music command");
            op->kind = kind == '$' ? CUTSCENE_MUSIC_STOP : CUTSCENE_MUSIC_START;
        }
        break;
    }
    case 'e':
        op->kind = CUTSCENE_EFFECT;
        op->value = M_Number(loader);
        break;
    case '$':
        op->kind = CUTSCENE_END;
        break;
    default:
        return FAIL("Unknown cutscene command: %c", command);
    }
    return Reader_Result(reader);
}

static RESULT M_Parse(
    SCRIPT_LOADER *const loader, COMMAND_ARRAY *const commands)
{
    READER *const reader = loader->reader;
    while (Reader_Remaining(reader) != 0) {
        const uint8_t value = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        if (value <= 32 || value == 127) {
            continue;
        }
        CUTSCENE_COMMAND command = {};
        if (value == '\\') {
            MUST(M_LoadCommand(loader, &command));
        } else {
            const char bytes[2] = { (char)value, (char)Reader_ReadU8(reader) };
            MUST(Reader_Result(reader));
            char *text;
            MUST(Cp932_Decode(bytes, sizeof(bytes), &text));
            command.kind = CUTSCENE_GLYPH;
            const RESULT result =
                Fonts_LoadGlyph(loader->font, text, &command.data.glyph);
            Mem_Free(text);
            MUST(result);
        }
        Array_Append(commands, command);
        if (command.kind == CUTSCENE_END) {
            return OK;
        }
    }
    return FAIL("Missing cutscene stop command");
}

static RESULT M_LoadScript(
    SCRIPT_LOADER *const loader, const char *const path,
    CUTSCENE_SCRIPT *const out)
{
    READER reader;
    MUST(Vfs_Open(loader->files, path, VFS_IN_MEMORY, &reader));
    loader->reader = &reader;
    loader->number_default = 0;
    COMMAND_ARRAY commands;
    Array_Init(&commands, &g_HeapAllocator);
    const RESULT result = M_Parse(loader, &commands);
    if (IS_OK(result)) {
        CUTSCENE_COMMAND *const storage = Allocator_Alloc(
            loader->allocator, commands.count * sizeof(*storage));
        memcpy(storage, commands.items, commands.count * sizeof(*storage));
        out->commands = storage;
        out->count = commands.count;
    }
    Array_Free(&commands);
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", path);
}

static RESULT M_LoadAll(SCRIPT_LOADER *const loader, CUTSCENE_ASSETS *const out)
{
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        char path[16];
        for (size_t part = 0; part < 2; part++) {
            snprintf(path, sizeof(path), "@%02zuDM%zu.TXT", character, part);
            MUST(M_LoadScript(loader, path, &out->dialogue[character][part]));
        }
        snprintf(path, sizeof(path), "@%02zuED.TXT", character);
        MUST(M_LoadScript(loader, path, &out->endings[character]));
    }
    return M_LoadScript(loader, "@99ED.TXT", &out->bonus);
}

RESULT Cutscene_Load(
    VFS *const files, const TEXT_FONT *const font, const TEXT_GLYPH gaiji[256],
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    PICTURE_ARRAY pictures;
    Array_Init(&pictures, &g_HeapAllocator);
    SCRIPT_LOADER loader = { .files = files,
                             .font = font,
                             .gaiji = gaiji,
                             .allocator = allocator,
                             .pictures = &pictures };
    const RESULT result = M_LoadAll(&loader, out);
    Array_Free(&pictures);
    return result;
}

static void M_Snapshot(void)
{
    for (size_t row = 0; row < 64; row++) {
        memcpy(
            m_Cutscene.box + row * 480,
            g_Video->pages[0] + (320 + row) * 640 + 80, 480);
    }
}

static void M_Restore(const uint8_t page)
{
    Video_AccessPage(page);
    const PI_IMAGE box = { .width = 480,
                           .height = 64,
                           .pixels = m_Cutscene.box };
    Draw_Picture(&box, 80, 320, false);
}

static void M_ClearText(void)
{
    m_Cutscene.x = 80;
    m_Cutscene.y = 320;
    M_Restore(1);
    M_Restore(0);
}

static void M_Delay(const uint16_t frames, const CUTSCENE_AFTER after)
{
    Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, frames);
    if (frames == 0) {
        return;
    }
    m_Cutscene.after = after;
    m_Cutscene.phase = CUTSCENE_DELAYING;
}

static void M_Key(const uint16_t timeout, const CUTSCENE_AFTER after)
{
    m_Cutscene.after = after;
    m_Cutscene.phase = CUTSCENE_RELEASING;
    m_Cutscene.timeout = timeout == 9999 ? 0 : timeout;
    m_Cutscene.elapsed = 0;
    Wait_Cancel(&m_Cutscene.wait);
}

static void M_GlyphDelay(const uint16_t keys)
{
    if (m_Cutscene.fast) {
        return;
    }
    if (keys == 0) {
        M_Delay(m_Cutscene.interval, CUTSCENE_AFTER_NONE);
    } else {
        const uint16_t frames = m_Cutscene.interval / 3;
        if ((m_Cutscene.speedup & 1) != 0 || frames != 0) {
            M_Delay(frames == 0 ? 1 : frames, CUTSCENE_AFTER_SPEEDUP);
        } else {
            m_Cutscene.speedup++;
        }
    }
}

static bool M_Advance(const bool glyph)
{
    m_Cutscene.x += 16;
    if (m_Cutscene.x < 560) {
        return false;
    }
    m_Cutscene.y += 16;
    m_Cutscene.x = 144;
    if (m_Cutscene.y < 384) {
        return false;
    }
    if (!m_Cutscene.fast) {
        M_Key(0, glyph ? CUTSCENE_AFTER_GLYPH : CUTSCENE_AFTER_CLEAR);
        return true;
    }
    M_ClearText();
    return false;
}

static void M_Quarter(const uint8_t quarter, const int16_t mask)
{
    Video_AccessPage(0);
    if (quarter >= 4) {
        Draw_BoxFill(&m_Screen, 160, 64, 479, 263, 0);
    } else {
        ASSERT(m_Cutscene.picture != nullptr);
        const PI_IMAGE *const image = m_Cutscene.picture;
        const size_t left = (quarter & 1) * 320;
        const size_t top = (quarter >> 1) * 200;
        for (size_t y = 0; y < 200; y++) {
            for (size_t x = 0; x < 320; x++) {
                if (mask < 0
                    || (m_Masks[mask][y & 3] & (0x80 >> (x & 7))) != 0) {
                    Draw_Pixel(
                        160 + x, 64 + y,
                        image->pixels[(top + y) * 640 + left + x]);
                }
            }
        }
    }
    Video_AccessPage(1);
    Video_CopyRect(0, 160, 64, 320, 200, 160, 64);
    Video_AccessPage(0);
    Video_ShowPage(0);
}

static void M_Masked(void)
{
    while (m_Cutscene.step < 4) {
        M_Quarter(m_Cutscene.quarter, m_Cutscene.step++);
        if (!m_Cutscene.fast) {
            M_Delay(m_Cutscene.mask_delay, CUTSCENE_AFTER_MASK);
            if (m_Cutscene.mask_delay != 0) {
                return;
            }
        }
    }
    M_Quarter(m_Cutscene.quarter, -1);
}

static void M_Shake(void)
{
    while (m_Cutscene.step <= m_Cutscene.last) {
        Video_ScrollUp((m_Cutscene.step++ & 1) != 0 ? 4 : 396);
        if (!m_Cutscene.fast) {
            M_Delay(1, CUTSCENE_AFTER_SHAKE);
            return;
        }
    }
    Video_ScrollUp(0);
}

static void M_After(const uint16_t keys)
{
    const CUTSCENE_AFTER after = m_Cutscene.after;
    m_Cutscene.after = CUTSCENE_AFTER_NONE;
    m_Cutscene.phase = CUTSCENE_RUN;
    switch (after) {
    case CUTSCENE_AFTER_NONE:
        break;
    case CUTSCENE_AFTER_CLEAR:
        M_ClearText();
        break;
    case CUTSCENE_AFTER_GLYPH:
        M_ClearText();
        M_GlyphDelay(keys);
        break;
    case CUTSCENE_AFTER_TONE:
        Palette_SetTone(m_Cutscene.tone);
        break;
    case CUTSCENE_AFTER_MASK:
        M_Masked();
        break;
    case CUTSCENE_AFTER_SHAKE:
        M_Shake();
        break;
    case CUTSCENE_AFTER_SPEEDUP:
        m_Cutscene.speedup++;
        break;
    }
}

static void M_Fade(const PALETTE_FADE_KIND kind, const uint16_t speed)
{
    m_Cutscene.phase = CUTSCENE_FADING;
    m_Cutscene.edge = m_Cutscene.clock->edges;
    Palette_BeginFade(&m_Cutscene.fade, kind, speed);
}

static void M_Command(
    const CUTSCENE_COMMAND *const op, const uint16_t keys, bool *const confirm)
{
    switch (op->kind) {
    case CUTSCENE_GLYPH:
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            Draw_Text(
                &op->data.glyph, 1, m_Cutscene.x, m_Cutscene.y,
                m_Cutscene.color | (m_Cutscene.weight << 4));
        }
        if (!M_Advance(true)) {
            M_GlyphDelay(keys);
        }
        break;
    case CUTSCENE_LINE:
        m_Cutscene.y += 16;
        m_Cutscene.x = 80;
        if (m_Cutscene.y < 384) {
            break;
        }
        [[fallthrough]];
    case CUTSCENE_PAGE:
        if (m_Cutscene.fast) {
            M_ClearText();
        } else {
            M_Key(op->value, CUTSCENE_AFTER_CLEAR);
        }
        break;
    case CUTSCENE_CLEAR_TEXT:
        M_ClearText();
        break;
    case CUTSCENE_COLOR:
        m_Cutscene.color = (uint8_t)op->value;
        break;
    case CUTSCENE_WEIGHT:
        if (op->value < 4) {
            m_Cutscene.weight = (uint8_t)op->value;
        }
        break;
    case CUTSCENE_DELAY:
        if (!m_Cutscene.fast) {
            M_Delay(op->value, CUTSCENE_AFTER_NONE);
        }
        break;
    case CUTSCENE_WAIT_OK:
        if (!m_Cutscene.fast) {
            Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, op->value);
            if (op->value != 0) {
                if (!*confirm) {
                    m_Cutscene.phase = CUTSCENE_WAITING_OK;
                } else if (g_Settings.fix_debouncing) {
                    *confirm = false;
                }
            }
        }
        break;
    case CUTSCENE_MEASURE:
    case CUTSCENE_MEASURE_OK:
        if (!m_Cutscene.fast) {
            m_Cutscene.phase = CUTSCENE_WAITING_MEASURE;
            m_Cutscene.measure_key = op->kind == CUTSCENE_MEASURE_OK;
            Wait_Measure(
                &m_Cutscene.wait, m_Cutscene.clock, op->value,
                Audio_IsMusicOn(), op->second);
        }
        break;
    case CUTSCENE_INTERVAL:
        m_Cutscene.interval = op->value;
        break;
    case CUTSCENE_SHOW_PAGE:
        Video_ShowPage(op->value & 1);
        break;
    case CUTSCENE_TONE:
        m_Cutscene.tone = op->value;
        if (m_Cutscene.fast) {
            Palette_SetTone(op->value);
        } else {
            M_Delay(1, CUTSCENE_AFTER_TONE);
        }
        break;
    case CUTSCENE_BLACK_IN:
        M_Fade(PALETTE_BLACK_IN, op->value);
        break;
    case CUTSCENE_BLACK_OUT:
        M_Fade(PALETTE_BLACK_OUT, op->value);
        break;
    case CUTSCENE_WHITE_IN:
        M_Fade(PALETTE_WHITE_IN, op->value);
        break;
    case CUTSCENE_WHITE_OUT:
        M_Fade(PALETTE_WHITE_OUT, op->value);
        break;
    case CUTSCENE_MUSIC_FADE:
        Audio_FadeSong(op->value);
        break;
    case CUTSCENE_GAIJI:
        for (int32_t page = 1; page >= 0; page--) {
            Video_AccessPage(page);
            Draw_Text(
                op->data.gaiji[page], 1, m_Cutscene.x, m_Cutscene.y,
                m_Cutscene.color & 15);
        }
        M_Advance(false);
        break;
    case CUTSCENE_SHAKE:
        m_Cutscene.last = op->value;
        m_Cutscene.step = 0;
        M_Shake();
        break;
    case CUTSCENE_KEY:
        if (!m_Cutscene.fast) {
            M_Key(0, CUTSCENE_AFTER_NONE);
        }
        break;
    case CUTSCENE_CLEAR:
        Video_AccessPage(1);
        Video_Clear();
        Video_AccessPage(0);
        Video_Clear();
        break;
    case CUTSCENE_PICTURE_SELECT:
        m_Cutscene.picture = op->data.picture;
        break;
    case CUTSCENE_PICTURE_SHOW:
    case CUTSCENE_PICTURE_KEEP_PALETTE:
        ASSERT(m_Cutscene.picture != nullptr);
        if (op->kind == CUTSCENE_PICTURE_SHOW) {
            Palette_Import(m_Cutscene.picture->palette);
            Palette_Show();
        }
        Video_AccessPage(1);
        Draw_Picture(m_Cutscene.picture, 0, 0, false);
        Video_CopyPage(0);
        M_Snapshot();
        break;
    case CUTSCENE_PICTURE_RELEASE:
        m_Cutscene.picture = nullptr;
        break;
    case CUTSCENE_PICTURE_PALETTE:
        ASSERT(m_Cutscene.picture != nullptr);
        Palette_Import(m_Cutscene.picture->palette);
        Palette_Show();
        break;
    case CUTSCENE_QUARTER:
        M_Quarter(op->value, -1);
        break;
    case CUTSCENE_MASKED_QUARTER:
        m_Cutscene.quarter = op->value;
        m_Cutscene.step = 0;
        m_Cutscene.mask_delay = op->second;
        M_Masked();
        break;
    case CUTSCENE_MUSIC_STOP:
        Audio_StopSong();
        break;
    case CUTSCENE_MUSIC_START:
        Audio_StartSong();
        break;
    case CUTSCENE_MUSIC_SWITCH:
        Audio_SwitchSong(op->data.song);
        break;
    case CUTSCENE_EFFECT:
        Audio_PlayEffectNow(op->value);
        break;
    case CUTSCENE_END:
        M_Restore(0);
        m_Cutscene.phase = CUTSCENE_DONE;
        break;
    }
}

void Cutscene_Begin(
    const CUTSCENE_SCRIPT *const script, WAIT_CLOCK *const clock)
{
    memset(&m_Cutscene, 0, sizeof(m_Cutscene));
    m_Cutscene.script = script;
    m_Cutscene.clock = clock;
    m_Cutscene.x = 80;
    m_Cutscene.y = 320;
    m_Cutscene.interval = 1;
    m_Cutscene.color = 15;
    m_Cutscene.weight = 2;
    m_Cutscene.confirm_held = g_Settings.fix_debouncing;
    Video_SetMode(VIDEO_400_LINES);
    Video_ScrollUp(0);
    M_Snapshot();
}

CUTSCENE_EVENTS Cutscene_Update(const INPUT_FRAME *const input)
{
    CUTSCENE_EVENTS events = {};
    const uint16_t keys = input->single | input->players[0];
    const bool held = (keys & (GAME_KEY_OK | GAME_KEY_SHOT)) != 0;
    bool confirm =
        held && (!g_Settings.fix_debouncing || !m_Cutscene.confirm_held);
    m_Cutscene.confirm_held = held;
    while (true) {
        switch (m_Cutscene.phase) {
        case CUTSCENE_RUN:
            ASSERT(m_Cutscene.command < m_Cutscene.script->count);
            events.sensed = true;
            m_Cutscene.keys = keys;
            m_Cutscene.fast = (keys & GAME_KEY_CANCEL) != 0;
            M_Command(
                &m_Cutscene.script->commands[m_Cutscene.command++], keys,
                &confirm);
            break;
        case CUTSCENE_DELAYING:
            if (!Wait_Ready(&m_Cutscene.wait, m_Cutscene.clock, false, 0)) {
                return events;
            }
            M_After(keys);
            break;
        case CUTSCENE_RELEASING:
        case CUTSCENE_PRESSING:
            if (!Wait_Ready(&m_Cutscene.wait, m_Cutscene.clock, false, 0)) {
                return events;
            }
            if (m_Cutscene.phase == CUTSCENE_PRESSING && m_Cutscene.timeout != 0
                && m_Cutscene.elapsed >= m_Cutscene.timeout) {
                M_After(m_Cutscene.keys);
                break;
            }
            events.sensed = true;
            m_Cutscene.keys = keys;
            if (m_Cutscene.phase == CUTSCENE_RELEASING) {
                if (keys != 0) {
                    Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, 1);
                    return events;
                }
                m_Cutscene.phase = CUTSCENE_PRESSING;
            }
            if (keys != 0) {
                if (g_Settings.fix_debouncing) {
                    confirm = false;
                }
                M_After(keys);
            } else {
                m_Cutscene.elapsed++;
                Wait_Delay(&m_Cutscene.wait, m_Cutscene.clock, 1);
                return events;
            }
            break;
        case CUTSCENE_WAITING_OK:
            events.sensed = true;
            if (!confirm
                && !Wait_Ready(&m_Cutscene.wait, m_Cutscene.clock, false, 0)) {
                return events;
            }
            if (g_Settings.fix_debouncing) {
                confirm = false;
            }
            M_After(keys);
            break;
        case CUTSCENE_WAITING_MEASURE:
            events.sensed |= m_Cutscene.measure_key;
            if (!(m_Cutscene.measure_key && confirm)
                && !Wait_Ready(
                    &m_Cutscene.wait, m_Cutscene.clock, false,
                    Audio_GetSongMeasure())) {
                return events;
            }
            if (m_Cutscene.measure_key && g_Settings.fix_debouncing) {
                confirm = false;
            }
            M_After(keys);
            break;
        case CUTSCENE_FADING:
            if (m_Cutscene.edge == m_Cutscene.clock->edges) {
                return events;
            }
            m_Cutscene.edge = m_Cutscene.clock->edges;
            if (!Palette_FadeVSync(&m_Cutscene.fade)) {
                return events;
            }
            M_After(keys);
            break;
        case CUTSCENE_DONE:
            events.complete = true;
            return events;
        }
    }
}
