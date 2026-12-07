#include "th04/screens/dialogue.h"

#include "th04/assets/loaders/scripts.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/transition.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/string.h"

#include <stdio.h>
#include <string.h>

#define DIALOGUE_NAME_BYTES 12
#define DIALOGUE_NAME_SIZE 37

typedef enum {
    DIALOGUE_SKIP,
    DIALOGUE_BOX,
    DIALOGUE_TEXT,
    DIALOGUE_LINE,
    DIALOGUE_TONE,
    DIALOGUE_BLACK_IN,
    DIALOGUE_BLACK_OUT,
    DIALOGUE_WHITE_IN,
    DIALOGUE_WHITE_OUT,
    DIALOGUE_GAIJI,
    DIALOGUE_SHAKE,
    DIALOGUE_KEY,
    DIALOGUE_FACE,
    DIALOGUE_SPRITE,
    DIALOGUE_MUSIC_LOAD,
    DIALOGUE_MUSIC_STOP,
    DIALOGUE_MUSIC_START,
    DIALOGUE_EFFECT,
    DIALOGUE_CLEAR_PATTERNS,
    DIALOGUE_LOAD_PATTERNS,
    DIALOGUE_FREE_IMAGES,
    DIALOGUE_STOP_WAIT,
    DIALOGUE_STOP,
} DIALOGUE_COMMAND_KIND;

typedef struct DIALOGUE_BANK {
    char name[DIALOGUE_NAME_SIZE];
    PATTERN_BANK bank;
    struct DIALOGUE_BANK *next;
} DIALOGUE_BANK;

typedef struct {
    int16_t value;
    bool present;
} DIALOGUE_PARAMETER;

typedef struct {
    DIALOGUE_COMMAND_KIND kind;
    DIALOGUE_PARAMETER parameters[3];
    int16_t fallback;
    uint16_t offset;
    bool set_default;
    bool poll;
    FONTS_TEXT text;
    const DIALOGUE_BANK *bank;
    char name[DIALOGUE_NAME_SIZE];
} DIALOGUE_COMMAND;

typedef ARRAY(DIALOGUE_COMMAND) COMMAND_ARRAY;

struct DIALOGUE_SCRIPT {
    DIALOGUE_COMMAND *commands;
    int32_t count;
    int32_t capacity;
    CHARACTER character;
    STAGE stage;
};

struct DIALOGUE_DATA {
    DIALOGUE_SCRIPT scripts[CHARACTER_COUNT][8];
    SPRITE_BANK faces[12];
    DIALOGUE_BANK *banks;
};

typedef struct {
    READER reader;
    VFS *files;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    DIALOGUE_DATA *data;
    COMMAND_ARRAY commands;
    uint16_t scenes;
    bool box;
} DIALOGUE_LOADER;

typedef enum {
    DIALOGUE_IDLE,
    DIALOGUE_PREPARE,
    DIALOGUE_BOX_WAIT,
    DIALOGUE_RUN,
    DIALOGUE_COMMAND_WAIT,
    DIALOGUE_TEXT_WAIT,
    DIALOGUE_FADING,
    DIALOGUE_RELEASE,
    DIALOGUE_PRESS,
    DIALOGUE_SHAKING,
    DIALOGUE_POST_WAIT,
    DIALOGUE_DONE,
} DIALOGUE_PHASE;

static const char *const m_FacePaths[] = {
    "main/KAO0.CD2", "main/KAO1.CD2", "main/KAO2.CD2", "main/KAO3.CD2",
    "main/BSS0.CD2", "main/BSS1.CD2", "main/BSS2.CD2", "main/BSS4.CD2",
    "main/BSS5.CD2", "main/BSS6.CD2", "main/BSS7.CD2", "main/BSS8.CD2",
};

static const uint8_t m_StageFaces[CHARACTER_COUNT][7] = {
    { 4, 5, 6, 3, 7, 8, 9 },
    { 4, 5, 6, 2, 7, 8, 9 },
};

