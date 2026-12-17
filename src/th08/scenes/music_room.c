#include "th08/scenes/music_room.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/engine_config.h"
#include "th08/loading.h"
#include "th08/progress.h"
#include "th08/scene.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/chain.h"

#include <string.h>

// Holds a tune as the file stores it, in CP932.
typedef struct {
    uint8_t path[MUSIC_ROOM_PATH_SIZE];
    uint8_t title[MUSIC_ROOM_ROW_BYTES];
    uint8_t comment[MUSIC_ROOM_COMMENT_ROWS][MUSIC_ROOM_ROW_BYTES];
} M_RAW_TUNE;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t position;
} M_TEXT;

#define M_ANM_SLOT 0x17
#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 3
#define M_LIST_ROWS 10
#define M_FIRST_SPRITE 0x900
#define M_FIRST_TITLE_SPRITE 0x901
// text.anm's scripts, numbered from 0x700.
#define M_FIRST_COMMENT_SCRIPT 0x70a
#define M_PLAYING_SCRIPT 0x711
#define M_TITLE_PARTS 0x100
#define M_COMMENT_PARTS 0x200
// The rows of a comment appear on state frames 10 to 22, one each second.
#define M_FIRST_COMMENT_FRAME 10
#define M_COMMENT_FRAME_STEP 2

#define M_SELECTED_INTERRUPT 1
#define M_UNSELECTED_INTERRUPT 2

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
    bool heard[MUSIC_ROOM_TUNE_COUNT];
    ANM_VM background;
    ANM_VM titles[MUSIC_ROOM_TUNE_COUNT];
    ANM_VM comment[MUSIC_ROOM_COMMENT_ROWS];
    ANM_VM now_playing; // the first comment row of the tune that plays
} M_ROOM;

static const STRING m_NotHeardComment[MUSIC_ROOM_COMMENT_ROWS] = {
    STRING_MUSIC_ROOM_UNHEARD_HEADER, STRING_MUSIC_ROOM_UNHEARD_1,
    STRING_MUSIC_ROOM_UNHEARD_2,      STRING_MUSIC_ROOM_UNHEARD_3,
    STRING_MUSIC_ROOM_UNHEARD_4,      STRING_MUSIC_ROOM_UNHEARD_5,
    STRING_MUSIC_ROOM_UNHEARD_6,
};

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
        || !M_CopyLine(text, tune->title, sizeof(tune->title))
        || !M_SkipBreaks(text)) {
        return false;
    }
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        if (M_Current(text) == '@') {
            break;
        }
        if (!M_CopyLine(text, tune->comment[row], sizeof(tune->comment[row]))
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
        M_Decode(
            raw->comment[row], sizeof(raw->comment[row]), out->comment[row],
            "comment");
    }
}

// Returns comment row of the tune at the cursor, or its translation.
static const char *M_GetComment(const M_ROOM *const room, const int32_t row)
{
    const char *const translated =
        g_EngineConfig->text.music_comments[room->cursor][row];
    if (translated != nullptr) {
        return translated;
    }
    return room->tunes[room->cursor].comment[row];
}

// Sends interrupt 1 to the title under the cursor and 2 to the others.
static void M_HighlightCursor(M_ROOM *const room)
{
    for (int32_t i = 0; i < MUSIC_ROOM_TUNE_COUNT; i++) {
        room->titles[i].pending_interrupt =
            i == room->cursor ? M_SELECTED_INTERRUPT : M_UNSELECTED_INTERRUPT;
    }
}

// Highlights the tune at the cursor and hides the comment, which then shows
// again a row a frame.
static void M_MoveCursor(M_ROOM *const room)
{
    M_HighlightCursor(room);
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        room->comment[i].pending_interrupt = M_UNSELECTED_INTERRUPT;
    }
    room->state_frames = 0;
}

static void M_RenderRow(ANM_VM *const vm, const char *const row)
{
    if (row[0] != '\0') {
        vm->visible = true;
        Result_Log(
            Anm_RenderText(vm, 0xffe0c0, 0x300000, "%s", row),
            LOG_LEVEL_WARNING);
    } else {
        vm->visible = false;
    }
}

// Shows the comment row of the tune at the cursor that state_frames is
// due for: its own text once it played or is heard, else the warning.
static void M_ShowCommentRow(M_ROOM *const room)
{
    const int32_t frames = room->state_frames - M_FIRST_COMMENT_FRAME;
    if (frames < 0 || frames % M_COMMENT_FRAME_STEP != 0) {
        return;
    }
    const int32_t row = frames / M_COMMENT_FRAME_STEP;
    if (row >= MUSIC_ROOM_COMMENT_ROWS) {
        return;
    }
    ANM_VM *const vm = &room->comment[row];
    Anm_StartScript(vm, M_FIRST_COMMENT_SCRIPT + row);
    vm->pending_interrupt = M_SELECTED_INTERRUPT;
    const bool known =
        room->playing == room->cursor || room->heard[room->cursor];
    M_RenderRow(
        vm,
        known ? M_GetComment(room, row) : g_Strings[m_NotHeardComment[row]]);
}

