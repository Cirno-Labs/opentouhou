#include "th095/scenes/music_room.h"

#include "th095/buttons.h"
#include "th095/engine_config.h"
#include "th095/menu.h"
#include "th095/sound.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"

#include <string.h>

#define M_CALC_PRIORITY 4
#define M_TEXT_SLOT 0

#define M_COMMENT_FILE "musiccmt.txt"
#define M_TITLE_MUSIC "bgm/th095_00.wav"

#define M_HEADING_SCRIPT 0x17
#define M_FIRST_TUNE_SCRIPT 0x83
#define M_FIRST_COMMENT_SCRIPT 1

#define M_COLOR_TEXT 0xdfdfff
#define M_BACKGROUND_FADE 1

// The tune names show one every 2 calcs from the 2nd calc, and the
// comment's rows one every 2 calcs from the 10th of the choice.
#define M_CALCS_PER_ROW 2
#define M_FIRST_TUNE_CALC 2
#define M_TUNES_CALCS 30
#define M_FIRST_COMMENT_CALC 10

typedef enum {
    M_TUNE_DISMISS = 1,
    M_TUNE_SELECT = 2, // and M_TUNE_SELECT + 1 deselects
} M_TUNE_INTERRUPT;

typedef enum {
    M_COMMENT_FADE = 1,
    M_COMMENT_SHOW = 2,
    M_COMMENT_HIDE = 3,
} M_COMMENT_INTERRUPT;

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_TUNES = 1,
    M_PHASE_BROWSE = 2,
} M_PHASE;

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

typedef struct {
    MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT];
    int32_t tune_count;
    ANM_ID rows[MUSIC_ROOM_TUNE_COUNT];
    ANM_ID comment[MUSIC_ROOM_COMMENT_ROWS];
} M_ROOM;

static M_ROOM m_Room;

static bool M_IsBreak(const uint8_t c)
{
    return c == '\n' || c == '\r';
}

static void M_SkipBreaks(M_TEXT *const text)
{
    while (text->position < text->size
           && M_IsBreak(text->data[text->position])) {
        text->position++;
    }
}

static void M_ExtractLine(
    M_TEXT *const text, uint8_t *const out, const size_t size)
{
    const size_t start = text->position;
    while (text->position < text->size
           && !M_IsBreak(text->data[text->position])) {
        text->position++;
    }
    if (text->position >= text->size) {
        return;
    }
    size_t length = text->position - start;
    if (length > size - 1) {
        length = size - 1;
    }
    memcpy(out, &text->data[start], length);
    out[length] = 0;
    M_SkipBreaks(text);
}

static void M_SkipLine(M_TEXT *const text)
{
    while (text->position < text->size
           && !M_IsBreak(text->data[text->position])) {
        text->position++;
    }
    M_SkipBreaks(text);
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
    memset(out, 0, sizeof(*out));
    memcpy(out->path, raw->path, sizeof(out->path));
    M_Decode(raw->title, sizeof(raw->title), out->title, "title");
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        M_Decode(
            raw->comment[row], sizeof(raw->comment[row]), out->comment[row],
            "comment");
    }
}

// Returns the row of the 2-calc interval that the timer reached in this
// calc from first on, or -1 when it reached none.
static int32_t M_RowDue(const int32_t first)
{
    const FRAME_TIMER *const timer = &g_Menu->timer;
    if (timer->current < first || timer->current == timer->previous
        || timer->current % M_CALCS_PER_ROW != 0) {
        return -1;
    }
    return (timer->current - first) / M_CALCS_PER_ROW;
}

static void M_ShowTune(const int32_t tune)
{
    ANM_VM *const vm = Anm_Find(m_Room.rows[tune]);
    if (vm == nullptr) {
        return;
    }
    const char *const translated = g_EngineConfig->text.music_titles[tune];
    const char *const title =
        translated != nullptr ? translated : m_Room.tunes[tune].title;
    Result_Log(
        Anm_RenderTextFmt(vm, ANM_TEXT_LEFT, M_COLOR_TEXT, title),
        LOG_LEVEL_WARNING);
    vm->pending_interrupt =
        (int16_t)(M_TUNE_SELECT + (tune != g_Menu->cursor.selection));
}

static void M_ShowCommentRow(const int32_t row)
{
    ANM_VM *const vm = Anm_Find(m_Room.comment[row]);
    if (vm == nullptr) {
        return;
    }
    const int32_t tune = g_Menu->cursor.selection;
    const char *const translated =
        g_EngineConfig->text.music_comments[tune][row];
    const char *const text =
        translated != nullptr ? translated : m_Room.tunes[tune].comment[row];
    Result_Log(
        Anm_RenderTextFmt(vm, ANM_TEXT_LEFT, M_COLOR_TEXT, text),
        LOG_LEVEL_WARNING);
    vm->pending_interrupt = M_COMMENT_SHOW;
}