static const uint16_t m_BoxTiles[3][4] = {
    { 0x8888, 0x4444, 0x2222, 0x1111 },
    { 0xcccc, 0x6666, 0x3333, 0x9999 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };

static struct {
    const DIALOGUE_ASSETS *assets;
    const DIALOGUE_SCRIPT *script;
    const DIALOGUE_COMMAND *command;
    const SPRITE_BANK *boss_faces;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE fade;
    DIALOGUE_PHASE phase;
    int32_t cursor;
    int16_t x;
    int16_t y;
    int16_t number_default;
    int16_t values[3];
    int16_t timeout;
    int16_t elapsed;
    int16_t shake_step;
    CHARACTER face_character;
    STAGE face_stage;
    uint8_t side;
    uint8_t box_tile;
    uint8_t front_page;
    uint8_t back_page;
    uint8_t extra_exits;
    bool box;
    bool faces_initialized;
    bool player_faces_bound;
    bool boss_faces_bound;
    bool failed;
} m_Dialogue;

static uint8_t M_Peek(READER *const reader)
{
    if (Reader_Remaining(reader) == 0) {
        return 0;
    }
    const size_t at = Reader_Tell(reader);
    const uint8_t value = Reader_ReadU8(reader);
    Reader_Seek(reader, at);
    return value;
}

static bool M_Separator(const uint8_t value)
{
    return value <= 32 || value == 127;
}

static DIALOGUE_PARAMETER M_Number(READER *const reader)
{
    DIALOGUE_PARAMETER parameter = {};
    for (uint8_t digits = 0; digits < 3; digits++) {
        const uint8_t value = M_Peek(reader);
        if (value < '0' || value > '9') {
            break;
        }
        Reader_Skip(reader, 1);
        parameter.value = parameter.value * 10 + value - '0';
        parameter.present = true;
    }
    return parameter;
}

static void M_First(
    DIALOGUE_LOADER *const loader, DIALOGUE_COMMAND *const command,
    const int16_t fallback)
{
    command->set_default = true;
    command->fallback = fallback;
    command->parameters[0] = M_Number(&loader->reader);
}

static RESULT M_Filename(READER *const reader, char out[DIALOGUE_NAME_SIZE])
{
    char bytes[DIALOGUE_NAME_BYTES];
    size_t length = 0;
    while (length < DIALOGUE_NAME_BYTES) {
        const uint8_t value = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        if (M_Separator(value)) {
            break;
        }
        bytes[length++] = (char)value;
    }
    FAIL_IF(length == 0, "Empty dialogue resource name");
    char *text;
    MUST(Cp932_Decode(bytes, length, &text));
    memcpy(out, text, strlen(text) + 1);
    Mem_Free(text);
    return OK;
}

static RESULT M_Patterns(
    DIALOGUE_LOADER *const loader, DIALOGUE_COMMAND *const command)
{
    char name[DIALOGUE_NAME_SIZE];
    MUST(M_Filename(&loader->reader, name));
    for (DIALOGUE_BANK *bank = loader->data->banks; bank != nullptr;
         bank = bank->next) {
        if (Str_EqualIgnoreCase(bank->name, name)) {
            command->bank = bank;
            return OK;
        }
    }
    DIALOGUE_BANK *const bank =
        Allocator_AllocZ(loader->allocator, sizeof(*bank));
    memcpy(bank->name, name, strlen(name) + 1);
    bank->next = loader->data->banks;
    loader->data->banks = bank;
    char path[48];
    snprintf(path, sizeof(path), "main/%s", name);
    READER reader;
    MUST(Vfs_Open(loader->files, path, VFS_STREAM, &reader));
    const RESULT result =
        Sprites_LoadPatterns(&reader, loader->allocator, 0, 0, &bank->bank);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        bank->bank.count > 128 || bank->bank.width > 2040
            || bank->bank.height > 255,
        "Dialogue pattern bank exceeds stage slots or packed dimensions");
    command->bank = bank;
    return OK;
}

