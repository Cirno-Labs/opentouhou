#include "th095/scenes/select.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/engine_config.h"
#include "th095/frame_timer.h"
#include "th095/menu.h"
#include "th095/progress.h"
#include "th095/saves.h"
#include "th095/scenes/gameplay.h"
#include "th095/session.h"
#include "th095/sound.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/image.h"
#include "core/vfs.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 1

#define M_TEXT_SLOT 0
#define M_OPEN_CALCS 30
#define M_LEVEL_TURN_CALC 20 // a level turn sets the timer back to here
#define M_TINT_CALCS 60
// The bits of a colour that hold its alpha.
#define M_ALPHA_MASK COLOR_BYTE(0xff, 3)
#define M_LAUNCH_CALCS 40 // the stage's load runs while the select fades
// The interrupt of every title.anm sprite, and of title_v.anm's version
// sprite, that dismisses it as the scene starts.
#define M_DISMISS_FOR_SCENE 1
#define M_FIRST_PAGE_LEVELS 3
#define M_SECOND_PAGE_LEVELS 6
#define M_QUEUE_COUNT 5
#define M_LOADED_COUNT 16
#define M_FACE_COUNT 3
#define M_NO_FACE (-1)
#define M_NO_BEST_SHOT (-1)
#define M_MISSION_SCENE_TOP 32
#define M_MISSION_SCENE_FILE_BASE 100
// The key of the select's own messages.
#define M_MESSAGE_LEVEL ENGINE_CONFIG_MISSION_MESSAGE_LEVEL
#define M_TEXT_LINE_COUNT 3
#define M_TEXT_LINE_BYTES 0x40
#define M_TEXT_GLYPH_SIZE 19
#define M_TEXT_FIRST_CALC 8
#define M_TEXT_LINE_CALCS 4
#define M_BEST_SHOT_TEXTURE_SIZE 256.0f

#define M_COLOR_NOTE 0xdf8f8f
#define M_COLOR_TITLE 0xcfcfff
#define M_COLOR_COMMENT 0xefcfcf
#define M_COLOR_SLOW_RATE COLOR_ARGB(0xff, 0x80, 0xd0, 0xd0)
#define M_COLOR_SHOT_NOTE COLOR_ARGB(0xff, 0xc0, 0xe0, 0xe0)
#define M_SMALL_TEXT_SCALE 0.75f

#define M_BEST_SHOT_TEXTURE ANM_SLOT_TEXTURE(MENU_ANM_SLOT, 1)
#define M_MISSION_TEXTURE ANM_SLOT_TEXTURE(MENU_ANM_SLOT, 2)
#define M_PORTRAIT_TEXTURE ANM_SLOT_TEXTURE(MENU_ANM_SLOT, 3)
#define M_PORTRAIT_LOWER_TEXTURE ANM_SLOT_TEXTURE(MENU_ANM_SLOT, 4)

// Names title.anm's scripts of the select.
typedef enum {
    M_SCRIPT_BEST_SHOT = 18,
    M_SCRIPT_BEST_SHOT_SHADE = 19,
    M_SCRIPT_MISSION = 20,
    M_SCRIPT_PORTRAIT = 21,
    M_SCRIPT_PORTRAIT_LOWER = 22,
    M_SCRIPT_HEADING = 30,
    M_SCRIPT_LEVEL_LABEL = 32,
    M_SCRIPT_EXTRA_LABEL = 33,
    M_SCRIPT_LEVEL_NUMBER = 34,
    M_SCRIPT_PREVIOUS_LEVEL = 35,
    M_SCRIPT_NEXT_LEVEL = 36,
    // Each scene's row is three scripts from here: the caption, the number
    // and the mark of a scene with a score.
    M_SCRIPT_FIRST_ROW = 37,
    M_SCRIPT_BEST_SHOT_CAPTION = 68,
    M_SCRIPT_BACKDROP = 69,
    M_SCRIPT_CONTROLS = 70,
    M_SCRIPT_SCORE_CAPTION = 72,
    M_SCRIPT_DETAIL_LEVEL = 73,
    M_SCRIPT_DETAIL_DASH = 74,
    M_SCRIPT_DETAIL_SCENE = 75,
    // The month, day, hour and minute of the best shot and its score, a
    // digit or sign each.
    M_SCRIPT_FIRST_DATE = 76,
    M_SCRIPT_FIRST_SCORE = 86,
    M_SCRIPT_ATTEMPTS_CAPTION = 92,
    M_SCRIPT_ATTEMPTS_UNIT = 93,
    M_SCRIPT_FIRST_ATTEMPT = 94, // the 100000s digit, down to the 1s
    M_SCRIPT_COMMENT = 130,
} M_SCRIPT;

#define M_ROW_SCRIPTS 3
#define M_ROW_COUNT 9
#define M_DATE_SCRIPTS 10 // with the score's 6 digits, the record strip
#define M_STRIP_SCRIPTS 16
#define M_ATTEMPT_DIGITS 6

// Names title.anm's sprites of the select.
typedef enum {
    M_SPRITE_LEVEL_ONE = 55,
    M_SPRITE_ORANGE_ZERO = 39,
    M_SPRITE_ORANGE_ONE = 40,
    M_SPRITE_ORANGE_DASH = 52,
    M_SPRITE_GREEN_ZERO = 75,
} M_SPRITE;

// Interrupts of the heading, the level labels and arrows, the backdrop
// and the controls.
typedef enum {
    M_HEADING_DISMISS = 1,
} M_HEADING_INTERRUPT;

// Interrupts of the scripts of each scene row.
typedef enum {
    M_ROW_DISMISS = 1,
    M_ROW_HIGHLIGHT = 2,
    M_ROW_DIM = 3,
    M_ROW_FLASH = 6,
    M_ROW_SLIDE_OUT_LEFT = 7,
    M_ROW_SLIDE_OUT_RIGHT = 8,
    M_ROW_SLIDE_IN_FROM_LEFT = 9,
    M_ROW_SLIDE_IN_FROM_RIGHT = 10,
} M_ROW_INTERRUPT;

// Interrupts of the best shot and its shade.
typedef enum {
    M_BEST_SHOT_DISMISS = 1,
    M_BEST_SHOT_REVEAL = 2,
    M_BEST_SHOT_WAIT = 3,
    M_BEST_SHOT_RESET_TINT = 5,
    M_BEST_SHOT_SLIDE_OUT_LEFT = 7,
    M_BEST_SHOT_SLIDE_OUT_RIGHT = 8,
    M_BEST_SHOT_SLIDE_IN_FROM_LEFT = 9,
    M_BEST_SHOT_SLIDE_IN_FROM_RIGHT = 10,
} M_BEST_SHOT_INTERRUPT;

// Interrupts of the portraits and the mission card, whose textures load.
typedef enum {
    M_ASSET_DISMISS = 1,
    M_ASSET_REVEAL = 4, // the texture loaded
    M_ASSET_HIDE_STALE = 5, // a new texture is asked for
} M_ASSET_INTERRUPT;