static void M_Play(M_ROOM *const room)
{
    room->playing = room->cursor;
    Sound_PlayMusic(room->tunes[room->playing].path);
    room->state_frames = 0;
    Anm_StartScript(&room->now_playing, M_PLAYING_SCRIPT);
    room->now_playing.pending_interrupt = M_SELECTED_INTERRUPT;
    Result_Log(
        Anm_RenderText(
            &room->now_playing, 0xffe0c0, 0x300000, "%s",
            M_GetComment(room, 0)),
        LOG_LEVEL_WARNING);
}

// Returns whether the room leaves.
static bool M_UpdateList(M_ROOM *const room)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        room->cursor--;
        if (room->cursor < 0) {
            room->cursor = room->tune_count - 1;
            room->list_top = room->tune_count - M_LIST_ROWS;
            if (room->list_top < 0) {
                room->list_top = 0;
            }
        } else if (room->list_top > room->cursor) {
            room->list_top = room->cursor;
        }
        M_MoveCursor(room);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        room->cursor++;
        if (room->cursor >= room->tune_count) {
            room->cursor = 0;
            room->list_top = 0;
        } else if (room->list_top <= room->cursor - M_LIST_ROWS) {
            room->list_top = room->cursor - (M_LIST_ROWS - 1);
        }
        M_MoveCursor(room);
    }
    if (room->tune_count != 0) {
        M_ShowCommentRow(room);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok) && room->tune_count != 0) {
        M_Play(room);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Loading_Start((VEC3) { 500.0f, 440.0f, 0.0f });
        Scene_Notify(SCENE_EVENT_DONE);
        return true;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_skip)) {
        Sound_FadeOutMusic(8.0f);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_retry) && room->tune_count != 0) {
        Sound_PlayMusic(room->tunes[room->playing].path);
    }
    // Counts on top of M_Update's count, so the list's frames run two to a
    // calc.
    room->state_frames++;
    return false;
}

static CHAIN_STATUS M_Update(void)
{
    M_ROOM *const room = &m_Room;
    const M_STATE old_state = room->state;
    switch (room->state) {
    case M_STATE_INTRO:
        if (room->state_frames == 0) {
            M_HighlightCursor(room);
            for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
                room->comment[i].pending_interrupt = M_SELECTED_INTERRUPT;
            }
        }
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
    for (int32_t i = 0; i < MUSIC_ROOM_TUNE_COUNT; i++) {
        Anm_Step(&room->titles[i]);
    }
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        Anm_Step(&room->comment[i]);
    }
    Anm_Step(&room->now_playing);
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
        if (i >= room->tune_count) {
            break;
        }
        ANM_VM *const title = &room->titles[i];
        Ascii_SetColor(title->color);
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
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        M_DrawSprite(&room->comment[i], M_COMMENT_PARTS + (uint32_t)i);
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddString((VEC3) { 320.0f, 32.0f, 0.0f }, "Now Playing");
    ANM_VM now_playing = room->now_playing;
    now_playing.pos = (VEC3) { 320.0f, 52.0f, 0.0f };
    now_playing.color = COLOR_WHITE;
    M_DrawSprite(&now_playing, M_COMMENT_PARTS + MUSIC_ROOM_COMMENT_ROWS);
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
    memset(room, 0, sizeof(*room));
    MUST(Anm_LoadSurface(0, "result/music.jpg"));
    MUST(Anm_Load(M_ANM_SLOT, "music00.anm", M_FIRST_SPRITE));
    Anm_ClearVm(&room->background);
    Anm_StartScript(&room->background, M_FIRST_SPRITE);
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), "sprt/musiccmt.txt", VFS_IN_MEMORY, &reader));
    room->tunes = Mem_AllocArrZ(MUSIC_ROOM_TUNE_COUNT, sizeof(MUSIC_ROOM_TUNE));
    const RESULT result =
        MusicRoom_ReadComments(&reader, room->tunes, &room->tune_count);
    Reader_Close(&reader);
    MUST(result, "sprt/musiccmt.txt");
    for (int32_t i = 0; i < room->tune_count; i++) {
        room->heard[i] = g_Progress->play_stats.bgm_heard[i] != 0;
        ANM_VM *const title = &room->titles[i];
        Anm_ClearVm(title);
        Anm_StartScript(title, M_FIRST_TITLE_SPRITE + i);
        RESULT rendered;
        if (room->heard[i]) {
            rendered = Anm_RenderText(
                title, 0xc0e0ff, 0x302080, "%s", M_GetTitle(room, i));
        } else {
            rendered =
                Anm_RenderText(title, 0x80a0c0, 0x100040, "？？？？？？？？");
        }
        Result_Log(rendered, LOG_LEVEL_WARNING);
        title->pos =
            (VEC3) { 93.0f, 104.0f + (float)((i + 1) * 18) - 20.0f, 0.0f };
        title->anchor = 3;
    }
    return OK;
}

static void M_End(const SCENE to)
{
    M_ROOM *const room = &m_Room;
    Mem_Free(room->tunes);
    room->tunes = nullptr;
    Anm_FreeSurface(0);
    Anm_Free(M_ANM_SLOT);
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
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
