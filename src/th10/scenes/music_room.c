#include "th10/scenes/music_room.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/engine_config.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 6
#define M_LAYER 15
#define M_TEXT_SLOT 0

#define M_COMMENT_FILE "musiccmt.txt"
#define M_TITLE_MUSIC "bgm/th10_02.wav"

// title.anm's scripts: the room's frame and its backdrop, the arrows beside
// the title menu, the first tune row and the title logo.
#define M_FRAME_SCRIPT 95
#define M_BACKDROP_SCRIPT 103
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
#define M_FIRST_ROW_SCRIPT 173
// ascii.anm's script under the frame, and text.anm's first comment row.
#define M_ASCII_FRAME_SCRIPT 8
#define M_FIRST_COMMENT_SCRIPT 39

#define M_SHOWN 2
#define M_DIMMED 3
#define M_ARROWS_RETURN 8

#define M_SE_CANCEL 11
#define M_SE_MOVE 12

#define M_COLOR_TEXT 0xffffff
#define M_COLOR_WARNING 0x8080ff

#define M_LIST_ROWS 10
#define M_ROWS_PER_CALC 2
#define M_LOAD_CALCS 10
#define M_DELAY_CALCS 4
#define M_LEAVE_CALCS 10
#define M_EASE_CALCS 4
#define M_ROW_X 64.0f
#define M_ROW_Y 96.0f
#define M_ROW_HEIGHT 20.0f
#define M_SELECTED_SHIFT 4.0f
// A row closer than this to its place slides there; a farther one jumps.
#define M_SLIDE_DISTANCE 40.0f

typedef enum {
    M_PHASE_LOAD = 0,
    M_PHASE_DELAY = 1,
    M_PHASE_BROWSE = 2,
    M_PHASE_LEAVE = 3,
} M_PHASE;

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

typedef struct {
    MUSIC_ROOM_TUNE tunes[MUSIC_ROOM_TUNE_COUNT];
    int32_t tune_count;
    int32_t list_top; // the tune of the first row shown
    int32_t shown_tune; // the tune whose comment shows
    int32_t comment_row; // the next comment row to show
    // The tune at the cursor is not heard yet and shows the warning, so
    // the next confirm plays it.
    bool warned;
    ANM_ID ascii_frame;
    ANM_ID rows[MUSIC_ROOM_TUNE_COUNT];
    ANM_ID comment[MUSIC_ROOM_COMMENT_ROWS];
} M_ROOM;

// The rows of the warning for a tune not heard yet; -1 marks a blank row.
static const int32_t m_WarningRows[MUSIC_ROOM_COMMENT_ROWS] = {
    -1,
    STRING_MUSIC_ROOM_UNHEARD_1,
    -1,
    STRING_MUSIC_ROOM_UNHEARD_2,
    STRING_MUSIC_ROOM_UNHEARD_3,
    -1,
    STRING_MUSIC_ROOM_UNHEARD_4,
    STRING_MUSIC_ROOM_UNHEARD_5,
};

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

// Copies the line into out, cut to size - 1 bytes, and skips the breaks
// after it. Leaves out as it is when the data ends before a break.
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

// Places the row of tune at pos and moves pos down a row. The row shows
// among the ten from the list top, and at the cursor it is lit and 4
// pixels to the left. It moves to its place over 4 calcs, or with jump set
// jumps there from far away.
static void M_PlaceRow(const int32_t tune, VEC3 *const pos, const bool jump)
{
    ANM_VM *const vm = Anm_Find(m_Room.rows[tune]);
    if (vm == nullptr) {
        m_Room.rows[tune] = 0;
        return;
    }
    vm->shown = tune >= m_Room.list_top && tune < m_Room.list_top + M_LIST_ROWS;
    const bool selected = tune == g_Menu->cursor.selection;
    VEC3 goal = *pos;
    if (selected) {
        goal.x -= M_SELECTED_SHIFT;
    }
    if (jump && fabsf(vm->pos.y - goal.y) >= M_SLIDE_DISTANCE) {
        vm->pos = goal;
        Anm_RenewPresentation(vm);
    } else {
        Anm_EasePos(vm, M_EASE_CALCS, ANM_EASE_LINEAR, goal);
    }
    pos->y += M_ROW_HEIGHT;
    vm->pending_interrupt = selected ? M_SHOWN : M_DIMMED;
}