// Interrupts of the record panel: the scene's number, dates, scores,
// attempts and captions.
typedef enum {
    M_DETAIL_DISMISS = 1,
    M_DETAIL_REVEAL = 2,
} M_DETAIL_INTERRUPT;

// Interrupts of the best shot's comment and of text.anm's mission lines.
typedef enum {
    M_COMMENT_DISMISS = 1,
    M_TEXT_FADE_OUT = 1,
} M_TEXT_INTERRUPT;

// The select's own messages in mission.msg, and the portraits beside them.
typedef enum {
    M_MESSAGE_LOCKED,
    M_MESSAGE_UNTRIED,
    M_MESSAGE_BELOW_NORM,
    M_MESSAGE_TRIED,
    M_MESSAGE_COUNT,
} M_MESSAGE;

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_ACTIVE = 1,
} M_PHASE;

// Holds what mission.msg says of a scene or of a message: three lines of
// coded text, the portrait and the score that clears it.
typedef struct {
    bool present;
    int32_t face;
    int32_t norm;
    uint8_t text[M_TEXT_LINE_COUNT][M_TEXT_LINE_BYTES];
} M_MISSION;

// Holds a queue of values, front first.
typedef struct {
    int32_t values[M_LOADED_COUNT];
    int32_t count;
    int32_t capacity;
} M_QUEUE;

// Holds a loaded mission card: its value, as the queue of the card asked
// for it, and the files of the card and of the scene's picture.
typedef struct {
    int32_t value;
    READER card;
    READER scene;
    bool has_scene;
} M_CARD;

// Holds a loaded best shot of a scene, by record.
typedef struct {
    bool loaded;
    BEST_SHOT shot;
} M_SHOT;

typedef struct {
    M_MISSION missions[SCORE_LEVEL_COUNT][SCORE_SCENE_STRIDE];
    M_MISSION messages[M_MESSAGE_COUNT];
    int32_t scenes[SCORE_LEVEL_COUNT]; // each level's scene cursor
    int32_t previous_scene;
    // Holds what the select asks the loader for, and what it loaded.
    M_QUEUE selections; // level << 8 | scene
    M_QUEUE cards; // the card, or -(level + 1) for a locked level
    M_QUEUE card_scenes; // the scene's picture of each card
    M_QUEUE loaded_shots; // the record, or M_NO_BEST_SHOT
    int32_t faces[M_FACE_COUNT];
    int32_t face_count;
    int32_t last_face;
    M_CARD loaded_cards[M_LOADED_COUNT];
    int32_t loaded_card_count;
    READER portrait;
    READER portrait_lower;
    int32_t portrait_count;
    bool loading; // the loader runs until the select leaves
    bool waiting_shot; // a loaded best shot waits for loaded_shots to empty
    int32_t waiting_shot_value;
    bool preview_pending;
    bool show_rates;
    int32_t preview_timer;
    ANM_ID lines[M_TEXT_LINE_COUNT];
    M_SHOT shots[SCORE_SCENE_SLOT_COUNT];
    SELECT_PICK pick;
    // Counts the calcs since the select began; it begins in the title's
    // calc, which it skips.
    int32_t calcs;
} M_SELECT;

static M_SELECT m_Select;

static const uint32_t m_LevelColors[SCORE_LEVEL_COUNT] = {
    0xffffc0c0, 0xffc0d0ff, 0xffbfffff, 0xffffffc0, 0xffffc0c0, 0xffc0ffd0,
    0xffffb0b0, 0xffe0c0ff, 0xffffc0e0, 0xffffb0ff, 0xff808080, 0xff8080ff,
};

#define M_LOCKED_FIRST_COLOR COLOR_WHITE

// Names each scene's mission card, mission%.3d.anm, and the picture of the
// scene on it, mission%.3d.anm from M_MISSION_SCENE_FILE_BASE.
typedef struct {
    int8_t card;
    int8_t scene;
} M_CARD_FILES;

// clang-format off
static const M_CARD_FILES m_CardFiles[SCORE_LEVEL_COUNT][SCORE_SCENE_STRIDE] = {
    { { 1, 3 }, { 2, 3 }, { 1, 5 }, { 2, 4 }, { 1, 5 }, { 2, 5 }, },
    { { 3, 5 }, { 4, 4 }, { 3, 5 }, { 4, 4 }, { 3, 5 }, { 4, 5 }, },
    { { 6, 5 }, { 5, 5 }, { 6, 5 }, { 5, 6 }, { 6, 5 }, { 5, 7 }, { 6, 5 }, { 5, 4 }, },
    { { 7, 4 }, { 9, 6 }, { 8, 5 }, { 7, 6 }, { 9, 5 }, { 7, 6 }, { 9, 6 }, { 8, 6 }, { 7, 5 }, },
    { { 10, 5 }, { 11, 5 }, { 10, 5 }, { 11, 5 }, { 10, 6 }, { 11, 5 }, { 10, 7 }, { 11, 6 }, },
    { { 12, 8 }, { 13, 4 }, { 12, 5 }, { 13, 3 }, { 12, 7 }, { 13, 5 }, { 12, 5 }, { 13, 5 }, },
    { { 14, 9 }, { 15, 3 }, { 14, 5 }, { 15, 7 }, { 14, 6 }, { 15, 7 }, { 14, 5 }, { 15, 7 }, },
    { { 16, 6 }, { 17, 7 }, { 16, 6 }, { 17, 7 }, { 16, 7 }, { 17, 10 }, { 16, 8 }, { 17, 4 }, },
    { { 18, 6 }, { 19, 6 }, { 18, 7 }, { 19, 6 }, { 18, 6 }, { 19, 7 }, { 18, 8 }, { 19, 7 }, },
    { { 20, 8 }, { 21, 6 }, { 20, 6 }, { 21, 10 }, { 20, 7 }, { 21, 6 }, { 20, 6 }, { 21, 9 }, },
    { { 22, 6 }, { 22, 6 }, { 23, 5 }, { 23, 6 }, { 24, 10 }, { 24, 5 }, { 25, 3 }, { 25, 10 }, },
    { { 22, 6 }, { 22, 6 }, { 23, 5 }, { 23, 6 }, { 24, 10 }, { 24, 5 }, { 25, 3 }, { 25, 10 }, },
};
// clang-format on

static int32_t M_Level(void)
{
    return g_Menu->cursor.selection;
}

static int32_t M_Scene(void)
{
    return m_Select.scenes[M_Level()];
}

static const SCORE_RECORD *M_Record(void)
{
    return Progress_GetRecord(M_Level(), M_Scene());
}

static void M_Push(M_QUEUE *const queue, const int32_t value)
{
    if (queue->count < queue->capacity) {
        queue->values[queue->count++] = value;
    }
}

static void M_Pop(M_QUEUE *const queue)
{
    if (queue->count == 0) {
        return;
    }
    queue->count--;
    memmove(
        queue->values, queue->values + 1,
        (size_t)queue->count * sizeof(queue->values[0]));
}

static int32_t M_Front(const M_QUEUE *const queue)
{
    return queue->count > 0 ? queue->values[0] : 0;
}