static RESULT M_Opcode(
    DIALOGUE_LOADER *const loader, DIALOGUE_COMMAND *const command)
{
    uint8_t opcode = Reader_ReadU8(&loader->reader);
    MUST(Reader_Result(&loader->reader));
    if (opcode >= 'A' && opcode <= 'Z') {
        opcode += 'a' - 'A';
    }
    switch (opcode) {
    case 'n':
        command->kind = DIALOGUE_LINE;
        break;
    case 't':
        command->kind = DIALOGUE_TONE;
        M_First(loader, command, 100);
        break;
    case 'f':
    case 'w': {
        const uint8_t direction = M_Peek(&loader->reader);
        if (direction == 'i' || direction == 'o') {
            Reader_Skip(&loader->reader, 1);
            command->kind = opcode == 'f'
                ? (direction == 'i' ? DIALOGUE_BLACK_IN : DIALOGUE_BLACK_OUT)
                : (direction == 'i' ? DIALOGUE_WHITE_IN : DIALOGUE_WHITE_OUT);
            M_First(loader, command, 1);
        }
        break;
    }
    case 'g':
        if (M_Peek(&loader->reader) == 'a') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_GAIJI;
            M_First(loader, command, 0);
        } else {
            command->kind = DIALOGUE_SHAKE;
            M_First(loader, command, 8);
        }
        break;
    case 'k':
        command->kind = DIALOGUE_KEY;
        M_First(loader, command, 0);
        break;
    case '=':
        command->kind = DIALOGUE_FACE;
        M_First(loader, command, 1);
        break;
    case 'b':
        command->kind = DIALOGUE_SPRITE;
        M_First(loader, command, 0);
        for (size_t i = 1; i < 3; i++) {
            if (M_Peek(&loader->reader) == ',') {
                Reader_Skip(&loader->reader, 1);
                command->parameters[i] = M_Number(&loader->reader);
            }
        }
        break;
    case 'm':
        if (M_Peek(&loader->reader) == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_MUSIC_LOAD;
            MUST(M_Filename(&loader->reader, command->name));
        } else if (M_Peek(&loader->reader) == '$') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_MUSIC_STOP;
        } else if (M_Peek(&loader->reader) == '*') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_MUSIC_START;
        }
        break;
    case 'e':
        command->kind = DIALOGUE_EFFECT;
        command->parameters[0] = M_Number(&loader->reader);
        break;
    case 'c':
        command->kind = DIALOGUE_CLEAR_PATTERNS;
        break;
    case 'l':
        if (M_Peek(&loader->reader) == ',') {
            Reader_Skip(&loader->reader, 1);
            command->kind = DIALOGUE_LOAD_PATTERNS;
            MUST(M_Patterns(loader, command));
        }
        break;
    case 'd':
        command->kind = DIALOGUE_FREE_IMAGES;
        break;
    case '$':
    case '#':
        command->kind = opcode == '$' ? DIALOGUE_STOP_WAIT : DIALOGUE_STOP;
        if (loader->box) {
            loader->box = false;
        } else {
            loader->scenes++;
        }
        break;
    default:
        break;
    }
    return OK;
}

static RESULT M_Compile(
    DIALOGUE_LOADER *const loader, const uint16_t expected_scenes)
{
    while (Reader_Remaining(&loader->reader) != 0) {
        DIALOGUE_COMMAND *const command = Array_AddOne(&loader->commands);
        memset(command, 0, sizeof(*command));
        command->poll = loader->box;
        const uint8_t value = Reader_ReadU8(&loader->reader);
        if (M_Separator(value)) {
            command->kind = DIALOGUE_SKIP;
        } else if (value == '\\') {
            MUST(M_Opcode(loader, command));
        } else if (loader->box) {
            char unit[2];
            unit[0] = (char)value;
            unit[1] = (char)Reader_ReadU8(&loader->reader);
            MUST(Reader_Result(&loader->reader));
            char *text;
            MUST(Cp932_Decode(unit, sizeof(unit), &text));
            const RESULT result = Fonts_LoadText(
                loader->font, text, loader->allocator, &command->text);
            Mem_Free(text);
            MUST(result);
            command->kind = DIALOGUE_TEXT;
        } else if (value == '0' || value == '1') {
            command->kind = DIALOGUE_BOX;
            command->parameters[0].value = value - '0';
            loader->box = true;
        }
        command->offset = (uint16_t)Reader_Tell(&loader->reader);
    }
    FAIL_IF(
        loader->box || loader->scenes < expected_scenes,
        "Dialogue lacks complete outer stop commands");
    return Reader_Result(&loader->reader);
}

