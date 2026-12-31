#include "th11/scenes/music_room.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/engine_config.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"
#include "th11/strings.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"

#include <string.h>

#define M_CALC_PRIORITY 6
#define M_LAYER 22
#define M_TEXT_SLOT 0
#define M_MUSIC_SLOT 0

#define M_COMMENT_FILE "musiccmt.txt"
#define M_TITLE_MUSIC "bgm/th11_00.wav"

#define M_FRAME_SCRIPT 93
#define M_BACKDROP_SCRIPT 101
#define M_FIRST_ROW_SCRIPT 171
#define M_ASCII_FRAME_SCRIPT 18
#define M_FIRST_COMMENT_SCRIPT 41

#define M_END 1
#define M_SHOWN 2
#define M_DIMMED 3

#define M_INITIAL_CHOICES 6
#define M_LIST_ROWS 10
#define M_ROWS_PER_CALC 2
// Calc 0 would place rows before the first track.
#define M_FIRST_ROW_CALC 1
#define M_METADATA_CALC 1
#define M_LOAD_CALCS 10
#define M_DELAY_CALCS 4
#define M_LEAVE_CALCS 10
#define M_EASE_CALCS 4
#define M_COMMENT_INTERVAL 2

#define M_TUNE_COUNT 20
#define M_COMMENT_ROWS 8
#define M_PATH_BYTES 64
#define M_ROW_BYTES 66
#define M_UTF8_BYTES (M_ROW_BYTES * 3)

typedef enum {
    M_PHASE_LOAD,
    M_PHASE_DELAY,
    M_PHASE_BROWSE,
    M_PHASE_LEAVE,
} M_PHASE;

typedef struct {
    char path[M_PATH_BYTES];
    char title[M_UTF8_BYTES];
    char comments[M_COMMENT_ROWS][M_UTF8_BYTES];
} M_TUNE;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t position;
} M_TEXT;

typedef struct {
    int32_t count;
    int32_t top;
    int32_t comment_track;
    int32_t comment_row;
    bool warned;
    ANM_ID footer;
    ANM_ID rows[M_TUNE_COUNT];
    ANM_ID comments[M_COMMENT_ROWS];
} M_ROOM;

static M_TUNE *m_Tunes;
static int32_t m_TuneCount;
static bool m_Available;
static M_ROOM m_Room;
// The string id of each row of the spoiler warning, or -1 for a blank row.
static const int32_t m_WarningRows[M_COMMENT_ROWS] = {
    -1,
    STRING_MUSIC_ROOM_UNHEARD_1,
    -1,
    STRING_MUSIC_ROOM_UNHEARD_2,
    STRING_MUSIC_ROOM_UNHEARD_3,
    -1,
    STRING_MUSIC_ROOM_UNHEARD_4,
    STRING_MUSIC_ROOM_UNHEARD_5,
};

// The text of each blank row of the warning; the original's are not all alike.
static const char *const m_WarningBlanks[M_COMMENT_ROWS] = {
    [0] = "　",
    [2] = " ",
    [5] = "　",
};

static bool M_IsBreak(const uint8_t byte)
{
    return byte == '\r' || byte == '\n';
}

static RESULT M_Line(M_TEXT *const text, char *const out, const size_t capacity)
{
    const size_t start = text->position;
    while (text->position < text->size
           && !M_IsBreak(text->data[text->position])) {
        text->position++;
    }
    if (text->position == text->size) {
        // Drops a last line without a newline and keeps out as it was.
        return OK;
    }
    const size_t length = text->position - start;
    FAIL_IF(length >= capacity, "music room line is too long");
    memcpy(out, text->data + start, length);
    out[length] = 0;
    while (text->position < text->size
           && M_IsBreak(text->data[text->position])) {
        text->position++;
    }
    return OK;
}

static RESULT M_DecodeLine(M_TEXT *const text, char *const out)
{
    char bytes[M_ROW_BYTES] = {};
    MUST(M_Line(text, bytes, sizeof(bytes)));
    char *utf8 = nullptr;
    MUST(Cp932_Decode(bytes, strlen(bytes), &utf8));
    strcpy(out, utf8);
    Mem_Free(utf8);
    return OK;
}