static void M_SetShown(const int32_t script, const bool shown)
{
    ANM_VM *const vm = Menu_Find(script);
    if (vm != nullptr) {
        vm->shown = shown;
    }
}

static void M_SetSprite(const int32_t script, const int32_t sprite)
{
    ANM_VM *const vm = Menu_Find(script);
    if (vm != nullptr) {
        Anm_SetSprite(vm, sprite);
    }
}

static void M_InterruptRow(const int32_t scene, const int16_t interrupt)
{
    for (int32_t i = 0; i < M_ROW_SCRIPTS; i++) {
        Menu_Interrupt(
            M_SCRIPT_FIRST_ROW + scene * M_ROW_SCRIPTS + i, interrupt);
    }
}

// Reads mission.msg: each scene's text, portrait and norm, and the
// select's own messages.
static void M_LoadMissions(void)
{
    memset(m_Select.missions, 0, sizeof(m_Select.missions));
    memset(m_Select.messages, 0, sizeof(m_Select.messages));
    READER reader;
    if (!Result_Log(
            Vfs_Open(
                Host_GetFiles(), "sprt/mission.msg", VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        return;
    }
    const int32_t count = Reader_ReadI32(&reader);
    for (int32_t i = 0; i < count; i++) {
        Reader_Seek(&reader, 4 + (size_t)i * 4);
        Reader_Seek(&reader, Reader_ReadU32(&reader));
        const int32_t level = Reader_ReadU16(&reader);
        const int32_t scene = Reader_ReadU16(&reader);
        M_MISSION *mission = nullptr;
        if (level < SCORE_LEVEL_COUNT && scene < SCORE_SCENE_STRIDE) {
            mission = &m_Select.missions[level][scene];
        } else if (level >= SCORE_LEVEL_COUNT && scene < M_MESSAGE_COUNT) {
            mission = &m_Select.messages[scene];
        } else {
            continue;
        }
        mission->face = Reader_ReadU8(&reader);
        Reader_Skip(&reader, 3);
        mission->norm = Reader_ReadI32(&reader);
        Reader_ReadBytes(&reader, mission->text, sizeof(mission->text));
        mission->present = true;
    }
    Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING);
    Reader_Close(&reader);
}

// Decodes line of a text whose key is level and scene, to UTF-8 in a
// buffer that the next call reuses.
static const char *M_Decode(
    const M_MISSION *const mission, const int32_t line, const int32_t level,
    const int32_t scene)
{
    static char text[M_TEXT_LINE_BYTES * 3 + 1];
    char bytes[M_TEXT_LINE_BYTES];
    uint8_t key = (uint8_t)(scene * 11 + level * 7 + 58);
    size_t length = 0;
    for (int32_t i = 0; i < M_TEXT_LINE_BYTES; i++) {
        bytes[i] = (char)(uint8_t)(mission->text[line][i] + key);
        key = (uint8_t)(key + (line + 1) * 23 + i);
        if (bytes[i] == '\0' && length == 0) {
            length = (size_t)i + 1;
        }
    }
    length = length == 0 ? M_TEXT_LINE_BYTES : length - 1;
    char *utf8;
    text[0] = '\0';
    if (Result_Ignore(Cp932_DecodeText(bytes, length, &utf8))) {
        snprintf(text, sizeof(text), "%s", utf8);
        Mem_Free(utf8);
    }
    return text;
}

// Returns which message the scene under the cursor shows in place of its
// title, or M_MESSAGE_COUNT for its title.
static M_MESSAGE M_GetMessage(void)
{
    const SCORE_RECORD *const record = M_Record();
    if (!Progress_IsLevelOpen(M_Level())) {
        return M_MESSAGE_LOCKED;
    }
    if (record->high_score == 0) {
        const bool untried = record->best_shot_time == 0;
        return untried ? M_MESSAGE_UNTRIED : M_MESSAGE_TRIED;
    }
    if (record->high_score < m_Select.missions[M_Level()][M_Scene()].norm) {
        return M_MESSAGE_BELOW_NORM;
    }
    return M_MESSAGE_COUNT;
}

// Reads the best shot of record into the select's copy, or forgets the
// scene's best shot when its file is gone. Returns whether one loaded.
static bool M_LoadBestShot(const int32_t level, const int32_t scene)
{
    const int32_t index = level * SCORE_SCENE_STRIDE + scene;
    const SCORE_RECORD *const record = Progress_GetRecord(level, scene);
    if (record->best_shot_time == 0) {
        return false;
    }
    M_SHOT *const shot = &m_Select.shots[index];
    if (shot->loaded) {
        Saves_FreeBestShot(&shot->shot);
        shot->loaded = false;
    }
    if (!Result_Ignore(Saves_GetBestShot(level, scene, &shot->shot))) {
        Progress_DropBestShot(level, scene);
        return false;
    }
    if (Saves_ChecksumBestShot(&shot->shot) != record->best_shot_checksum) {
        LOG_WARNING("the best shot of %d-%d fails its check", level, scene);
        Saves_FreeBestShot(&shot->shot);
        return false;
    }
    shot->loaded = true;
    return true;
}

// Opens a file of the game for the loader. Returns whether it opened.
static bool M_Open(const char *const path, READER *const out)
{
    return Result_Log(
        Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, out), LOG_LEVEL_WARNING);
}

static void M_LoadFace(void)
{
    char path[16];
    const int32_t face = m_Select.faces[0];
    snprintf(path, sizeof(path), "fc%.2d.anm", face);
    if (m_Select.portrait_count == 0 && M_Open(path, &m_Select.portrait)) {
        snprintf(path, sizeof(path), "fc%.2db.anm", face);
        m_Select.portrait_count =
            M_Open(path, &m_Select.portrait_lower) ? 1 : 0;
        if (m_Select.portrait_count == 0) {
            Reader_Close(&m_Select.portrait);
        }
    }
    memmove(m_Select.faces, m_Select.faces + 1, 2 * sizeof(m_Select.faces[0]));
    m_Select.faces[M_FACE_COUNT - 1] = 0;
    m_Select.face_count--;
}

static void M_LoadCard(void)
{
    const int32_t value = M_Front(&m_Select.cards);
    char path[24];
    if (value >= 0) {
        snprintf(path, sizeof(path), "mission%.3d.anm", value);
    } else {
        snprintf(path, sizeof(path), "mission_%.2d.anm", -value);
    }
    M_CARD card = { .value = value };
    if (m_Select.loaded_card_count < M_LOADED_COUNT
        && M_Open(path, &card.card)) {
        if (value >= 0) {
            snprintf(
                path, sizeof(path), "mission%.3d.anm",
                M_Front(&m_Select.card_scenes) + M_MISSION_SCENE_FILE_BASE);
            card.has_scene = M_Open(path, &card.scene);
        }
        m_Select.loaded_cards[m_Select.loaded_card_count++] = card;
    }
    M_Pop(&m_Select.cards);
    M_Pop(&m_Select.card_scenes);
}