static RESULT M_LoadScript(
    DIALOGUE_LOADER *const loader, const char *const path,
    DIALOGUE_SCRIPT *const script, const uint16_t expected_scenes)
{
    READER reader;
    MUST(Vfs_Open(loader->files, path, VFS_STREAM, &reader));
    SCRIPT_TEXT source;
    RESULT result = Scripts_LoadText(&reader, &g_HeapAllocator, &source);
    Reader_Close(&reader);
    MUST(result);
    char *bytes;
    result = Cp932_Encode(source.text, source.size, &bytes);
    Scripts_FreeText(&source, &g_HeapAllocator);
    MUST(result);
    const size_t size = strlen(bytes);
    if (size > UINT16_MAX) {
        Mem_Free(bytes);
        return FAIL("Dialogue exceeds 65535 encoded bytes");
    }
    Array_Init(&loader->commands, loader->allocator);
    loader->scenes = 0;
    loader->box = false;
    Reader_OpenBuffer(&loader->reader, bytes, size, path);
    result = M_Compile(loader, expected_scenes);
    Reader_Close(&loader->reader);
    Mem_Free(bytes);
    script->commands = loader->commands.items;
    script->count = loader->commands.count;
    script->capacity = loader->commands.capacity;
    return result;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const out)
{
    DIALOGUE_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t i = 0; i < ARRAY_SIZE(m_FacePaths); i++) {
        READER reader;
        MUST(Vfs_Open(files, m_FacePaths[i], VFS_STREAM, &reader));
        const RESULT result =
            Sprites_LoadCdg(&reader, allocator, &data->faces[i]);
        Reader_Close(&reader);
        MUST(result);
        const size_t max_faces = i < 2 //
            ? 6
            : i >= 9 //
                ? 3
                : 4;
        FAIL_IF(
            data->faces[i].width != 128 || data->faces[i].height != 128
                || data->faces[i].layout != CDG_ALPHA_COLORS
                || data->faces[i].count > max_faces,
            "Invalid dialogue portrait dimensions, layout or count");
    }
    DIALOGUE_LOADER loader = {
        .files = files,
        .font = font,
        .allocator = allocator,
        .data = data,
    };
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
            DIALOGUE_SCRIPT *const script = &data->scripts[character][stage];
            script->character = character;
            script->stage = stage;
            char path[32];
            snprintf(path, sizeof(path), "main/_DM%d%d.TXT", character, stage);
            MUST(M_LoadScript(
                &loader, path, script,
                stage == STAGE_EXTRA //
                    ? 3
                    : stage == STAGE_SIX //
                        ? 1
                        : 2));
            out->stage[character][stage] = script;
        }
        DIALOGUE_SCRIPT *const script = &data->scripts[character][7];
        script->character = character;
        script->stage = STAGE_FIVE;
        char path[32];
        snprintf(path, sizeof(path), "main/_DM%d4B.TXT", character);
        MUST(M_LoadScript(&loader, path, script, 1));
        out->bad[character] = script;
    }
    return OK;
}