static void M_InterruptComment(const int16_t interrupt)
{
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        Anm_Interrupt(m_Room.comment[row], interrupt);
    }
}

static bool M_LoadTunes(void)
{
    READER reader;
    if (!Result_Log(
            Vfs_Open(Host_GetFiles(), M_COMMENT_FILE, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        return false;
    }
    const bool read = Result_Log(
        MusicRoom_ReadComments(&reader, m_Room.tunes, &m_Room.tune_count),
        LOG_LEVEL_WARNING);
    Reader_Close(&reader);
    return read;
}

static void M_Leave(void)
{
    Menu_Pop();
    for (int32_t tune = 0; tune < m_Room.tune_count; tune++) {
        Anm_Interrupt(m_Room.rows[tune], M_TUNE_DISMISS);
    }
    M_InterruptComment(M_COMMENT_FADE);
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    Menu_LeaveSubmenu(M_HEADING_SCRIPT);
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Sound_PlayMusic(M_TITLE_MUSIC);
    Scene_Notify(SCENE_EVENT_DONE);
}

// Opens the room; returns false when it has no tunes to show and left.
static bool M_Enter(void)
{
    Menu_Push();
    Menu_Interrupt(MENU_SCRIPT_BACKGROUND_LEFT, M_BACKGROUND_FADE);
    Menu_Interrupt(MENU_SCRIPT_BACKGROUND_RIGHT, M_BACKGROUND_FADE);
    Anm_ClearTexture(ANM_SLOT_TEXTURE(M_TEXT_SLOT, 0));
    Anm_ClearTexture(MENU_CONTENT_TEXTURE);
    Menu_EnterSubmenu(M_HEADING_SCRIPT);
    Menu_SetPhase(M_PHASE_TUNES);
    if (!M_LoadTunes()) {
        M_Leave();
        return false;
    }
    for (int32_t tune = 0; tune < m_Room.tune_count; tune++) {
        m_Room.rows[tune] =
            Anm_Spawn(MENU_ANM_SLOT, M_FIRST_TUNE_SCRIPT + tune);
    }
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        m_Room.comment[row] =
            Anm_Spawn(M_TEXT_SLOT, M_FIRST_COMMENT_SCRIPT + row);
    }
    Menu_SetCount(m_Room.tune_count);
    Menu_Select(0);
    return true;
}

static void M_UpdateTunes(void)
{
    const int32_t tune = M_RowDue(M_FIRST_TUNE_CALC);
    if (tune >= 0 && tune < m_Room.tune_count) {
        M_ShowTune(tune);
    }
    if (g_Menu->timer.current >= M_TUNES_CALCS) {
        Menu_SetPhase(M_PHASE_BROWSE);
    }
}

static void M_UpdateBrowse(void)
{
    const int32_t row = M_RowDue(M_FIRST_COMMENT_CALC);
    if (row >= 0 && row < MUSIC_ROOM_COMMENT_ROWS) {
        M_ShowCommentRow(row);
    }
    if (Menu_MoveCursor()) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        for (int32_t tune = 0; tune < m_Room.tune_count; tune++) {
            ANM_VM *const vm = Anm_Find(m_Room.rows[tune]);
            if (vm != nullptr) {
                const bool selected = tune == g_Menu->cursor.selection;
                vm->pending_interrupt = (int16_t)(M_TUNE_SELECT + !selected);
            }
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_InterruptComment(M_COMMENT_HIDE);
        Menu_SetPhase(M_PHASE_BROWSE);
        Sound_PlayMusic(m_Room.tunes[g_Menu->cursor.selection].path);
    } else if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Room, 0, sizeof(m_Room));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        if (!M_Enter()) {
            break;
        }
        [[fallthrough]];
    case M_PHASE_TUNES:
        M_UpdateTunes();
        break;
    case M_PHASE_BROWSE:
        M_UpdateBrowse();
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneMusicRoom = {
    .begin = M_Begin,
    .update = M_Update,
    .calc_priority = M_CALC_PRIORITY,
};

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
        if (text.data[text.position] != '@' || found >= MUSIC_ROOM_TUNE_COUNT) {
            M_SkipLine(&text);
            continue;
        }
        text.position++;
        M_RAW_TUNE *const tune = &raw[found++];
        M_ExtractLine(&text, tune->path, sizeof(tune->path));
        M_ExtractLine(&text, tune->title, sizeof(tune->title));
        for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
            M_ExtractLine(
                &text, tune->comment[row], sizeof(tune->comment[row]));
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