// Runs the loader on what the last calc asked for, until nothing is left
// or until a loaded best shot waits for the select to take the one before.
static void M_RunLoader(void)
{
    while (m_Select.loading) {
        if (m_Select.waiting_shot) {
            if (m_Select.loaded_shots.count != 0) {
                return;
            }
            M_Push(&m_Select.loaded_shots, m_Select.waiting_shot_value);
            M_Pop(&m_Select.selections);
            m_Select.waiting_shot = false;
            continue;
        }
        if (m_Select.face_count > 0) {
            M_LoadFace();
        } else if (m_Select.selections.count != 0) {
            const int32_t value = M_Front(&m_Select.selections);
            const int32_t level = value >> 8;
            const int32_t scene = value & 0xff;
            const bool loaded = M_LoadBestShot(level, scene);
            const int32_t index = level * SCORE_SCENE_STRIDE + scene;
            m_Select.waiting_shot_value = loaded ? index : M_NO_BEST_SHOT;
            m_Select.waiting_shot = true;
        } else if (m_Select.cards.count != 0) {
            M_LoadCard();
        } else {
            return;
        }
    }
}

static void M_CloseCard(M_CARD *const card)
{
    Reader_Close(&card->card);
    if (card->has_scene) {
        Reader_Close(&card->scene);
    }
}

// Puts a loaded best shot's pixels into its texture. A scene without one
// leaves the texture as it is, which the shade still shows.
static void M_PutBestShot(const int32_t index)
{
    const BEST_SHOT *const best = &m_Select.shots[index].shot;
    IMAGE image = Image_Create(best->width, best->height, &g_HeapAllocator);
    const int32_t count = best->width * best->height;
    for (int32_t i = 0; i < count; i++) {
        uint8_t *const out = image.pixels + i * 4;
        if (best->bytes_per_pixel == 3) {
            const uint8_t *const in = best->pixels + i * 3;
            out[0] = in[2];
            out[1] = in[1];
            out[2] = in[0];
            out[3] = 0xff;
            continue;
        }
        const uint8_t *const in = best->pixels + i * 2;
        out[0] = (uint8_t)((in[1] & 0x0f) * 0x11);
        out[1] = (uint8_t)((in[0] >> 4) * 0x11);
        out[2] = (uint8_t)((in[0] & 0x0f) * 0x11);
        out[3] = 0xff;
    }
    const GFX_RECT rectangle = { 0, 0, best->width, best->height };
    Result_Log(
        Anm_UpdateTexture(M_BEST_SHOT_TEXTURE, rectangle, &image),
        LOG_LEVEL_WARNING);
    Image_Free(&image);
}

// Shows the comment of a loaded best shot, a CP932 text, under it, or
// the translated name of the card of the scene under the cursor.
static void M_ShowComment(const int32_t index)
{
    Menu_Interrupt(M_SCRIPT_COMMENT, M_COMMENT_DISMISS);
    Menu_Spawn(M_SCRIPT_COMMENT);
    ANM_VM *const vm = Menu_Find(M_SCRIPT_COMMENT);
    if (vm == nullptr) {
        return;
    }
    const char *const comment =
        (const char *)m_Select.shots[index].shot.comment;
    const char *const end = memchr(comment, '\0', PHOTO_COMMENT_BYTES);
    const size_t length =
        end == nullptr ? PHOTO_COMMENT_BYTES : (size_t)(end - comment);
    char *utf8;
    if (!Result_Log(
            Cp932_DecodeText(comment, length, &utf8), LOG_LEVEL_WARNING)) {
        return;
    }
    const int32_t card = M_Level() * SCORE_SCENE_STRIDE + M_Scene();
    const char *const text = EngineConfig_GetSpellName(card, card, utf8);
    Result_Log(
        Anm_RenderTextFmt(vm, ANM_TEXT_CENTER, M_COLOR_COMMENT, text),
        LOG_LEVEL_WARNING);
    Mem_Free(utf8);
}

static void M_ShowDigit(
    const int32_t script, const int32_t sprite, const bool shown)
{
    M_SetSprite(script, sprite);
    M_SetShown(script, shown);
}

// Shows the record of the scene under the cursor: the time and score of
// its best shot, and its photos.
static void M_ShowRecord(void)
{
    const SCORE_RECORD *const record = M_Record();
    int32_t digits[M_STRIP_SCRIPTS];
    if (record->best_shot_time == 0) {
        for (int32_t i = 0; i < M_STRIP_SCRIPTS; i++) {
            digits[i] = M_SPRITE_ORANGE_DASH;
        }
        // The slash and the colon stay.
        digits[2] = -1;
        digits[7] = -1;
    } else {
        const time_t stamp = record->best_shot_time;
        const struct tm *const local = localtime(&stamp);
        const int32_t month = local->tm_mon + 1;
        const int32_t values[] = {
            month / 10,
            month % 10,
            -1,
            local->tm_mday / 10,
            local->tm_mday % 10,
            local->tm_hour / 10,
            local->tm_hour % 10,
            -1,
            local->tm_min / 10,
            local->tm_min % 10,
        };
        for (int32_t i = 0; i < M_DATE_SCRIPTS; i++) {
            digits[i] = values[i] < 0 ? -1 : values[i] + M_SPRITE_ORANGE_ZERO;
        }
        int32_t score = record->best_shot.score;
        for (int32_t i = M_STRIP_SCRIPTS - 1; i >= M_DATE_SCRIPTS; i--) {
            digits[i] = score % 10 + M_SPRITE_ORANGE_ZERO;
            score /= 10;
        }
    }
    for (int32_t i = 0; i < M_STRIP_SCRIPTS; i++) {
        if (digits[i] >= 0) {
            M_SetSprite(M_SCRIPT_FIRST_DATE + i, digits[i]);
        }
    }
    const int32_t attempts = (int32_t)record->attempts;
    int32_t power = 100000;
    for (int32_t i = 0; i < M_ATTEMPT_DIGITS; i++, power /= 10) {
        const bool last = i == M_ATTEMPT_DIGITS - 1;
        const int32_t sprite = attempts / power % 10 + M_SPRITE_GREEN_ZERO;
        if (last || attempts / power != 0) {
            M_ShowDigit(M_SCRIPT_FIRST_ATTEMPT + i, sprite, true);
        } else {
            M_SetShown(M_SCRIPT_FIRST_ATTEMPT + i, false);
        }
    }
}

// Shows which level and scene are under the cursor in the record's
// heading.
static void M_ShowDetailNumbers(void)
{
    const int32_t level = M_Level();
    const int32_t extra = level >= SCORE_LEVEL_EXTRA + 1;
    const int32_t shown = level - extra * (SCORE_LEVEL_EXTRA + 1);
    M_SetSprite(M_SCRIPT_DETAIL_LEVEL, shown + M_SPRITE_ORANGE_ONE);
    M_SetSprite(M_SCRIPT_DETAIL_SCENE, M_Scene() + M_SPRITE_ORANGE_ONE);
}