static void M_BoxTile(
    const uint16_t left, const uint16_t top, const uint8_t tile)
{
    for (uint16_t row = 0; row < 48; row++) {
        const uint16_t pattern = m_BoxTiles[tile][row & 3];
        for (uint16_t x = 0; x < 320; x++) {
            const uint8_t bits = (uint8_t)(pattern >> ((x & 8) != 0 ? 8 : 0));
            if ((bits & (0x80 >> (x & 7))) != 0) {
                Video_WritePixel((top + row) * VIDEO_WIDTH + left + x, 0, 1);
            }
        }
    }
}

static void M_Boxes(void)
{
    M_BoxTile(48, 192, m_Dialogue.box_tile);
    M_BoxTile(80, 320, m_Dialogue.box_tile);
    Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 12);
    m_Dialogue.phase = DIALOGUE_BOX_WAIT;
}

static void M_Poll(const INPUT_SAMPLE *const sample, const DIALOGUE_PHASE phase)
{
    Input_Reset(m_Dialogue.input, sample);
    Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 1);
    m_Dialogue.phase = phase;
}

static void M_Stop(void)
{
    if (m_Dialogue.box) {
        m_Dialogue.box = false;
        m_Dialogue.phase = DIALOGUE_RUN;
        return;
    }
    Transition_ClearText();
    m_Dialogue.player_faces_bound = false;
    if (m_Dialogue.script->stage == STAGE_EXTRA) {
        const uint8_t previous = m_Dialogue.extra_exits++;
        m_Dialogue.boss_faces =
            &m_Dialogue.assets->data->faces[previous == 0 ? 10 : 11];
        m_Dialogue.boss_faces_bound = true;
    }
    Video_AccessPage(m_Dialogue.back_page);
    Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 1);
    m_Dialogue.phase = DIALOGUE_POST_WAIT;
}

static RESULT M_AfterCommand(void)
{
    switch (m_Dialogue.command->kind) {
    case DIALOGUE_TONE:
        Palette_SetTone(m_Dialogue.values[0]);
        break;
    case DIALOGUE_FACE: {
        const int16_t left = m_Dialogue.side == 0 ? 32 : 288;
        const int16_t top = m_Dialogue.side == 0 ? 240 : 112;
        Video_AccessPage(m_Dialogue.front_page);
        Video_CopyRect(m_Dialogue.back_page, left, top, 128, 128, left, top);
        if (m_Dialogue.values[0] != 255) {
            const uint16_t slot = (uint16_t)(m_Dialogue.values[0]
                                             + (m_Dialogue.side == 0 ? 2 : 8));
            const SPRITE_BANK *const player =
                &m_Dialogue.assets->data->faces[m_Dialogue.script->character];
            const SPRITE_BANK *bank = nullptr;
            uint16_t image = 0;
            if (m_Dialogue.player_faces_bound && slot >= 2
                && slot < 2 + player->count) {
                bank = player;
                image = slot - 2;
            } else if (
                m_Dialogue.boss_faces_bound && slot >= 8
                && slot < 8 + m_Dialogue.boss_faces->count) {
                bank = m_Dialogue.boss_faces;
                image = slot - 8;
            }
            FAIL_IF(
                bank == nullptr,
                "Dialogue selector is outside loaded portrait bindings");
            Draw_Sprite(bank, image, left, top);
        }
        break;
    }
    case DIALOGUE_SPRITE: {
        FAIL_IF(
            m_Dialogue.values[1] < 0 || m_Dialogue.values[1] >= 400
                || m_Dialogue.values[2] < 0 || m_Dialogue.values[2] >= 256,
            "Invalid dialogue sprite destination or pattern");
        const PATTERN_IMAGE image =
            Gameplay_GetPatterns()[m_Dialogue.values[2]];
        FAIL_IF(
            image.bank == nullptr || image.image >= image.bank->count,
            "Dialogue references an unbound pattern");
        Draw_PackedPattern(
            image.bank, image.image, m_Dialogue.values[0], m_Dialogue.values[1],
            true);
        break;
    }
    default:
        return FAIL("Invalid delayed dialogue command");
    }
    m_Dialogue.phase = DIALOGUE_RUN;
    return OK;
}