static void M_ShowRowText(const int32_t tune)
{
    ANM_VM *const vm = Anm_Find(m_Room.rows[tune]);
    if (vm == nullptr) {
        return;
    }
    RESULT result;
    if (g_Progress->settings.bgm_heard[tune]) {
        const char *const translated = g_EngineConfig->text.music_titles[tune];
        const char *const title =
            translated != nullptr ? translated : m_Room.tunes[tune].title;
        result = Anm_RenderText(vm, M_COLOR_TEXT, "%s", title);
    } else {
        result = Anm_RenderText(
            vm, M_COLOR_TEXT, g_Strings[STRING_MUSIC_ROOM_LOCKED], tune + 1);
    }
    Result_Log(result, LOG_LEVEL_WARNING);
}

// Shows the next comment row of the tune chosen last, every other calc.
static void M_ShowCommentRow(void)
{
    const int32_t row = m_Room.comment_row;
    if (g_Menu->timer.current % 2 != 0 || row >= MUSIC_ROOM_COMMENT_ROWS) {
        return;
    }
    ANM_VM *const vm = Anm_Find(m_Room.comment[row]);
    if (vm == nullptr) {
        m_Room.comment[row] = 0;
    } else {
        RESULT result;
        if (!g_Progress->settings.bgm_heard[m_Room.shown_tune]
            && m_Room.warned) {
            const int32_t id = m_WarningRows[row];
            const char *const text = id < 0 ? "　" : g_Strings[id];
            result = Anm_RenderText(vm, M_COLOR_WARNING, "%s", text);
        } else {
            const int32_t tune = m_Room.shown_tune;
            const char *const translated =
                g_EngineConfig->text.music_comments[tune][row];
            const char *const text = translated != nullptr
                ? translated
                : m_Room.tunes[tune].comment[row];
            result = Anm_RenderText(vm, M_COLOR_TEXT, "%s", text);
        }
        Result_Log(result, LOG_LEVEL_WARNING);
        vm->pending_interrupt = M_SHOWN;
    }
    m_Room.comment_row++;
}

static bool M_Load(void)
{
    READER reader;
    if (!Result_Log(
            Vfs_Open(Host_GetFiles(), M_COMMENT_FILE, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        return false;
    }
    const RESULT result =
        MusicRoom_ReadComments(&reader, m_Room.tunes, &m_Room.tune_count);
    Reader_Close(&reader);
    return Result_Log(result, LOG_LEVEL_WARNING);
}

// Opens the room and loads its tunes. Returns false when musiccmt.txt
// does not load.
static bool M_Open(void)
{
    Menu_SetCount(6);
    Menu_Select(0);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Room.ascii_frame = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    m_Room.tune_count = 0;
    if (!M_Load()) {
        return false;
    }
    Menu_SetCount(m_Room.tune_count);
    Menu_Select(0);
    m_Room.list_top = 0;
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        m_Room.comment[row] = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, M_FIRST_COMMENT_SCRIPT + row,
            M_LAYER);
    }
    m_Room.comment_row = 0;
    m_Room.shown_tune = 0;
    m_Room.warned = false;
    return true;
}

// Adds the rows of two more tunes, each sliding in from where its script
// starts it.
static void M_AddRows(void)
{
    const int32_t calc = g_Menu->timer.current;
    const float top = M_ROW_Y - (float)m_Room.list_top * M_ROW_HEIGHT;
    VEC3 pos = { M_ROW_X, top + (float)(calc * 40 - 40), 0.0f };
    const int32_t first = calc * M_ROWS_PER_CALC - M_ROWS_PER_CALC;
    for (int32_t tune = first; tune < first + M_ROWS_PER_CALC; tune++) {
        if (tune >= m_Room.tune_count) {
            break;
        }
        m_Room.rows[tune] = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, MENU_ANM_SLOT, M_FIRST_ROW_SCRIPT + tune,
            M_LAYER);
        M_ShowRowText(tune);
        M_PlaceRow(tune, &pos, false);
    }
}