static void M_SpawnLevelNumber(void)
{
    Menu_Spawn(M_SCRIPT_LEVEL_NUMBER);
    const int32_t level = M_Level();
    if (level <= SCORE_LEVEL_EXTRA) {
        Menu_Spawn(M_SCRIPT_LEVEL_LABEL);
        M_SetSprite(M_SCRIPT_LEVEL_NUMBER, level + M_SPRITE_LEVEL_ONE);
    } else {
        Menu_Spawn(M_SCRIPT_EXTRA_LABEL);
        M_SetSprite(
            M_SCRIPT_LEVEL_NUMBER,
            level + M_SPRITE_LEVEL_ONE - (SCORE_LEVEL_EXTRA + 1));
    }
}

static void M_ShowArrows(void)
{
    M_SetShown(M_SCRIPT_PREVIOUS_LEVEL, M_Level() != 0);
    M_SetShown(M_SCRIPT_NEXT_LEVEL, M_Level() != g_Menu->cursor.count - 1);
}

// Starts the rows of the level under the cursor, sliding in from the side
// of direction, or in place for 0.
static void M_SpawnRows(const int32_t direction)
{
    const int32_t level = M_Level();
    const bool open = Progress_IsLevelOpen(level);
    for (int32_t scene = 0; scene < Saves_CountScenes(level); scene++) {
        const int32_t first = M_SCRIPT_FIRST_ROW + scene * M_ROW_SCRIPTS;
        for (int32_t i = 0; i < M_ROW_SCRIPTS; i++) {
            Menu_Spawn(first + i);
        }
        if (direction != 0) {
            const M_ROW_INTERRUPT slide = direction > 0
                ? M_ROW_SLIDE_IN_FROM_RIGHT
                : M_ROW_SLIDE_IN_FROM_LEFT;
            M_InterruptRow(scene, slide);
        }
        const bool scored = Progress_GetRecord(level, scene)->high_score != 0;
        M_SetShown(first + 2, scored);
        if (!open) {
            for (int32_t i = 0; i < M_ROW_SCRIPTS; i++) {
                M_SetShown(first + i, false);
            }
        }
    }
}

static void M_Tint(const uint32_t color)
{
    ANM_VM *const vm = Menu_Find(MENU_SCRIPT_SUBMENU_LEFT);
    if (vm == nullptr) {
        return;
    }
    FrameTimer_Set(&vm->interp_time[ANM_INTERP_COLOR], 0);
    FrameTimer_Set(&vm->interp_end[ANM_INTERP_COLOR], M_TINT_CALCS);
    vm->interp_mode[ANM_INTERP_COLOR] = ANM_EASE_LINEAR;
    // The tint leaves the alpha's own fade alone.
    vm->color_start =
        (vm->color_start & M_ALPHA_MASK) | (vm->color & ~M_ALPHA_MASK);
    vm->color_goal = (vm->color_goal & M_ALPHA_MASK) | (color & ~M_ALPHA_MASK);
}

// Asks the loader for the best shot, the mission card and the portrait of
// the scene under the cursor, and starts its text again.
static void M_AskPreview(void)
{
    const int32_t level = M_Level();
    const int32_t scene = M_Scene();
    M_Push(&m_Select.selections, level << 8 | scene);
    Menu_Interrupt(M_SCRIPT_COMMENT, M_COMMENT_DISMISS);
    const bool open = Progress_IsLevelOpen(level);
    const M_MISSION *const mission = &m_Select.missions[level][scene];
    if (open) {
        M_Push(&m_Select.cards, m_CardFiles[level][scene].card);
        M_Push(&m_Select.card_scenes, m_CardFiles[level][scene].scene);
    } else {
        M_Push(&m_Select.cards, -(level + 1));
        M_Push(&m_Select.card_scenes, 0);
    }
    const M_MESSAGE message = M_GetMessage();
    int32_t face = mission->face;
    if (message != M_MESSAGE_COUNT) {
        face = m_Select.messages[message].face;
    }
    if (face != m_Select.last_face) {
        if (m_Select.face_count > M_FACE_COUNT - 1) {
            m_Select.face_count = M_FACE_COUNT - 1;
        }
        m_Select.faces[m_Select.face_count++] = face;
        m_Select.last_face = face;
        Menu_Interrupt(M_SCRIPT_PORTRAIT, M_ASSET_HIDE_STALE);
        Menu_Interrupt(M_SCRIPT_PORTRAIT_LOWER, M_ASSET_HIDE_STALE);
    }
    m_Select.preview_timer = 0;
}

// Writes line of the text of the scene under the cursor into a new sprite.
static void M_SpawnLine(const int32_t line)
{
    m_Select.lines[line] = Anm_Spawn(M_TEXT_SLOT, 11 + line);
    ANM_VM *const vm = Anm_Find(m_Select.lines[line]);
    if (vm == nullptr) {
        return;
    }
    vm->font_width = M_TEXT_GLYPH_SIZE;
    vm->font_height = M_TEXT_GLYPH_SIZE;
    const M_MESSAGE message = M_GetMessage();
    const char *text = " ";
    uint32_t color = M_COLOR_NOTE;
    if (message != M_MESSAGE_COUNT) {
        text = M_Decode(
            &m_Select.messages[message], line, M_MESSAGE_LEVEL, message);
        text =
            EngineConfig_GetMissionLine(M_MESSAGE_LEVEL, message, line, text);
    } else {
        color = M_COLOR_TITLE;
        const M_MISSION *const mission =
            &m_Select.missions[M_Level()][M_Scene()];
        if (mission->present) {
            text = M_Decode(mission, line, M_Level(), M_Scene());
            text =
                EngineConfig_GetMissionLine(M_Level(), M_Scene(), line, text);
        }
    }
    Result_Log(
        Anm_RenderTextFmt(vm, ANM_TEXT_LEFT, color, text), LOG_LEVEL_WARNING);
}

static void M_UpdateText(void)
{
    const int32_t timer = m_Select.preview_timer;
    if (timer == 0) {
        for (int32_t line = 0; line < M_TEXT_LINE_COUNT; line++) {
            Anm_Interrupt(m_Select.lines[line], M_TEXT_FADE_OUT);
        }
    }
    for (int32_t line = 0; line < M_TEXT_LINE_COUNT; line++) {
        if (timer == M_TEXT_FIRST_CALC + line * M_TEXT_LINE_CALCS) {
            M_SpawnLine(line);
        }
    }
    m_Select.preview_timer++;
}