static RESULT M_Command(const INPUT_SAMPLE *const sample)
{
    FAIL_IF(
        m_Dialogue.cursor >= m_Dialogue.script->count,
        "Dialogue ended without an outer stop command");
    const DIALOGUE_COMMAND *const command =
        &m_Dialogue.script->commands[m_Dialogue.cursor];
    if (command->poll) {
        Input_Reset(m_Dialogue.input, sample);
    }
    m_Dialogue.cursor++;
    m_Dialogue.command = command;
    if (command->set_default) {
        m_Dialogue.number_default = command->fallback;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Dialogue.values); i++) {
        m_Dialogue.values[i] = command->parameters[i].present
            ? command->parameters[i].value
            : m_Dialogue.number_default;
    }
    switch (command->kind) {
    case DIALOGUE_SKIP:
        break;
    case DIALOGUE_BOX:
        m_Dialogue.side = (uint8_t)command->parameters[0].value;
        m_Dialogue.x = m_Dialogue.side == 0 ? 160 : 48;
        m_Dialogue.y = m_Dialogue.side == 0 ? 320 : 192;
        m_Dialogue.box = true;
        for (int16_t row = 0; row < 3; row++) {
            for (int16_t column = 0; column < 30; column++) {
                Text_PutGlyph(
                    m_Dialogue.x / 8 + column, m_Dialogue.y / 16 + row,
                    &m_Space, TEXT_WHITE);
            }
        }
        break;
    case DIALOGUE_TEXT:
        Text_PutText(
            m_Dialogue.x / 8, m_Dialogue.y / 16, &command->text, TEXT_WHITE);
        m_Dialogue.x = Math16_Wrap(m_Dialogue.x + 16);
        if (m_Dialogue.input->actions == 0) {
            Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 2);
            m_Dialogue.phase = DIALOGUE_TEXT_WAIT;
        }
        break;
    case DIALOGUE_LINE:
        m_Dialogue.y = Math16_Wrap(m_Dialogue.y + 16);
        m_Dialogue.x = m_Dialogue.side == 0 ? 160 : 48;
        break;
    case DIALOGUE_TONE:
    case DIALOGUE_FACE:
    case DIALOGUE_SPRITE:
        Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 1);
        m_Dialogue.phase = DIALOGUE_COMMAND_WAIT;
        break;
    case DIALOGUE_BLACK_IN:
    case DIALOGUE_BLACK_OUT:
    case DIALOGUE_WHITE_IN:
    case DIALOGUE_WHITE_OUT:
        Palette_BeginFade(
            &m_Dialogue.fade, m_Dialogue.clock,
            command->kind == DIALOGUE_BLACK_IN //
                ? PALETTE_BLACK_IN
                : command->kind == DIALOGUE_BLACK_OUT //
                    ? PALETTE_BLACK_OUT
                    : command->kind == DIALOGUE_WHITE_IN //
                        ? PALETTE_WHITE_IN
                        : PALETTE_WHITE_OUT,
            m_Dialogue.values[0]);
        m_Dialogue.phase = DIALOGUE_FADING;
        break;
    case DIALOGUE_GAIJI:
        Text_PutGaiji(
            m_Dialogue.x / 8, m_Dialogue.y / 16, (uint8_t)m_Dialogue.values[0],
            TEXT_WHITE);
        m_Dialogue.x = Math16_Wrap(m_Dialogue.x + 16);
        break;
    case DIALOGUE_SHAKE:
        m_Dialogue.shake_step = 0;
        Video_ScrollUp(396);
        Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 1);
        m_Dialogue.phase = DIALOGUE_SHAKING;
        break;
    case DIALOGUE_KEY:
    case DIALOGUE_STOP_WAIT:
        m_Dialogue.timeout =
            command->kind == DIALOGUE_KEY ? m_Dialogue.values[0] : 0;
        m_Dialogue.elapsed = 0;
        M_Poll(sample, DIALOGUE_RELEASE);
        break;
    case DIALOGUE_MUSIC_LOAD:
        MUST(Audio_LoadSong(command->name));
        Audio_StartSong();
        break;
    case DIALOGUE_MUSIC_STOP:
        Audio_StopSong();
        break;
    case DIALOGUE_MUSIC_START:
        Audio_StartSong();
        break;
    case DIALOGUE_EFFECT: {
        Audio_ResetEffects();
        const uint8_t id = (uint8_t)m_Dialogue.values[0];
        if (id != UINT8_MAX) {
            FAIL_IF(
                g_Audio->effects != EFFECTS_OFF && id > 16,
                "Invalid dialogue sound effect");
            Audio_PlayEffect(id);
        }
        Audio_UpdateEffects();
        break;
    }
    case DIALOGUE_CLEAR_PATTERNS:
        Gameplay_ClearStagePatterns();
        break;
    case DIALOGUE_LOAD_PATTERNS:
        MUST(Gameplay_AppendPatterns(&command->bank->bank));
        break;
    case DIALOGUE_FREE_IMAGES:
        m_Dialogue.player_faces_bound = false;
        m_Dialogue.boss_faces_bound = false;
        break;
    case DIALOGUE_STOP:
        M_Stop();
        break;
    }
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (m_Dialogue.phase == DIALOGUE_FADING) {
            if (!Palette_UpdateFade(&m_Dialogue.fade, m_Dialogue.clock)) {
                return OK;
            }
            m_Dialogue.phase = DIALOGUE_RUN;
        }
        if (!Wait_IsReady(&m_Dialogue.wait, m_Dialogue.clock)) {
            return OK;
        }
        memset(&m_Dialogue.wait, 0, sizeof(m_Dialogue.wait));
        switch (m_Dialogue.phase) {
        case DIALOGUE_PREPARE:
            m_Dialogue.player_faces_bound = true;
            Transition_ClearText();
            Palette_SetTone(100);
            Video_AccessPage(m_Dialogue.front_page);
            M_Boxes();
            return OK;
        case DIALOGUE_BOX_WAIT:
            m_Dialogue.box_tile++;
            if (m_Dialogue.box_tile < 3) {
                M_Boxes();
                return OK;
            }
            Video_AccessPage(m_Dialogue.back_page);
            Video_CopyRect(m_Dialogue.front_page, 32, 16, 384, 368, 32, 16);
            Video_AccessPage(m_Dialogue.front_page);
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_RUN:
            MUST(M_Command(sample));
            break;
        case DIALOGUE_COMMAND_WAIT:
            MUST(M_AfterCommand());
            break;
        case DIALOGUE_TEXT_WAIT:
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_RELEASE:
        case DIALOGUE_PRESS: {
            Input_Accumulate(m_Dialogue.input, sample);
            const bool pressed = m_Dialogue.input->actions != 0;
            if (m_Dialogue.phase == DIALOGUE_RELEASE) {
                if (pressed) {
                    M_Poll(sample, DIALOGUE_RELEASE);
                    return OK;
                }
                if (m_Dialogue.timeout == 0) {
                    m_Dialogue.timeout = 9999;
                }
                if (m_Dialogue.timeout >= 0) {
                    M_Poll(sample, DIALOGUE_PRESS);
                    return OK;
                }
            } else if (!pressed) {
                if (m_Dialogue.timeout != 9999) {
                    m_Dialogue.elapsed++;
                }
                if (m_Dialogue.elapsed < m_Dialogue.timeout) {
                    M_Poll(sample, DIALOGUE_PRESS);
                    return OK;
                }
            }
            if (m_Dialogue.command->kind == DIALOGUE_STOP_WAIT) {
                M_Stop();
            } else {
                m_Dialogue.phase = DIALOGUE_RUN;
            }
            break;
        }
        case DIALOGUE_SHAKING:
            m_Dialogue.shake_step++;
            if (m_Dialogue.shake_step <= m_Dialogue.values[0]) {
                Video_ScrollUp((m_Dialogue.shake_step & 1) != 0 ? 4 : 396);
                Wait_Delay(&m_Dialogue.wait, m_Dialogue.clock, 1);
                return OK;
            }
            Video_ScrollUp(0);
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_POST_WAIT:
            m_Dialogue.phase = DIALOGUE_DONE;
            return OK;
        case DIALOGUE_DONE:
            return OK;
        case DIALOGUE_IDLE:
        case DIALOGUE_FADING:
            return FAIL("Invalid dialogue phase");
        }
    }
}

