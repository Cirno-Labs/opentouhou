#include "th09/scenes/music_room.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/engine_config.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/sound.h"
#include "th09/strings.h"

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

#define M_CALC_PRIORITY 2
// Draws after the title, as the original draws the state over the menu.
#define M_DRAW_PRIORITY 4
#define M_OPEN_FRAMES 8
#define M_LIST_ROWS 10
// The menu's sprite of the first title; the original hides the titles up
// to the 30th as the list scrolls.
#define M_FIRST_TITLE 0x9f
#define M_HIDDEN_TITLES 30
// text.anm's scripts, numbered from 0x700.
#define M_FIRST_COMMENT_SCRIPT 0x706
#define M_COMMENT_SPRITES 8
#define M_PLAYING_PART (MENU_SPRITE_COUNT + 1)
#define M_FIRST_COMMENT_PART (MENU_SPRITE_COUNT + 2)
// The title menu's entry that the room goes back to.
#define M_MUSIC_ROOM_ENTRY 5

typedef enum {
    M_SUB_ENTER,
    M_SUB_LIST,
} M_SUB_STATE;

typedef struct {
    M_SUB_STATE sub_state;
    int32_t input_lockout;
    int32_t cursor;
    int32_t list_top;
    int32_t playing;
    bool paused;
    int32_t tune_count;
    MUSIC_ROOM_TUNE *tunes;
    ANM_VM comment[M_COMMENT_SPRITES];
} M_ROOM;

static const STRING m_NotHeardComment[3] = {
    STRING_MUSIC_ROOM_UNHEARD_HEADER,
    STRING_MUSIC_ROOM_UNHEARD_1,
    STRING_MUSIC_ROOM_UNHEARD_2,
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
    M_Decode(raw->title, MUSIC_ROOM_PREFIX_BYTES, out->prefix, "title");
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        M_Decode(
            raw->comment[row], sizeof(raw->comment[row]), out->comment[row],
            "comment");
    }
}

// Returns comment row of the tune that plays, its translation, or the
// warning for a tune not heard yet.
static const char *M_GetComment(const M_ROOM *const room, const int32_t row)
{
    if (g_Progress->play_stats.bgm_heard[room->playing] == 0) {
        return row < 3 ? g_Strings[m_NotHeardComment[row]] : " ";
    }
    const char *const translated = row < ENGINE_TEXT_COMMENT_ROWS
        ? g_EngineConfig->text.music_comments[room->playing][row]
        : nullptr;
    if (translated != nullptr) {
        return translated;
    }
    if (row >= MUSIC_ROOM_COMMENT_ROWS) {
        return "";
    }
    return room->tunes[room->playing].comment[row];
}

// Pops itself and the title after a file failed to load, which quits.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_CONTINUE;
}

static RESULT M_LoadTunes(M_ROOM *const room)
{
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), "sprt/musiccmt.txt", VFS_IN_MEMORY, &reader));
    const RESULT result =
        MusicRoom_ReadComments(&reader, room->tunes, &room->tune_count);
    Reader_Close(&reader);
    MUST(result, "sprt/musiccmt.txt");
    return OK;
}

// Lights the title at the cursor and shows the ten from list_top.
static void M_ShowList(const M_ROOM *const room)
{
    for (int32_t i = 0; i < room->tune_count; i++) {
        Menu_GetSprite(M_FIRST_TITLE + i)->pending_interrupt = 8;
    }
    Menu_GetSprite(M_FIRST_TITLE + room->cursor)->pending_interrupt = 7;
    for (int32_t i = 0; i < room->list_top; i++) {
        Menu_GetSprite(M_FIRST_TITLE + i)->visible = false;
    }
    int32_t end = room->list_top + M_LIST_ROWS;
    if (end > room->tune_count) {
        end = room->tune_count;
    }
    for (int32_t i = room->list_top; i < end; i++) {
        ANM_VM *const vm = Menu_GetSprite(M_FIRST_TITLE + i);
        vm->visible = true;
        vm->pos.y = (float)((i - room->list_top + 1) * 18) + 104.0f - 20.0f;
    }
    for (int32_t i = end; i < M_HIDDEN_TITLES; i++) {
        Menu_GetSprite(M_FIRST_TITLE + i)->visible = false;
    }
}

static void M_RenderTitle(const M_ROOM *const room, const int32_t i)
{
    ANM_VM *const vm = Menu_GetSprite(M_FIRST_TITLE + i);
    Anm_StartScript(vm, MENU_FIRST_SPRITE + M_FIRST_TITLE + i);
    const MUSIC_ROOM_TUNE *const tune = &room->tunes[i];
    RESULT rendered;
    if (g_Progress->play_stats.bgm_heard[i] != 0) {
        const char *const translated = g_EngineConfig->text.music_titles[i];
        const char *const title =
            translated != nullptr ? translated : tune->title;
        rendered = Anm_RenderText(vm, 0xd0e0ff, 0x302080, "%s", title);
    } else {
        rendered = Anm_RenderText(
            vm, 0x80a0a0, 0x100040, g_Strings[STRING_MUSIC_ROOM_LOCKED],
            tune->prefix);
    }
    Result_Log(rendered, LOG_LEVEL_WARNING);
    vm->pos = (VEC3) { 93.0f, (float)((i + 1) * 18) + 104.0f - 20.0f, 0.0f };
    vm->anchor = 3;
}