// One result a calc: the portrait first, then a mission card, then a best
// shot.
static void M_TakeLoaded(void)
{
    if (m_Select.portrait_count != 0) {
        if (m_Select.portrait_count == 1) {
            Result_Log(
                Anm_PasteImage(M_PORTRAIT_TEXTURE, &m_Select.portrait, 0),
                LOG_LEVEL_WARNING);
            Result_Log(
                Anm_PasteImage(
                    M_PORTRAIT_LOWER_TEXTURE, &m_Select.portrait_lower, 0),
                LOG_LEVEL_WARNING);
        }
        Reader_Close(&m_Select.portrait);
        Reader_Close(&m_Select.portrait_lower);
        m_Select.portrait_count = 0;
        Menu_Interrupt(M_SCRIPT_PORTRAIT, M_ASSET_REVEAL);
        Menu_Interrupt(M_SCRIPT_PORTRAIT_LOWER, M_ASSET_REVEAL);
        return;
    }
    if (m_Select.loaded_card_count != 0) {
        M_CARD *const card = &m_Select.loaded_cards[0];
        if (m_Select.loaded_card_count == 1) {
            Result_Log(
                Anm_PasteImage(M_MISSION_TEXTURE, &card->card, 0),
                LOG_LEVEL_WARNING);
            if (card->value >= 0 && card->has_scene) {
                Result_Log(
                    Anm_PasteImage(
                        M_MISSION_TEXTURE, &card->scene, M_MISSION_SCENE_TOP),
                    LOG_LEVEL_WARNING);
            }
        }
        M_CloseCard(card);
        m_Select.loaded_card_count--;
        memmove(
            m_Select.loaded_cards, m_Select.loaded_cards + 1,
            (size_t)m_Select.loaded_card_count * sizeof(*card));
        if (m_Select.loaded_card_count == 0) {
            Menu_Interrupt(M_SCRIPT_MISSION, M_ASSET_REVEAL);
        }
        return;
    }
    if (m_Select.loaded_shots.count == 0) {
        return;
    }
    const int32_t index = M_Front(&m_Select.loaded_shots);
    if (m_Select.loaded_shots.count == 1 && index >= 0) {
        M_PutBestShot(index);
        M_ShowComment(index);
    }
    M_Pop(&m_Select.loaded_shots);
    M_ShowRecord();
}

static void M_ResetQueues(void)
{
    const M_QUEUE asked = { .capacity = M_QUEUE_COUNT };
    const M_QUEUE loaded = { .capacity = M_LOADED_COUNT };
    m_Select.selections = asked;
    m_Select.cards = asked;
    m_Select.card_scenes = asked;
    m_Select.loaded_shots = loaded;
}

static void M_Enter(void)
{
    Anm_ClearTexture(ANM_SLOT_TEXTURE(M_TEXT_SLOT, 0));
    Menu_Push();
    const int32_t last = Progress_GetLastOpenLevel();
    if (last < M_FIRST_PAGE_LEVELS - 1) {
        Menu_SetCount(M_FIRST_PAGE_LEVELS);
    } else if (last < M_SECOND_PAGE_LEVELS - 1) {
        Menu_SetCount(M_SECOND_PAGE_LEVELS);
    } else {
        Menu_SetCount(MIN(SCORE_LEVEL_COUNT, last + 2));
    }
    Menu_SetPhase(M_PHASE_ACTIVE);
    for (int32_t level = 0; level < SCORE_LEVEL_COUNT; level++) {
        m_Select.scenes[level] = 0;
    }
    const SCORE_SETTINGS *const settings = &g_Progress->settings;
    Menu_Select(settings->last_level);
    const int32_t count = Saves_CountScenes(M_Level());
    m_Select.scenes[M_Level()] = CLAMP(settings->last_scene, 0, count - 1);
    Menu_EnterSubmenu(M_SCRIPT_HEADING);
    M_SpawnLevelNumber();
    Menu_Spawn(M_SCRIPT_PREVIOUS_LEVEL);
    Menu_Spawn(M_SCRIPT_NEXT_LEVEL);
    M_ShowArrows();
    Menu_Spawn(M_SCRIPT_BEST_SHOT_CAPTION);
    Menu_Spawn(M_SCRIPT_SCORE_CAPTION);
    Menu_Spawn(M_SCRIPT_PORTRAIT);
    Menu_Spawn(M_SCRIPT_PORTRAIT_LOWER);
    Menu_Spawn(M_SCRIPT_BACKDROP);
    Menu_Spawn(M_SCRIPT_CONTROLS);
    M_SpawnRows(0);
    M_ResetQueues();
    m_Select.loading = true;
    Menu_Spawn(M_SCRIPT_BEST_SHOT_SHADE);
    Menu_Spawn(M_SCRIPT_BEST_SHOT);
    m_Select.preview_pending = true;
    Menu_Spawn(M_SCRIPT_MISSION);
    Menu_Spawn(M_SCRIPT_DETAIL_LEVEL);
    Menu_Spawn(M_SCRIPT_DETAIL_DASH);
    Menu_Spawn(M_SCRIPT_DETAIL_SCENE);
    M_ShowDetailNumbers();
    for (int32_t i = 0; i < M_STRIP_SCRIPTS; i++) {
        Menu_Spawn(M_SCRIPT_FIRST_DATE + i);
    }
    Menu_Spawn(M_SCRIPT_ATTEMPTS_CAPTION);
    Menu_Spawn(M_SCRIPT_ATTEMPTS_UNIT);
    for (int32_t i = 0; i < M_ATTEMPT_DIGITS; i++) {
        Menu_Spawn(M_SCRIPT_FIRST_ATTEMPT + i);
    }
    const bool open = Progress_IsLevelOpen(M_Level());
    M_Tint(open ? m_LevelColors[M_Level()] : M_LOCKED_FIRST_COLOR);
    M_ShowRecord();
}

static void M_ShowRows(void)
{
    for (int32_t scene = 0; scene < Saves_CountScenes(M_Level()); scene++) {
        M_InterruptRow(scene, scene == M_Scene() ? M_ROW_HIGHLIGHT : M_ROW_DIM);
    }
}

static void M_ShowDetailsLayer(const bool shown)
{
    M_SetShown(M_SCRIPT_PORTRAIT, shown);
    M_SetShown(M_SCRIPT_PORTRAIT_LOWER, shown);
    M_SetShown(M_SCRIPT_BACKDROP, shown);
    for (int32_t line = 0; line < M_TEXT_LINE_COUNT; line++) {
        ANM_VM *const vm = Anm_Find(m_Select.lines[line]);
        if (vm != nullptr) {
            vm->shown = shown;
        }
    }
}

