#include "th07/screens/music_room.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/buttons.h"
#include "th07/scene.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/vfs.h"
#include "shell/game.h"
#include "stg/chain.h"
#include "stg/translation.h"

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

#define M_ANM_SLOT 0x2e
#define M_CALC_PRIORITY 3
#define M_DRAW_PRIORITY 0
#define M_LIST_ROWS 10
#define M_FIRST_SPRITE 0x900
#define M_FIRST_TITLE_SPRITE 0x901
#define M_FIRST_COMMENT_SPRITE 0x707
#define M_TITLE_PARTS 0x100
#define M_COMMENT_PARTS 0x200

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
    ANM_VM background;
    ANM_VM titles[MUSIC_ROOM_TUNE_COUNT];
    ANM_VM comment[MUSIC_ROOM_COMMENT_ROWS];
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_SCREEN;

static M_SCREEN m_Screen;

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

// Sends interrupt 1 to the title under the cursor and 2 to the others.
static void M_HighlightCursor(M_SCREEN *const screen)
{
    for (int32_t i = 0; i < MUSIC_ROOM_TUNE_COUNT; i++) {
        screen->titles[i].pending_interrupt =
            i == screen->cursor ? M_SELECTED_INTERRUPT : M_UNSELECTED_INTERRUPT;
    }
}

// Shows the comment of the tune that plays, one sprite to a row.
static void M_ShowComment(M_SCREEN *const screen)
{
    const MUSIC_ROOM_TUNE *const tune = &screen->tunes[screen->playing];
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        ANM_VM *const vm = &screen->comment[i];
        // base_tsa numbers translations after the empty first source row.
        const int32_t translated_index = i - (Translation_HasBaseTsa() ? 1 : 0);
        const char *const translated =
            Translation_GetMusicComment(screen->playing, translated_index);
        const char *const row =
            translated != nullptr ? translated : tune->comment[i];
        if (row[0] != '\0') {
            vm->visible = true;
            Result_Log(
                Anm_RenderText(vm, 0xffe0c0, 0x300000, "%s", row),
                LOG_LEVEL_WARNING);
        } else {
            vm->visible = false;
        }
        vm->pending_interrupt = M_SELECTED_INTERRUPT;
    }
}