static RESULT M_Read(READER *const reader)
{
    const size_t size = Reader_Remaining(reader);
    const uint8_t *const data = Reader_Borrow(reader, size);
    MUST(Reader_Result(reader));
    M_TEXT text = { data, size, 0 };
    m_Tunes = Mem_AllocArrZ(M_TUNE_COUNT, sizeof(*m_Tunes));
    while (text.position < text.size) {
        if (text.data[text.position] != '@' || m_TuneCount >= M_TUNE_COUNT) {
            while (text.position < text.size
                   && !M_IsBreak(text.data[text.position])) {
                text.position++;
            }
            while (text.position < text.size
                   && M_IsBreak(text.data[text.position])) {
                text.position++;
            }
            continue;
        }
        text.position++;
        M_TUNE *const tune = &m_Tunes[m_TuneCount];
        MUST(M_Line(&text, tune->path, sizeof(tune->path)));
        MUST(M_DecodeLine(&text, tune->title));
        for (int32_t row = 0; row < M_COMMENT_ROWS; row++) {
            MUST(M_DecodeLine(&text, tune->comments[row]));
        }
        m_TuneCount++;
    }
    FAIL_IF(m_TuneCount == 0, "music room has no tracks");
    return OK;
}

static bool M_Heard(const int32_t track)
{
    return g_Progress->settings.bgm_heard[track];
}

static void M_Text(
    ANM_VM *const vm, const uint32_t color, const char *const text)
{
    Result_Log(
        Anm_RenderText(
            vm, ANM_TEXT_LEFT, 0, color, 0, ANM_TEXT_GOTHIC, 0, text),
        LOG_LEVEL_WARNING);
}

static void M_Place(
    const int32_t track, ANM_ID *const id, const VEC3 position,
    const bool scroll)
{
    ANM_VM *const vm = Anm_Find(*id);
    if (vm == nullptr) {
        *id = 0;
        return;
    }
    vm->shown = track >= m_Room.top && track < m_Room.top + M_LIST_ROWS;
    VEC3 goal = position;
    const bool selected =
        track == g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    if (selected) {
        goal.x = (float)(goal.x - 4.0);
    }
    const float delta = vm->pos.y - goal.y;
    const double distance = delta < 0.0f ? -(double)delta : (double)delta;
    if (scroll && distance >= 40.0) {
        vm->pos = goal;
        Anm_RenewPresentation(vm);
    } else {
        Anm_EasePos(vm, M_EASE_CALCS, ANM_EASE_LINEAR, goal);
    }
    vm->pending_interrupt = selected ? M_SHOWN : M_DIMMED;
}

static void M_AddRows(void)
{
    const int32_t frame = g_Menu->timer.current;
    if (frame < M_FIRST_ROW_CALC) {
        return;
    }
    VEC3 position = {
        64.0f,
        (float)((96.0 - m_Room.top * 20.0) + (frame * 40 - 40)),
        0.0f,
    };
    for (int32_t track = frame * M_ROWS_PER_CALC - M_ROWS_PER_CALC;
         track < frame * M_ROWS_PER_CALC; track++) {
        if (track >= m_Room.count) {
            break;
        }
        ANM_ID *const id = &m_Room.rows[track];
        *id = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, MENU_ANM_SLOT, M_FIRST_ROW_SCRIPT + track,
            M_LAYER);
        ANM_VM *const vm = Anm_Find(*id);
        if (vm != nullptr) {
            if (M_Heard(track)) {
                const char *const translated =
                    g_EngineConfig->text.music_titles[track];
                const char *const title =
                    translated != nullptr ? translated : m_Tunes[track].title;
                M_Text(vm, 0xffffff, title);
            } else {
                Result_Log(
                    Anm_RenderTextFmt(
                        vm, ANM_TEXT_LEFT, 0, 0xffffff, 0, ANM_TEXT_GOTHIC, 0,
                        g_Strings[STRING_MUSIC_ROOM_LOCKED], track + 1),
                    LOG_LEVEL_WARNING);
            }
        }
        M_Place(track, id, position, false);
        position.y = (float)(position.y + 20.0);
    }
}

static void M_ShowComment(void)
{
    const int32_t row = m_Room.comment_row;
    if (g_Menu->timer.current % M_COMMENT_INTERVAL != 0
        || row >= M_COMMENT_ROWS) {
        return;
    }
    ANM_VM *const vm = Anm_Find(m_Room.comments[row]);
    if (vm == nullptr) {
        m_Room.comments[row] = 0;
    } else {
        const bool warning = !M_Heard(m_Room.comment_track) && m_Room.warned;
        const int32_t id = m_WarningRows[row];
        const char *const notice =
            id < 0 ? m_WarningBlanks[row] : g_Strings[id];
        const int32_t tune = m_Room.comment_track;
        const char *const translated =
            g_EngineConfig->text.music_comments[tune][row];
        const char *const comment =
            translated != nullptr ? translated : m_Tunes[tune].comments[row];
        M_Text(vm, warning ? 0x8080ff : 0xffffff, warning ? notice : comment);
        vm->pending_interrupt = M_SHOWN;
    }
    m_Room.comment_row++;
}