static void M_TurnLevel(const int32_t direction)
{
    const int32_t previous = M_Level();
    Menu_MoveCursorBy(direction);
    if (M_Level() == previous) {
        return;
    }
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    Menu_Remove(M_SCRIPT_LEVEL_LABEL);
    Menu_Remove(M_SCRIPT_EXTRA_LABEL);
    Menu_Remove(M_SCRIPT_LEVEL_NUMBER);
    M_SpawnLevelNumber();
    for (int32_t scene = 0; scene < Saves_CountScenes(previous); scene++) {
        M_InterruptRow(
            scene,
            direction <= 0 ? M_ROW_SLIDE_OUT_RIGHT : M_ROW_SLIDE_OUT_LEFT);
    }
    M_SpawnRows(direction);
    const M_BEST_SHOT_INTERRUPT slide_out = direction <= 0
        ? M_BEST_SHOT_SLIDE_OUT_RIGHT
        : M_BEST_SHOT_SLIDE_OUT_LEFT;
    const M_BEST_SHOT_INTERRUPT slide_in = direction > 0
        ? M_BEST_SHOT_SLIDE_IN_FROM_RIGHT
        : M_BEST_SHOT_SLIDE_IN_FROM_LEFT;
    Menu_Interrupt(M_SCRIPT_BEST_SHOT, slide_out);
    Menu_Spawn(M_SCRIPT_BEST_SHOT);
    Menu_Interrupt(M_SCRIPT_BEST_SHOT, M_BEST_SHOT_RESET_TINT);
    Menu_Interrupt(M_SCRIPT_BEST_SHOT, slide_in);
    Menu_Interrupt(M_SCRIPT_MISSION, M_ASSET_HIDE_STALE);
    Menu_SetTimer(M_LEVEL_TURN_CALC);
    M_ShowDetailNumbers();
    Menu_Interrupt(M_SCRIPT_DETAIL_LEVEL, M_DETAIL_REVEAL);
    Menu_Interrupt(M_SCRIPT_DETAIL_DASH, M_DETAIL_REVEAL);
    Menu_Interrupt(M_SCRIPT_DETAIL_SCENE, M_DETAIL_REVEAL);
    M_ShowRecord();
    Progress_SetLastScene(M_Level(), M_Scene());
    M_ShowArrows();
    const bool open = Progress_IsLevelOpen(M_Level());
    const int32_t tint = open ? M_Level() : SCORE_LEVEL_COUNT - 1;
    M_Tint(m_LevelColors[tint]);
}

// Returns whether up or down moved the cursor.
static bool M_MoveScene(void)
{
    const int32_t count = Saves_CountScenes(M_Level());
    int32_t *const scene = &m_Select.scenes[M_Level()];
    const int32_t previous = *scene;
    if (Buttons_IsPressed(BUTTONS_MASK_up)
        || Buttons_IsRepeated(BUTTONS_MASK_up)) {
        *scene = (*scene + count - 1) % count;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_down)
        || Buttons_IsRepeated(BUTTONS_MASK_down)) {
        *scene = (*scene + 1) % count;
    }
    if (*scene == previous) {
        return false;
    }
    M_ShowRows();
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    M_AskPreview();
    Menu_Interrupt(M_SCRIPT_BEST_SHOT, M_BEST_SHOT_RESET_TINT);
    Menu_Interrupt(M_SCRIPT_MISSION, M_ASSET_HIDE_STALE);
    M_ShowDetailNumbers();
    Menu_Interrupt(M_SCRIPT_DETAIL_LEVEL, M_DETAIL_REVEAL);
    Menu_Interrupt(M_SCRIPT_DETAIL_DASH, M_DETAIL_REVEAL);
    Menu_Interrupt(M_SCRIPT_DETAIL_SCENE, M_DETAIL_REVEAL);
    M_ShowRecord();
    Progress_SetLastScene(M_Level(), M_Scene());
    return true;
}

// The heading, the level labels, the portraits, the backdrop and the
// controls; M_DismissRecord sends the record panel away.
static void M_Dismiss(void)
{
    static const int32_t headings[] = {
        M_SCRIPT_HEADING,           M_SCRIPT_PREVIOUS_LEVEL,
        M_SCRIPT_NEXT_LEVEL,        M_SCRIPT_LEVEL_LABEL,
        M_SCRIPT_EXTRA_LABEL,       M_SCRIPT_LEVEL_NUMBER,
        M_SCRIPT_BEST_SHOT_CAPTION,
    };
    for (size_t i = 0; i < ARRAY_SIZE(headings); i++) {
        Menu_Interrupt(headings[i], M_HEADING_DISMISS);
    }
    Menu_Interrupt(M_SCRIPT_PORTRAIT, M_ASSET_DISMISS);
    Menu_Interrupt(M_SCRIPT_PORTRAIT_LOWER, M_ASSET_DISMISS);
    Menu_Interrupt(M_SCRIPT_BACKDROP, M_HEADING_DISMISS);
    Menu_Interrupt(M_SCRIPT_CONTROLS, M_HEADING_DISMISS);
}

static void M_DismissRecord(void)
{
    Menu_Interrupt(M_SCRIPT_BEST_SHOT_SHADE, M_BEST_SHOT_DISMISS);
    Menu_Interrupt(M_SCRIPT_BEST_SHOT, M_BEST_SHOT_DISMISS);
    Menu_Interrupt(M_SCRIPT_MISSION, M_ASSET_DISMISS);
    Menu_Interrupt(M_SCRIPT_DETAIL_LEVEL, M_DETAIL_DISMISS);
    Menu_Interrupt(M_SCRIPT_DETAIL_DASH, M_DETAIL_DISMISS);
    Menu_Interrupt(M_SCRIPT_DETAIL_SCENE, M_DETAIL_DISMISS);
    for (int32_t i = 0; i < M_STRIP_SCRIPTS; i++) {
        Menu_Interrupt(M_SCRIPT_FIRST_DATE + i, M_DETAIL_DISMISS);
    }
    Menu_Interrupt(M_SCRIPT_ATTEMPTS_CAPTION, M_DETAIL_DISMISS);
    Menu_Interrupt(M_SCRIPT_ATTEMPTS_UNIT, M_DETAIL_DISMISS);
    for (int32_t i = 0; i < M_ATTEMPT_DIGITS; i++) {
        Menu_Interrupt(M_SCRIPT_FIRST_ATTEMPT + i, M_DETAIL_DISMISS);
    }
    Menu_Interrupt(M_SCRIPT_SCORE_CAPTION, M_DETAIL_DISMISS);
    Menu_Interrupt(M_SCRIPT_COMMENT, M_COMMENT_DISMISS);
}

static void M_Pick(void)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    m_Select.pick = (SELECT_PICK) { M_Level(), M_Scene() };
    Menu_SetScreen(MENU_SCREEN_LAUNCH_STAGE);
    m_Select.loading = false;
    for (int32_t line = 0; line < M_TEXT_LINE_COUNT; line++) {
        Anm_Remove(&m_Select.lines[line]);
    }
    const int32_t first = M_SCRIPT_FIRST_ROW + M_Scene() * M_ROW_SCRIPTS;
    Menu_Interrupt(first, M_ROW_FLASH);
    Menu_Interrupt(first + 1, M_ROW_FLASH);
    M_Dismiss();
    M_DismissRecord();
}

static void M_Leave(void)
{
    m_Select.loading = false;
    Menu_Pop();
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_LeaveSubmenu(M_SCRIPT_HEADING);
    M_Dismiss();
    for (int32_t scene = 0; scene < M_ROW_COUNT; scene++) {
        M_InterruptRow(scene, M_ROW_DISMISS);
    }
    M_DismissRecord();
    for (int32_t line = 0; line < M_TEXT_LINE_COUNT; line++) {
        Anm_Interrupt(m_Select.lines[line], M_TEXT_FADE_OUT);
    }
    Scene_Notify(SCENE_EVENT_DONE);
}

