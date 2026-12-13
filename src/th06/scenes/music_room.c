#include "th06/scenes/music_room.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/engine_config.h"
#include "th06/scene.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/chain.h"

#include <string.h>

#define M_ROW_SIZE 0x42

// Holds a tune as the file stores it, in CP932.
typedef struct {
    uint8_t path[MUSIC_ROOM_PATH_SIZE];
    uint8_t title[MUSIC_ROOM_TITLE_BYTES];
    uint8_t comment[MUSIC_ROOM_COMMENT_ROWS][M_ROW_SIZE];
} M_RAW_TUNE;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t position;
} M_TEXT;

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 0
#define M_LIST_ROWS 10
#define M_COMMENT_SPRITES (MUSIC_ROOM_COMMENT_ROWS * 2)
#define M_FIRST_TITLE_SPRITE 0x101
#define M_FIRST_COMMENT_SPRITE 0x708
#define M_TITLE_PARTS 0x100
#define M_COMMENT_PARTS 0x200

typedef enum {
    M_STATE_INTRO = 0,
    M_STATE_LIST = 1,
} M_STATE;

typedef struct {
    int32_t state_frames;
    M_STATE state;
    int32_t cursor;
    int32_t playing;
    int32_t list_top;
    int32_t tune_count;
    MUSIC_ROOM_TUNE *tunes;
    ANM_VM background;
    ANM_VM titles[MUSIC_ROOM_TUNE_COUNT];
    ANM_VM comment[M_COMMENT_SPRITES];
} M_ROOM;

static M_ROOM m_Room;

static uint8_t M_Current(const M_TEXT *const text)
{
    return text->data[text->position];
}

static bool M_IsBreak(const uint8_t c)
{
    return c == '\n' || c == '\r';
}

// Copies the bytes up to the line break into out, at most size - 1 of
// them. Returns false when the data ends first.
static bool M_CopyLine(
    M_TEXT *const text, uint8_t *const out, const size_t size)
{
    size_t length = 0;
    while (!M_IsBreak(M_Current(text))) {
        if (length < size - 1) {
            out[length++] = M_Current(text);
        }
        text->position++;
        if (text->position >= text->size) {
            return false;
        }
    }
    return true;
}

// Skips line breaks. Returns false when the data ends first.
static bool M_SkipBreaks(M_TEXT *const text)
{
    while (M_IsBreak(M_Current(text))) {
        text->position++;
        if (text->position >= text->size) {
            return false;
        }
    }
    return true;
}

// Reads the tune after its '@'. Returns false when the data ends.
static bool M_ReadTune(M_TEXT *const text, M_RAW_TUNE *const tune)
{
    if (!M_CopyLine(text, tune->path, sizeof(tune->path)) || !M_SkipBreaks(text)
        || !M_CopyLine(text, tune->title, sizeof(tune->title))) {
        return false;
    }
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        if (M_Current(text) == '@') {
            break;
        }
        if (!M_CopyLine(text, tune->comment[row], M_ROW_SIZE)
            || !M_SkipBreaks(text)) {
            return false;
        }
    }
    return true;
}

static void M_Decode(
    const uint8_t *const bytes, const size_t size, char *const out,
    const char *const what)
{
    size_t length = 0;
    while (length < size && bytes[length] != 0) {
        length++;
    }
    char *utf8;
    if (Result_Ignore(Cp932_DecodeText((const char *)bytes, length, &utf8))) {
        memcpy(out, utf8, strlen(utf8) + 1);
        Mem_Free(utf8);
    } else {
        LOG_WARNING("Dropped the music room %s that does not convert", what);
        out[0] = '\0';
    }
}

static void M_Convert(const M_RAW_TUNE *const raw, MUSIC_ROOM_TUNE *const out)
{
    *out = (MUSIC_ROOM_TUNE) {};
    memcpy(out->path, raw->path, sizeof(out->path));
    M_Decode(raw->title, sizeof(raw->title), out->title, "title");
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        const uint8_t *const bytes = raw->comment[row];
        M_Decode(bytes, MUSIC_ROOM_HALF_BYTES, out->comment[row][0], "comment");
        if (strlen((const char *)bytes) > MUSIC_ROOM_HALF_BYTES) {
            M_Decode(
                bytes + MUSIC_ROOM_HALF_BYTES, MUSIC_ROOM_HALF_BYTES,
                out->comment[row][1], "comment");
        }
    }
}