// Returns whether the screen leaves.
static bool M_UpdateList(M_SCREEN *const screen)
{
    if (Buttons_Pressed(BUTTONS_MASK_up)) {
        screen->cursor--;
        if (screen->cursor < 0) {
            screen->cursor = screen->tune_count - 1;
            screen->list_top = screen->tune_count - M_LIST_ROWS;
            if (screen->list_top < 0) {
                screen->list_top = 0;
            }
        } else if (screen->list_top > screen->cursor) {
            screen->list_top = screen->cursor;
        }
        M_HighlightCursor(screen);
    }
    if (Buttons_Pressed(BUTTONS_MASK_down)) {
        screen->cursor++;
        if (screen->cursor >= screen->tune_count) {
            screen->cursor = 0;
            screen->list_top = 0;
        } else if (screen->list_top <= screen->cursor - M_LIST_ROWS) {
            screen->list_top = screen->cursor - (M_LIST_ROWS - 1);
        }
        M_HighlightCursor(screen);
    }
    if (Buttons_Pressed(BUTTONS_MASK_ok) && screen->tune_count != 0) {
        screen->playing = screen->cursor;
        Sound_PlayMusic(screen->tunes[screen->playing].path);
        M_ShowComment(screen);
    }
    if (Buttons_Pressed(BUTTONS_MASK_cancel)) {
        Scene_Request(SCENE_TITLE);
        return true;
    }
    return false;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    M_SCREEN *const screen = arg;
    const M_STATE old_state = screen->state;
    switch (screen->state) {
    case M_STATE_INTRO:
        if (screen->state_frames == 0) {
            M_HighlightCursor(screen);
            for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
                screen->comment[i].pending_interrupt = M_SELECTED_INTERRUPT;
            }
        }
        if (screen->state_frames >= 8) {
            screen->state = M_STATE_LIST;
        }
        break;
    case M_STATE_LIST:
        if (M_UpdateList(screen)) {
            return CHAIN_REMOVE;
        }
        break;
    }
    if (old_state != screen->state) {
        screen->state_frames = 0;
    } else {
        screen->state_frames++;
    }
    Anm_Step(&screen->background);
    for (int32_t i = 0; i < MUSIC_ROOM_TUNE_COUNT; i++) {
        Anm_Step(&screen->titles[i]);
    }
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        Anm_Step(&screen->comment[i]);
    }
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

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_SCREEN *const screen = arg;
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    M_DrawSprite(&screen->background, 0);
    for (int32_t i = screen->list_top; i < screen->list_top + M_LIST_ROWS;
         i++) {
        if (i >= screen->tune_count) {
            break;
        }
        ANM_VM *const title = &screen->titles[i];
        Ascii_SetColor(title->color);
        title->pos = (VEC3) {
            93.0f,
            104.0f + (float)((i + 1 - screen->list_top) * 18) - 20.0f,
            0.0f,
        };
        M_DrawSprite(title, M_TITLE_PARTS + (uint32_t)i);
        VEC3 pos = title->pos;
        pos.x -= 60.0f;
        if (screen->cursor == i) {
            Ascii_AddString(pos, "\x7f");
        }
        pos.x += 15.0f;
        Ascii_AddFormat(pos, "%2d.", i + 1);
    }
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        M_DrawSprite(&screen->comment[i], M_COMMENT_PARTS + (uint32_t)i);
    }
    Ascii_SetColor(COLOR_WHITE);
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    M_SCREEN *const screen = arg;
    MUST(Anm_LoadSurface(0, "data/result/music.jpg"));
    MUST(Anm_Load(M_ANM_SLOT, "data/music00.anm", M_FIRST_SPRITE));
    Anm_ClearVm(&screen->background);
    Anm_StartScript(&screen->background, M_FIRST_SPRITE);
    screen->state_frames = 0;
    READER reader;
    MUST(Vfs_Open(
        Shell_GetFiles(), "data/musiccmt.txt", VFS_IN_MEMORY, &reader));
    screen->tunes =
        Mem_AllocArrZ(MUSIC_ROOM_TUNE_COUNT, sizeof(MUSIC_ROOM_TUNE));
    const RESULT result =
        MusicRoom_ReadComments(&reader, screen->tunes, &screen->tune_count);
    Reader_Close(&reader);
    MUST(result, "data/musiccmt.txt");
    for (int32_t i = 0; i < screen->tune_count; i++) {
        ANM_VM *const title = &screen->titles[i];
        Anm_ClearVm(title);
        Anm_StartScript(title, M_FIRST_TITLE_SPRITE + i);
        Result_Log(
            Anm_RenderText(
                title, 0xc0e0ff, 0x302080, "%s",
                Translation_GetMusicTitle(i, screen->tunes[i].title)),
            LOG_LEVEL_WARNING);
        title->pos =
            (VEC3) { 93.0f, 104.0f + (float)((i + 1) * 18) - 20.0f, 0.0f };
        title->anchor = 3;
    }
    for (int32_t i = 0; i < MUSIC_ROOM_COMMENT_ROWS; i++) {
        Anm_ClearVm(&screen->comment[i]);
        Anm_StartScript(&screen->comment[i], M_FIRST_COMMENT_SPRITE + i);
    }
    M_ShowComment(screen);
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_SCREEN *const screen = arg;
    Mem_Free(screen->tunes);
    screen->tunes = nullptr;
    Anm_FreeSurface(0);
    Anm_Free(M_ANM_SLOT);
    Chain_Remove(&screen->draw);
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

RESULT MusicRoom_Register(void)
{
    M_SCREEN *const screen = &m_Screen;
    memset(screen, 0, sizeof(*screen));
    Chain_InitElem(&screen->calc, M_Update, screen);
    screen->calc.added = M_Added;
    screen->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&screen->calc, M_CALC_PRIORITY));
    Chain_InitElem(&screen->draw, M_Draw, screen);
    return Chain_AddDraw(&screen->draw, M_DRAW_PRIORITY);
}