// Fits the best shot's sprite and vm to the size of shot.
static void M_FitBestShot(ANM_VM *const vm, const BEST_SHOT *const shot)
{
    const ANM_FILE *const file = Anm_GetFile(vm->file);
    if (file != nullptr && vm->sprite_data != nullptr) {
        ANM_SPRITE sprite = *vm->sprite_data;
        sprite.u1 = shot->width / M_BEST_SHOT_TEXTURE_SIZE;
        sprite.v1 = shot->height / M_BEST_SHOT_TEXTURE_SIZE;
        const int32_t index = (int32_t)(vm->sprite_data - file->sprites);
        Anm_SetSpriteEntry(vm->file, index, &sprite);
    }
    vm->sprite_width = shot->width;
    vm->sprite_height = shot->height;
}

// The best shot waits while the loader has selections or results left,
// then shows, or hides when the scene has none.
static void M_UpdateBestShot(void)
{
    if (m_Select.selections.count != 0 || m_Select.loaded_shots.count != 0) {
        if (!m_Select.preview_pending) {
            Menu_Interrupt(M_SCRIPT_BEST_SHOT, M_BEST_SHOT_WAIT);
            m_Select.preview_pending = true;
        }
        return;
    }
    if (!m_Select.preview_pending) {
        return;
    }
    ANM_VM *const vm = Menu_Find(M_SCRIPT_BEST_SHOT);
    const M_SHOT *const shot =
        &m_Select.shots[M_Level() * SCORE_SCENE_STRIDE + M_Scene()];
    if (vm != nullptr) {
        vm->shown = shot->loaded;
        if (shot->loaded) {
            M_FitBestShot(vm, &shot->shot);
        }
    }
    Menu_Interrupt(M_SCRIPT_BEST_SHOT, M_BEST_SHOT_REVEAL);
    m_Select.preview_pending = false;
}

// Returns true when the calc skips the best shot and the text: in the
// opening calcs, and after a pick or a cancel.
static bool M_UpdateActive(void)
{
    if (g_Menu->timer.current < M_OPEN_CALCS) {
        return true;
    }
    if (g_Menu->timer.current == M_OPEN_CALCS) {
        M_ShowRows();
        M_AskPreview();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_pick)) {
        m_Select.show_rates = !m_Select.show_rates;
    }
    M_ShowDetailsLayer((g_Buttons->word & BUTTONS_MASK_skip) == 0);
    if (Buttons_IsPressed(BUTTONS_MASK_lock)) {
        Progress_ToggleBestShotLock(M_Level(), M_Scene());
    }
    int32_t direction = 0;
    if (Buttons_IsPressed(BUTTONS_MASK_left)) {
        direction = -1;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_right)) {
        direction = direction == 0 ? 1 : 0;
    }
    if (direction != 0) {
        M_TurnLevel(direction);
        return false;
    }
    if (Progress_IsLevelOpen(M_Level())) {
        if (M_MoveScene()) {
            return false;
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_Pick();
            return true;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
        return true;
    }
    return false;
}

static void M_DismissForScene(void)
{
    for (int32_t i = 0; i < MENU_SCRIPT_COUNT; i++) {
        Menu_Interrupt(i, M_DISMISS_FOR_SCENE);
    }
    Menu_InterruptVersion(M_DISMISS_FOR_SCENE);
}

// Runs the screen after the pick: the stage starts to load in its second
// calc, and the select gives way to it once it has faded.
static void M_UpdateLaunch(void)
{
    if (g_Menu->timer.current == 1) {
        Sound_FadeOutMusic(2.0f);
        Session_SetScene(m_Select.pick.level, m_Select.pick.scene);
        Result_Log(Gameplay_Load(), LOG_LEVEL_ERROR);
        Hook_Call(SELECT_EVENT_START_STAGE, &m_Select.pick);
    } else if (g_Menu->timer.current == M_LAUNCH_CALCS) {
        M_DismissForScene();
        Sound_PlayMusic(Session_GetMusicPath());
        Scene_Notify(SCENE_EVENT_START_SCENE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Select, 0, sizeof(m_Select));
    M_LoadMissions();
    m_Select.last_face = M_NO_FACE;
    m_Select.show_rates = false;
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (m_Select.calcs++ == 0) {
        return CHAIN_CONTINUE;
    }
    M_RunLoader();
    M_TakeLoaded();
    if (g_Menu->screen == MENU_SCREEN_LAUNCH_STAGE) {
        M_UpdateLaunch();
    } else {
        if (g_Menu->phase == M_PHASE_ENTER) {
            M_Enter();
        }
        if (!M_UpdateActive()) {
            M_UpdateBestShot();
            M_UpdateText();
        }
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_SELECT) {
        return;
    }
    const SCORE_RECORD *const record = M_Record();
    Ascii_AddFormat(
        (VEC3) { 516.0f, 34.0f, 0.0f }, "%.8d\n", Progress_GetTotalScore());
    Ascii_AddFormat(
        (VEC3) { 468.0f, 48.0f, 0.0f }, "%2d Scene Success\n",
        Progress_CountCaptures());
    Ascii_AddFormat(
        (VEC3) { 242.0f, 332.0f, 0.0f }, "High Score %.6d", record->high_score);
    Ascii_SetColor(M_COLOR_SLOW_RATE);
    Ascii_AddFormat(
        (VEC3) { 242.0f, 346.0f, 0.0f }, "Slow Rate  %2.0f%%",
        (double)record->high_score_slowdown);
    Ascii_SetColor(COLOR_WHITE);
    if (m_Select.show_rates) {
        Ascii_SetColor(M_COLOR_SHOT_NOTE);
        Ascii_SetScale(M_SMALL_TEXT_SCALE, M_SMALL_TEXT_SCALE);
        Ascii_AddFormat(
            (VEC3) { 382.0f, 285.0f, 0.0f }, "%2.0f%%",
            (double)record->best_shot_slowdown);
        Ascii_SetScale(1.0f, 1.0f);
        Ascii_SetColor(COLOR_WHITE);
    }
    if (record->flags & SCORE_RECORD_BEST_SHOT_LOCKED) {
        Ascii_SetColor(M_COLOR_SHOT_NOTE);
        Ascii_SetScale(M_SMALL_TEXT_SCALE, M_SMALL_TEXT_SCALE);
        Ascii_AddString((VEC3) { 435.0f, 124.0f, 0.0f }, "L");
        Ascii_SetScale(1.0f, 1.0f);
        Ascii_SetColor(COLOR_WHITE);
    }
}

static void M_End(const SCENE next)
{
    for (int32_t i = 0; i < SCORE_SCENE_SLOT_COUNT; i++) {
        if (m_Select.shots[i].loaded) {
            Saves_FreeBestShot(&m_Select.shots[i].shot);
            m_Select.shots[i].loaded = false;
        }
    }
    for (int32_t i = 0; i < m_Select.loaded_card_count; i++) {
        M_CloseCard(&m_Select.loaded_cards[i]);
    }
    m_Select.loaded_card_count = 0;
    if (m_Select.portrait_count != 0) {
        Reader_Close(&m_Select.portrait);
        Reader_Close(&m_Select.portrait_lower);
        m_Select.portrait_count = 0;
    }
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