RESULT Dialogue_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        Dialogue_Free(out, allocator);
    }
    return result;
}

void Dialogue_Free(
    DIALOGUE_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    DIALOGUE_DATA *const data = (DIALOGUE_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            for (size_t i = 0; i < 8; i++) {
                DIALOGUE_SCRIPT *const script = &data->scripts[character][i];
                for (int32_t command = 0; command < script->count; command++) {
                    Fonts_FreeText(&script->commands[command].text, allocator);
                }
                if (script->commands != nullptr) {
                    Allocator_Free(
                        allocator, script->commands,
                        script->capacity * sizeof(*script->commands));
                }
            }
        }
        for (size_t i = 0; i < ARRAY_SIZE(data->faces); i++) {
            Sprites_Free(&data->faces[i], allocator);
        }
        DIALOGUE_BANK *bank = data->banks;
        while (bank != nullptr) {
            DIALOGUE_BANK *const next = bank->next;
            Sprites_FreePatterns(&bank->bank, allocator);
            Allocator_Free(allocator, bank, sizeof(*bank));
            bank = next;
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}

void Dialogue_Begin(
    const DIALOGUE_ASSETS *const assets, WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Dialogue.assets == nullptr && assets->data != nullptr);
    memset(&m_Dialogue, 0, sizeof(m_Dialogue));
    m_Dialogue.assets = assets;
    m_Dialogue.clock = clock;
    m_Dialogue.input = input;
}