static void M_StartComment(M_ROOM *const room)
{
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        Anm_StartScript(&room->comment[i], M_FIRST_COMMENT_SCRIPT + i);
    }
}

static CHAIN_STATUS M_Enter(M_ROOM *const room)
{
    const RESULT result = Anm_LoadSurface(0, "title/music00.png");
    if (!IS_OK(result)) {
        return M_FailLoad(result);
    }
    Menu_Interrupt(16);
    Menu_StepSprites();
    room->cursor = 0;
    room->list_top = 0;
    Menu_HideHelp();
    const RESULT loaded = M_LoadTunes(room);
    if (!IS_OK(loaded)) {
        return M_FailLoad(loaded);
    }
    for (int32_t i = 0; i < room->tune_count; i++) {
        M_RenderTitle(room, i);
    }
    M_ShowList(room);
    room->playing = room->cursor;
    M_StartComment(room);
    room->paused = false;
    return CHAIN_AGAIN;
}

// Shows comment row of the tune that plays on the even calcs from 2 to 16
// after it started.
static void M_ShowCommentRow(M_ROOM *const room)
{
    const int32_t lockout = room->input_lockout;
    if (lockout < 2 || lockout > M_COMMENT_SPRITES * 2 || lockout % 2 != 0) {
        return;
    }
    const int32_t row = lockout / 2 - 1;
    ANM_VM *const vm = &room->comment[row];
    vm->pending_interrupt = 1;
    Result_Log(
        Anm_RenderText(vm, 0xe0e0ff, 0x302080, "%s", M_GetComment(room, row)),
        LOG_LEVEL_WARNING);
}

static void M_MoveCursor(M_ROOM *const room)
{
    if (Menu_MoveCursor(&room->cursor, room->tune_count) == 0) {
        return;
    }
    if (room->cursor < room->list_top) {
        room->list_top = room->cursor;
    } else if (room->cursor >= room->list_top + M_LIST_ROWS) {
        room->list_top = room->cursor - (M_LIST_ROWS - 1);
        if (room->list_top < 0) {
            room->list_top = 0;
        }
    }
    M_ShowList(room);
}

static void M_Resume(M_ROOM *const room)
{
    if (room->paused) {
        Sound_ResumeMusic();
    }
    room->paused = false;
}

static CHAIN_STATUS M_UpdateList(M_ROOM *const room)
{
    M_ShowCommentRow(room);
    M_MoveCursor(room);
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_focus)) {
        Sound_FadeOutMusic(20.0f);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_quit)) {
        if (room->paused) {
            Sound_ResumeMusic();
        } else {
            Sound_PauseMusic();
        }
        room->paused = !room->paused;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_retry)) {
        M_Resume(room);
        Sound_PlayMusic(room->tunes[room->playing].path);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        M_Resume(room);
        room->playing = room->cursor;
        Sound_PlayMusic(room->tunes[room->playing].path);
        room->input_lockout = 0;
        M_StartComment(room);
    } else if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Menu_SetReturn(MENU_RETURN_MENU, M_MUSIC_ROOM_ENTRY);
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    return CHAIN_AGAIN;
}

static CHAIN_STATUS M_Update(void)
{
    M_ROOM *const room = &m_Room;
    switch (room->sub_state) {
    case M_SUB_ENTER:
        if (room->input_lockout == 0) {
            const CHAIN_STATUS status = M_Enter(room);
            if (status != CHAIN_AGAIN) {
                return status;
            }
        }
        if (room->input_lockout == M_OPEN_FRAMES) {
            room->sub_state = M_SUB_LIST;
            room->input_lockout = 0;
        }
        break;
    case M_SUB_LIST: {
        const CHAIN_STATUS status = M_UpdateList(room);
        if (status != CHAIN_AGAIN) {
            return status;
        }
        break;
    }
    }
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        Anm_Step(&room->comment[i]);
    }
    room->input_lockout++;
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

// Draws the title of the tune that plays in white below the list, then
// its comment.
static void M_Draw(void)
{
    const M_ROOM *const room = &m_Room;
    if (room->sub_state != M_SUB_LIST) {
        return;
    }
    ANM_VM playing = *Menu_GetSprite(M_FIRST_TITLE + room->playing);
    playing.color = COLOR_WHITE;
    playing.pos.x = 208.0f;
    playing.pos.y = 293.0f;
    M_DrawSprite(&playing, M_PLAYING_PART);
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        M_DrawSprite(&room->comment[i], M_FIRST_COMMENT_PART + (uint32_t)i);
    }
}

static RESULT M_Begin(const SCENE from)
{
    M_ROOM *const room = &m_Room;
    memset(room, 0, sizeof(*room));
    room->tunes = Mem_AllocArrZ(MUSIC_ROOM_TUNE_COUNT, sizeof(MUSIC_ROOM_TUNE));
    for (int32_t i = 0; i < M_COMMENT_SPRITES; i++) {
        Anm_ClearVm(&room->comment[i]);
    }
    return OK;
}

static void M_End(const SCENE to)
{
    M_ROOM *const room = &m_Room;
    Mem_Free(room->tunes);
    room->tunes = nullptr;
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