static void M_Leave(void)
{
    Menu_Pop(MENU_CURSOR_PRIMARY);
    for (int32_t track = 0; track < m_Room.count; track++) {
        Anm_Interrupt(m_Room.rows[track], M_END);
        m_Room.rows[track] = 0;
    }
    for (int32_t row = 0; row < M_COMMENT_ROWS; row++) {
        Anm_Interrupt(m_Room.comments[row], M_END);
    }
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    Menu_SetPhase(M_PHASE_LEAVE);
}

static bool M_Open(void)
{
    Menu_SetCount(MENU_CURSOR_PRIMARY, M_INITIAL_CHOICES);
    Menu_Select(MENU_CURSOR_PRIMARY, 0);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Room.footer = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    if (!m_Available) {
        return false;
    }
    m_Room.count = m_TuneCount;
    Menu_SetCount(MENU_CURSOR_PRIMARY, m_Room.count);
    Menu_Select(MENU_CURSOR_PRIMARY, 0);
    m_Room.top = 0;
    for (int32_t row = 0; row < M_COMMENT_ROWS; row++) {
        m_Room.comments[row] = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, M_TEXT_SLOT, M_FIRST_COMMENT_SCRIPT + row,
            M_LAYER);
    }
    m_Room.comment_row = 0;
    m_Room.comment_track = 0;
    m_Room.warned = false;
    return true;
}

static void M_Browse(void)
{
    M_ShowComment();
    const int32_t previous = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
    }
    const int32_t selected = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    if (selected != previous) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        if (selected < m_Room.top) {
            m_Room.top = selected;
        } else if (selected >= m_Room.top + M_LIST_ROWS) {
            m_Room.top = selected - (M_LIST_ROWS - 1);
        }
        VEC3 position = { 64.0f, (float)(96.0 - m_Room.top * 20.0), 0.0f };
        for (int32_t track = 0; track < m_Room.count; track++) {
            M_Place(track, &m_Room.rows[track], position, true);
            position.y = (float)(position.y + 20.0);
        }
        if (m_Room.comment_row >= M_COMMENT_ROWS) {
            m_Room.warned = false;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        for (int32_t row = 0; row < M_COMMENT_ROWS; row++) {
            Anm_Interrupt(m_Room.comments[row], M_DIMMED);
        }
        m_Room.comment_track = selected;
        m_Room.comment_row = 0;
        // Restarts the comment stagger.
        Menu_SetTimer(0);
        if (!M_Heard(selected) && !m_Room.warned) {
            Sound_StopMusic();
            m_Room.warned = true;
            return;
        }
        Sound_PrepareMusic(M_MUSIC_SLOT, m_Tunes[selected].path);
        if (g_Settings->preload_music) {
            Sound_StopMusic();
        }
        Sound_PlayPreparedMusic(M_MUSIC_SLOT);
        Progress_MarkBgmHeard(0);
        m_Room.warned = false;
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    Title_UpdateTimers();
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_LOAD:
        if (g_Menu->timer.current == M_METADATA_CALC && !M_Open()) {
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
        M_ShowComment();
        if (g_Menu->timer.current > M_DELAY_CALCS) {
            Menu_SetPhase(M_PHASE_BROWSE);
        }
        break;
    case M_PHASE_BROWSE:
        M_Browse();
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            Menu_Release(M_BACKDROP_SCRIPT);
            Menu_Release(M_FRAME_SCRIPT);
            Anm_Interrupt(m_Room.footer, M_END);
            m_Room.footer = 0;
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Sound_PrepareMusic(M_MUSIC_SLOT, M_TITLE_MUSIC);
            Sound_PlayPreparedMusic(M_MUSIC_SLOT);
            Progress_MarkBgmHeard(0);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Scene_Notify(SCENE_EVENT_DONE);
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

RESULT MusicRoom_Load(void)
{
    MusicRoom_Free();
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), M_COMMENT_FILE, VFS_IN_MEMORY, &reader));
    const RESULT result = M_Read(&reader);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        MusicRoom_Free();
        return result;
    }
    m_Available = true;
    return OK;
}

void MusicRoom_Free(void)
{
    Mem_Free(m_Tunes);
    m_Tunes = nullptr;
    m_TuneCount = 0;
    m_Available = false;
}

void MusicRoom_Reset(void)
{
    memset(&m_Room, 0, sizeof(m_Room));
}