void Dialogue_Start(const DIALOGUE_SCRIPT *const script)
{
    ASSERT(m_Dialogue.assets != nullptr && !m_Dialogue.failed);
    ASSERT(
        m_Dialogue.phase == DIALOGUE_IDLE || m_Dialogue.phase == DIALOGUE_DONE);
    ASSERT(script != nullptr);
    ASSERT(
        script == m_Dialogue.assets->stage[script->character][script->stage]
        || script == m_Dialogue.assets->bad[script->character]);
    if (m_Dialogue.script != script) {
        m_Dialogue.script = script;
        m_Dialogue.cursor = 0;
    }
    if (!m_Dialogue.faces_initialized
        || m_Dialogue.face_character != script->character
        || m_Dialogue.face_stage != script->stage) {
        m_Dialogue.face_character = script->character;
        m_Dialogue.face_stage = script->stage;
        m_Dialogue.boss_faces =
            &m_Dialogue.assets->data
                 ->faces[m_StageFaces[script->character][script->stage]];
        m_Dialogue.boss_faces_bound = true;
        m_Dialogue.faces_initialized = true;
    }
    m_Dialogue.front_page = g_Video->visible_page;
    m_Dialogue.back_page = m_Dialogue.front_page ^ 1;
    m_Dialogue.phase = DIALOGUE_PREPARE;
    m_Dialogue.box_tile = 0;
    m_Dialogue.box = false;
    memset(&m_Dialogue.wait, 0, sizeof(m_Dialogue.wait));
}

RESULT Dialogue_Update(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Dialogue.assets != nullptr && !m_Dialogue.failed);
    ASSERT(m_Dialogue.phase != DIALOGUE_IDLE);
    const RESULT result = M_Update(sample);
    m_Dialogue.failed = !IS_OK(result);
    *complete = m_Dialogue.phase == DIALOGUE_DONE;
    return result;
}

void Dialogue_End(void)
{
    memset(&m_Dialogue, 0, sizeof(m_Dialogue));
}