// Shows the comment of the tune that plays, two sprites to a row, the
// second only when its half of the row has text.
static void M_ShowComment(M_ROOM *const room)
{
    const MUSIC_ROOM_TUNE *const tune = &room->tunes[room->playing];
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        ANM_VM *const vm = &room->comment[i];
        const char *half = tune->comment[i / 2][i % 2];
        // A translated row shows whole on the sprite of its first half.
        // With comment_overlap, the second sprite draws the same row 247
        // pixels to the left, so it shows the part that the first one cuts
        // off.
        const char *const translated =
            g_EngineConfig->text.music_comments[room->playing][i / 2];
        const bool overlap = translated != nullptr
            && g_EngineConfig->music_room_layout.comment_overlap;
        if (translated != nullptr) {
            half = overlap || i % 2 == 0 ? translated : "";
        }
        if (overlap || half[0] != '\0') {
            vm->visible = true;
            if (overlap && i % 2 != 0) {
                const ANM_SPRITE *const sprite = vm->sprite_data;
                Result_Log(
                    Anm_RenderTextToTextureIndex(
                        sprite->slot, -247, (int32_t)sprite->y0,
                        (int32_t)sprite->texture_width, vm->font_width,
                        0xffe0c0, 0x300000, half),
                    LOG_LEVEL_WARNING);
                vm->shown = true;
            } else {
                Result_Log(
                    Anm_RenderText(vm, 0xffe0c0, 0x300000, "%s", half),
                    LOG_LEVEL_WARNING);
            }
        } else {
            vm->visible = false;
        }
        vm->pos = (VEC3) {
            (float)(i % 2) * 248.0f + 96.0f,
            320.0f + (float)(i / 2 * 16),
            0.0f,
        };
        vm->anchor = 3;
    }
}

// Returns whether the music room leaves.
static bool M_UpdateList(M_ROOM *const room)
{
    if (Buttons_IsPressed(BUTTONS_MASK_up)) {
        room->cursor--;
        if (room->cursor < 0) {
            room->cursor = room->tune_count - 1;
            room->list_top = room->tune_count - M_LIST_ROWS;
        } else if (room->list_top > room->cursor) {
            room->list_top = room->cursor;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_down)) {
        room->cursor++;
        if (room->cursor >= room->tune_count) {
            room->cursor = 0;
            room->list_top = 0;
        } else if (room->list_top <= room->cursor - M_LIST_ROWS) {
            room->list_top = room->cursor - (M_LIST_ROWS - 1);
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok) && room->tune_count != 0) {
        room->playing = room->cursor;
        Sound_PlayMusic(room->tunes[room->playing].path);
        M_ShowComment(room);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Scene_Notify(SCENE_EVENT_DONE);
        return true;
    }
    return false;
}

static CHAIN_STATUS M_Update(void)
{
    M_ROOM *const room = &m_Room;
    const M_STATE old_state = room->state;
    switch (room->state) {
    case M_STATE_INTRO:
        // The list takes input from the calc after the change, as the
        // original's intro handler reports no change.
        if (room->state_frames >= 8) {
            room->state = M_STATE_LIST;
        }
        break;
    case M_STATE_LIST:
        if (M_UpdateList(room)) {
            return CHAIN_REMOVE;
        }
        break;
    }
    if (old_state != room->state) {
        room->state_frames = 0;
    } else {
        room->state_frames++;
    }
    Anm_Step(&room->background);
    return CHAIN_CONTINUE;
}

static void M_DrawSprite(const ANM_VM *const vm, const uint32_t part)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    draw.part = part;
    Anm_DrawUnrotated(vm, &draw);
}