// Keeps the cursor among the ten rows shown and moves every row to its
// place.
static void M_Scroll(void)
{
    const int32_t selection = g_Menu->cursor.selection;
    if (selection < m_Room.list_top) {
        m_Room.list_top = selection;
    } else if (selection >= m_Room.list_top + M_LIST_ROWS) {
        m_Room.list_top = selection - (M_LIST_ROWS - 1);
    }
    const float top = M_ROW_Y - (float)m_Room.list_top * M_ROW_HEIGHT;
    VEC3 pos = { M_ROW_X, top, 0.0f };
    for (int32_t tune = 0; tune < m_Room.tune_count; tune++) {
        M_PlaceRow(tune, &pos, true);
    }
}

// Hides the comment and shows the tune at the cursor's from its first row.
// Plays the tune when it was heard or warned about, and otherwise stops the
// music and warns.
static void M_Choose(void)
{
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        Anm_Interrupt(m_Room.comment[row], M_DIMMED);
    }
    m_Room.shown_tune = g_Menu->cursor.selection;
    m_Room.comment_row = 0;
    Menu_SetPhase(M_PHASE_BROWSE);
    if (!g_Progress->settings.bgm_heard[m_Room.shown_tune] && !m_Room.warned) {
        Sound_StopMusic();
        m_Room.warned = true;
        return;
    }
    Sound_PlayMusic(m_Room.tunes[g_Menu->cursor.selection].path);
    // Marks the first tune, not the one that plays, as the original does.
    Progress_MarkBgmHeard(0);
    m_Room.warned = false;
}

static void M_Leave(void)
{
    Menu_Pop();
    for (int32_t tune = 0; tune < m_Room.tune_count; tune++) {
        Anm_Interrupt(m_Room.rows[tune], 1);
        m_Room.rows[tune] = 0;
    }
    for (int32_t row = 0; row < MUSIC_ROOM_COMMENT_ROWS; row++) {
        Anm_Interrupt(m_Room.comment[row], 1);
    }
    Sound_PlayEffect(M_SE_CANCEL);
    Menu_SetPhase(M_PHASE_LEAVE);
}

static void M_Browse(void)
{
    M_ShowCommentRow();
    if (Menu_MoveCursor()) {
        Sound_PlayEffect(M_SE_MOVE);
        M_Scroll();
        m_Room.warned = false;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_Choose();
    } else if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

// Returns to the title menu with the title music.
static void M_Close(void)
{
    Menu_Release(M_BACKDROP_SCRIPT);
    Menu_Interrupt(M_LEFT_SCRIPT, M_ARROWS_RETURN);
    Menu_Interrupt(M_RIGHT_SCRIPT, M_ARROWS_RETURN);
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Room.ascii_frame, 1);
    m_Room.ascii_frame = 0;
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Sound_PlayMusic(M_TITLE_MUSIC);
    Progress_MarkBgmHeard(0);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Room, 0, sizeof(m_Room));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Menu->screen != MENU_SCREEN_MUSIC_ROOM) {
        return CHAIN_CONTINUE;
    }
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_LOAD:
        if (g_Menu->timer.current == 1 && !M_Open()) {
            M_Leave();
            break;
        }
        if (g_Menu->timer.current < M_LOAD_CALCS) {
            M_AddRows();
        } else {
            Menu_SetPhase(M_PHASE_DELAY);
        }
        break;
    case M_PHASE_DELAY:
        M_ShowCommentRow();
        if (g_Menu->timer.current > M_DELAY_CALCS) {
            Menu_SetPhase(M_PHASE_BROWSE);
        }
        break;
    case M_PHASE_BROWSE:
        M_Browse();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            M_Close();
        }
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