static void M_Draw(void)
{
    M_ROOM *const room = &m_Room;
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    M_DrawSprite(&room->background, 0);
    for (int32_t i = room->list_top; i < room->list_top + M_LIST_ROWS; i++) {
        // The original reads past its titles for a list shorter than ten
        // rows.
        if (i < 0 || i >= MUSIC_ROOM_TUNE_COUNT) {
            continue;
        }
        ANM_VM *const title = &room->titles[i];
        const uint32_t color = room->cursor != i
            ? COLOR_ARGB(0xe0, 0x80, 0x80, 0x80)
            : COLOR_WHITE;
        title->color = color;
        Ascii_SetColor(color);
        title->pos = (VEC3) {
            93.0f,
            104.0f + (float)((i + 1 - room->list_top) * 18) - 20.0f,
            0.0f,
        };
        M_DrawSprite(title, M_TITLE_PARTS + (uint32_t)i);
        VEC3 pos = title->pos;
        pos.x -= 60.0f;
        if (room->cursor == i) {
            Ascii_AddString(pos, "\x7f");
        }
        pos.x += 15.0f;
        Ascii_AddFormat(pos, "%2d.", i + 1);
    }
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        M_DrawSprite(&room->comment[i], M_COMMENT_PARTS + (uint32_t)i);
    }
    Ascii_SetColor(COLOR_WHITE);
}

static void M_InitSprite(ANM_VM *const vm, const int32_t sprite)
{
    Anm_ClearVm(vm);
    Anm_ResetVm(vm);
    Anm_SetSprite(vm, sprite);
}

// Returns the title of tune that the engine config gives, or the tune's.
static const char *M_GetTitle(const M_ROOM *const room, const int32_t tune)
{
    const char *const title = g_EngineConfig->text.music_titles[tune];
    return title != nullptr ? title : room->tunes[tune].title;
}

static RESULT M_Begin(const SCENE from)
{
    M_ROOM *const room = &m_Room;
    *room = (M_ROOM) {};
    MUST(Anm_LoadSurface(0, "data/result/music.jpg"));
    MUST(Anm_Load(0x29, "data/music00.anm", 0x100));
    MUST(Anm_Load(0x2a, "data/music01.anm", 0x101));
    MUST(Anm_Load(0x2b, "data/music02.anm", 0x111));
    Anm_ClearVm(&room->background);
    Anm_StartScript(&room->background, 0x100);
    room->state_frames = 0;
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), "data/musiccmt.txt", VFS_IN_MEMORY, &reader));
    room->tunes = Mem_AllocArrZ(MUSIC_ROOM_TUNE_COUNT, sizeof(MUSIC_ROOM_TUNE));
    const RESULT result =
        MusicRoom_ReadComments(&reader, room->tunes, &room->tune_count);
    Reader_Close(&reader);
    MUST(result, "data/musiccmt.txt");
    for (int32_t i = 0; i < room->tune_count; i++) {
        ANM_VM *const title = &room->titles[i];
        M_InitSprite(title, M_FIRST_TITLE_SPRITE + i);
        Result_Log(
            Anm_RenderText(
                title, 0xc0e0ff, 0x302080, "%s", M_GetTitle(room, i)),
            LOG_LEVEL_WARNING);
        title->pos =
            (VEC3) { 93.0f, 104.0f + (float)((i + 1) * 18) - 20.0f, 0.0f };
        title->anchor = 3;
    }
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        M_InitSprite(&room->comment[i], M_FIRST_COMMENT_SPRITE + i);
    }
    M_ShowComment(room);
    return OK;
}

static void M_End(const SCENE to)
{
    M_ROOM *const room = &m_Room;
    Mem_Free(room->tunes);
    room->tunes = nullptr;
    Anm_FreeSurface(0);
    Anm_Free(0x29);
    Anm_Free(0x2a);
    Anm_Free(0x2b);
}

RESULT MusicRoom_ReadComments(
    READER *const reader, MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT],
    int32_t *const count)
{
    *count = 0;
    const size_t size = Reader_Remaining(reader);
    uint8_t *const data = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
    M_RAW_TUNE *const raw =
        Mem_AllocArrZ(MUSIC_ROOM_TUNE_COUNT, sizeof(M_RAW_TUNE));
    M_TEXT text = { data, size, 0 };
    int32_t found = 0;
    while (text.position < text.size) {
        if (M_Current(&text) != '@') {
            text.position++;
            continue;
        }
        text.position++;
        if (text.position >= text.size || found >= MUSIC_ROOM_TUNE_COUNT) {
            break;
        }
        if (!M_ReadTune(&text, &raw[found++])) {
            break;
        }
    }
    for (int32_t i = 0; i < found; i++) {
        M_Convert(&raw[i], &tunes[i]);
    }
    *count = found;
    Mem_Free(raw);
    if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    return OK;
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
};
