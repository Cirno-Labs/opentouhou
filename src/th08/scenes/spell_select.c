#include "th08/scenes/spell_select.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/engine_config.h"
#include "th08/menu.h"
#include "th08/progress.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/note.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 2
// Draws after the title, whose draw copies the background over the screen,
// as the original draws the state after the title's sprites. Pushed over
// the title, the menu joins the chain after it at the same priority.
#define M_DRAW_PRIORITY 3
// A menu takes input from this calc of its state on.
#define M_INPUT_FROM 8
// The title menu's entry of the spell card practice.
#define M_TITLE_ENTRY 2
#define M_LIST_COUNT 10
// The list of the Last Words, after the stages.
#define M_LIST_LAST_WORDS 9
#define M_PAGE 15
#define M_DETAIL_COUNT 7
// Counts the cards met in a game, which leaves out the Last Words.
#define M_GAME_CARD_COUNT SPELL_CARD_FIRST_LAST_WORD
// The gauges fill over this many calcs.
#define M_RATE_FRAMES 50
#define M_FAN_VERTEX_COUNT 0x40
#define M_DIM 0x60
// text.anm's sprites, numbered from 0x700.
#define M_DETAIL_SPRITE (0x700 + 0x15)
#define M_TEXT_BYTES 0x80
#define M_LAST_WORD_COUNT (SPELL_CARD_COUNT - SPELL_CARD_FIRST_LAST_WORD)
// The first card that m_Conditions holds.
#define M_FIRST_CONDITION (SPELL_CARD_FIRST_LAST_WORD - 1)

// Numbers title01.anm's sprites that the practice uses.
typedef enum {
    M_SPRITE_ARROW_LEFT = 0x8a,
    M_SPRITE_ARROW_RIGHT = 0x8b,
    M_SPRITE_FOOTER = 0x8d, // the stage lists stand above it
    M_SPRITE_RATE = 0x90,
} M_SPRITE;

// Names the texts that the practice renders: a row of the card list for
// each card of the page, then the headers.
typedef enum {
    M_TEXT_STAGE_HEADER = 0,
    M_TEXT_RATE_HEADER = 1,
    M_TEXT_RATE = 2,
    M_TEXT_CARD_HEADER = M_PAGE,
    M_TEXT_COUNT,
} M_TEXT;

// Names the original's states 15, 16 and 17.
typedef enum {
    M_STATE_RETURN,
    M_STATE_LISTS,
    M_STATE_CARDS,
} M_STATE;

typedef enum {
    M_SUB_BEGIN,
    M_SUB_UPDATE,
    M_SUB_END, // the stage lists only
} M_SUB_STATE;

typedef struct {
    M_STATE state;
    M_STATE prev_state;
    M_SUB_STATE sub_state;
    int32_t cursor;
    int32_t state_frames;
    int32_t input_lockout;
    // Walks back to the card list, as after a practice.
    bool returning;
    int32_t page;
    // Counts down while the details of a new card show line by line.
    int32_t detail_timer;
    // The capture rates that the gauges show: in practice for the shot and
    // in games for the shot, then both for every shot.
    float shown_rates[4];
    ANM_VM texts[M_TEXT_COUNT];
    ANM_VM details[M_DETAIL_COUNT];
    // Holds the blend of the gauges.
    ANM_VM fan;
} M_SPELL_SELECT;

// Holds the cards of a stage list: count cards from first.
typedef struct {
    int16_t first;
    int16_t count;
} M_LIST;

// Holds a line of the condition of a Last Word, and the cards it names.
typedef struct {
    STRING format;
    int16_t cards[5];
} M_CONDITION;

static const M_LIST m_Lists[M_LIST_COUNT] = {
    { 0, 13 },   { 13, 19 },  { 32, 22 },  { 54, 23 },  { 77, 23 },
    { 100, 19 }, { 119, 28 }, { 147, 44 }, { 191, 14 }, { 205, 17 },
};

static const char *const m_ListNames[M_LIST_COUNT] = {
    "Stage1   ", "Stage2   ", "Stage3   ", "Stage4A  ", "Stage4B  ",
    "Stage5   ", "Stage6A  ", "Stage6B  ", "Extra    ", "Last Word",
};

static const STRING m_DifficultyNames[PROGRESS_LAST_WORD_DIFFICULTY + 1] = {
    STRING_SPELL_DIFFICULTY_EASY,  STRING_SPELL_DIFFICULTY_NORMAL,
    STRING_SPELL_DIFFICULTY_HARD,  STRING_SPELL_DIFFICULTY_LUNATIC,
    STRING_SPELL_DIFFICULTY_EXTRA, STRING_SPELL_DIFFICULTY_LAST_WORD,
};

static const STRING m_ShotNames[SHOT_TYPE_COUNT] = {
    STRING_SHOT_NAME_BARRIER_TEAM, STRING_SHOT_NAME_MAGIC_TEAM,
    STRING_SHOT_NAME_SCARLET_TEAM, STRING_SHOT_NAME_GHOST_TEAM,
    STRING_SHOT_NAME_REIMU,        STRING_SHOT_NAME_YUKARI,
    STRING_SHOT_NAME_MARISA,       STRING_SHOT_NAME_ALICE,
    STRING_SHOT_NAME_SAKUYA,       STRING_SHOT_NAME_REMILIA,
    STRING_SHOT_NAME_YOUMU,        STRING_SHOT_NAME_YUYUKO,
};

// By card from the Extra stage's last, 204, to the last Last Word: the
// two lines that tell how a Last Word opens, one after the other.
// clang-format off
static const M_CONDITION m_Conditions[] = {
    { STRING_LAST_WORD_EXTRA_CAPTURES, {} },
    { STRING_LAST_WORD_AND_CLEAR, {} },
    { STRING_LAST_WORD_FINAL_B_2, {} },
    { STRING_LAST_WORD_ANY_DIFFICULTY, {} },
    { STRING_LAST_WORD_FINAL_B_3, {} },
    { STRING_LAST_WORD_ANY_DIFFICULTY, {} },
    { STRING_LAST_WORD_PRACTICE_50, {} },
    { STRING_LAST_WORD_ALL_SHOTS, {} },
    { STRING_LAST_WORD_FINAL_B_4, {} },
    { STRING_LAST_WORD_ANY_DIFFICULTY, {} },
    { STRING_LAST_WORD_CAPTURE_ONE, { 137 } },
    { STRING_SPELL_BLANK, {} },
    { STRING_LAST_WORD_FINALS_15, {} },
    { STRING_LAST_WORD_ALL_SHOTS, {} },
    { STRING_LAST_WORD_CAPTURE_TWO, { 145, 195 } },
    { STRING_LAST_WORD_AND_MEET, { 204 } },
    { STRING_LAST_WORD_MEET_THREE, { 208, 209, 210 } },
    { STRING_LAST_WORD_NO_CAPTURE, {} },
    { STRING_LAST_WORD_MEET_FOUR, { 205, 206, 207, 211 } },
    { STRING_LAST_WORD_NO_CAPTURE, {} },
    { STRING_LAST_WORD_MARISA_NORMAL, {} },
    { STRING_LAST_WORD_ALL_CARDS, {} },
    { STRING_LAST_WORD_REIMU_HARD, {} },
    { STRING_LAST_WORD_FINAL_B_ONLY, {} },
    { STRING_LAST_WORD_PRACTICE_120, {} },
    { STRING_LAST_WORD_ALL_SHOTS, {} },
    { STRING_LAST_WORD_FINAL_B_6, {} },
    { STRING_LAST_WORD_INDENT, {} },
    { STRING_LAST_WORD_EXTRA_3, {} },
    { STRING_SPELL_BLANK, {} },
    { STRING_LAST_WORD_FINALS_30, {} },
    { STRING_LAST_WORD_ALL_SHOTS, {} },
    { STRING_LAST_WORD_LUNATIC, {} },
    { STRING_LAST_WORD_CONTINUES_OK, {} },
    { STRING_LAST_WORD_ALL_LAST_WORDS, {} },
    { STRING_LAST_WORD_NO_CAPTURE, {} },
};
// clang-format on

// By Last Word, the stage that its practice plays.
static const int8_t m_LastWordStages[M_LAST_WORD_COUNT] = {
    STAGE_1,     STAGE_2,  STAGE_3,     STAGE_5,  STAGE_6A, STAGE_6B,
    STAGE_EXTRA, STAGE_5,  STAGE_EXTRA, STAGE_4A, STAGE_4B, STAGE_4A,
    STAGE_4A,    STAGE_4A, STAGE_4A,    STAGE_4A, STAGE_4A,
};

static const char *const m_FullWidthDigits[10] = {
    "０", "１", "２", "３", "４", "５", "６", "７", "８", "９",
};

static M_SPELL_SELECT m_SpellSelect;

static void M_SetState(M_SPELL_SELECT *const select, const M_STATE state)
{
    select->prev_state = select->state;
    select->state = state;
    select->state_frames = 0;
    select->input_lockout = 0;
    select->sub_state = M_SUB_BEGIN;
}

static CHAIN_STATUS M_Count(M_SPELL_SELECT *const select)
{
    select->state_frames++;
    select->input_lockout++;
    return CHAIN_CONTINUE;
}

// Steps the menu before the practice runs again in this calc, as the
// original's title calc does.
static CHAIN_STATUS M_Again(void)
{
    Menu_Step();
    return CHAIN_AGAIN;
}

// Pops itself and the title after a file failed to load, which quits.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_CONTINUE;
}

static const SPELL_CARD_HISTORY *M_History(const int32_t card)
{
    return &g_Progress->spell_cards[card];
}

// Returns card index of the list that the session's stage names.
static int32_t M_Card(const int32_t index)
{
    return m_Lists[g_Session->run.stage].first + index;
}

static int32_t M_CardCount(void)
{
    return m_Lists[g_Session->run.stage].count;
}

// Returns the mark of a row: "@" when count reaches total, "*" when
// count_all does, else " ".
static const char *M_Mark(
    const int32_t count, const int32_t count_all, const int32_t total)
{
    if (count >= total) {
        return "@";
    }
    return count_all >= total ? "*" : " ";
}

// Sets the red, green and blue of vm's color to value.
static void M_SetGrey(ANM_VM *const vm, const uint8_t value)
{
    vm->color = (vm->color & 0xff000000) | COLOR_ARGB(0, value, value, value);
}

// Sets vm up to show sprite, white, with its top left corner at its
// position, and with the font of the text that it renders.
static void M_InitText(ANM_VM *const vm, const int32_t sprite)
{
    Anm_ClearVm(vm);
    Anm_ResetVm(vm);
    Anm_SetSprite(vm, sprite);
    vm->anchor = 3;
    vm->font_width = 15;
    vm->font_height = 15;
}

static ANM_DRAW M_ScreenDraw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    return draw;
}

static void M_DrawText(const ANM_VM *const vm)
{
    const ANM_DRAW draw = M_ScreenDraw();
    Anm_DrawUnrotated(vm, &draw);
}

// Copies the CP932 text of size bytes, up to its NUL, into out as UTF-8.
static void M_DecodeText(
    const uint8_t *const bytes, const size_t size, char out[M_TEXT_BYTES])
{
    out[0] = '\0';
    const uint8_t *const end = memchr(bytes, 0, size);
    const size_t length = end != nullptr ? (size_t)(end - bytes) : size;
    char *utf8 = nullptr;
    if (!Result_Ignore(Cp932_DecodeText((const char *)bytes, length, &utf8))) {
        return;
    }
    snprintf(out, M_TEXT_BYTES, "%s", utf8);
    Mem_Free(utf8);
}

static void M_Render(ANM_VM *const vm, const char *const text)
{
    Result_Log(Anm_RenderText(vm, 0xffffff, 0, "%s", text), LOG_LEVEL_WARNING);
}

// Renders the names of the cards of the page into the rows, dark: the
// name once any shot attempted the card, a welcome for a Last Word that
// is open, and marks otherwise.
static void M_RenderPage(M_SPELL_SELECT *const select)
{
    const int32_t count = M_CardCount();
    for (int32_t row = 0; row < M_PAGE; row++) {
        const int32_t index = row + select->page * M_PAGE;
        if (index >= count) {
            break;
        }
        ANM_VM *const vm = &select->texts[row];
        M_InitText(vm, MENU_FIRST_RESULT_TEXT_SPRITE + row + 2);
        const int32_t card = M_Card(index);
        if (Progress_WasAttempted(card)) {
            char name[M_TEXT_BYTES];
            const SPELL_CARD_HISTORY *const history = M_History(card);
            M_DecodeText(history->name, sizeof(history->name), name);
            // Hides the translator note at each card that shows its name.
            Note_Remove();
            M_Render(vm, EngineConfig_GetSpellName(card, name));
        } else if (
            Progress_GetSpellCardDifficulty(card) <= DIFFICULTY_EXTRA
            || !Progress_IsSpellCardSeen(card)) {
            M_Render(vm, g_Strings[STRING_SPELL_CARD_UNKNOWN]);
        } else {
            M_Render(vm, g_Strings[STRING_SPELL_CARD_WELCOME]);
        }
        M_SetGrey(vm, M_DIM);
    }
}

static void M_Highlight(M_SPELL_SELECT *const select)
{
    M_SetGrey(&select->texts[select->cursor - select->page * M_PAGE], 0xff);
}

// Writes the number of card, from 1, as three full-width digits into out.
static void M_FormatNumber(char out[M_TEXT_BYTES], const int32_t card)
{
    const int32_t number = card + 1;
    snprintf(
        out, M_TEXT_BYTES, "%s%s%s", m_FullWidthDigits[number / 100],
        m_FullWidthDigits[number / 10 % 10], m_FullWidthDigits[number % 10]);
}

// Renders a line of the condition of a Last Word into vm.
static void M_RenderCondition(ANM_VM *const vm, const M_CONDITION *const line)
{
    const int16_t *const cards = line->cards;
    Result_Log(
        Anm_RenderText(
            vm, 0xffffff, 0, g_Strings[line->format], cards[0] + 1,
            cards[1] + 1, cards[2] + 1, cards[3] + 1, cards[4] + 1),
        LOG_LEVEL_WARNING);
}

// Renders a note line of the card into vm: the condition of a Last Word
// not met yet, the note of a card captured in practice or its translation,
// else marks.
static void M_RenderNote(
    ANM_VM *const vm, const int32_t card, const int32_t line,
    const uint8_t *const note)
{
    if (!Progress_WasAttempted(card) && card >= M_FIRST_CONDITION
        && !Progress_IsSpellCardSeen(card)) {
        const int32_t index = (card - M_FIRST_CONDITION) * 2 + line;
        M_RenderCondition(vm, &m_Conditions[index]);
        return;
    }
    if (M_History(card)->practice_captures[SCORE_ALL_SHOTS] == 0) {
        M_Render(vm, g_Strings[STRING_SPELL_DETAIL_NO_NOTE]);
        return;
    }
    char text[M_TEXT_BYTES];
    M_DecodeText(note, SPELL_CARD_NOTE_BYTES, text);
    M_Render(vm, EngineConfig_GetSpellComment(card, line, text));
}

static void M_RenderCounts(ANM_VM *const vm, const int32_t card)
{
    const SPELL_CARD_HISTORY *const h = M_History(card);
    const int32_t shot = g_Session->run.character;
    const int32_t all = SCORE_ALL_SHOTS;
    RESULT result = OK;
    if (!Progress_WasAttempted(card)) {
        result = Anm_RenderText(
            vm, 0xffffff, 0, "%s", g_Strings[STRING_SPELL_DETAIL_NO_COUNTS]);
    } else if (Progress_GetSpellCardDifficulty(card) <= DIFFICULTY_EXTRA) {
        result = Anm_RenderText(
            vm, 0xffffff, 0, g_Strings[STRING_SPELL_DETAIL_COUNTS],
            (int32_t)h->practice_captures[shot],
            (int32_t)h->practice_attempts[shot], (int32_t)h->captures[shot],
            (int32_t)h->attempts[shot], (int32_t)h->practice_max_bonus[shot],
            (int32_t)h->practice_captures[all],
            (int32_t)h->practice_attempts[all], (int32_t)h->captures[all],
            (int32_t)h->attempts[all], (int32_t)h->practice_max_bonus[all]);
    } else {
        result = Anm_RenderText(
            vm, 0xffffff, 0, g_Strings[STRING_SPELL_DETAIL_PRACTICE_COUNTS],
            (int32_t)h->practice_captures[shot],
            (int32_t)h->practice_attempts[shot],
            (int32_t)h->practice_max_bonus[shot],
            (int32_t)h->practice_captures[all],
            (int32_t)h->practice_attempts[all],
            (int32_t)h->practice_max_bonus[all]);
    }
    Result_Log(result, LOG_LEVEL_WARNING);
}

// Renders the details of the card at the cursor: all of them as the list
// opens, and after a move one line at a time as the timer counts down,
// showing them all at once with the last line.
static void M_UpdateDetails(M_SPELL_SELECT *const select)
{
    const bool all = select->sub_state == M_SUB_BEGIN;
    const int32_t timer = select->detail_timer;
    if (!all && timer == 0) {
        return;
    }
    const int32_t card = M_Card(select->cursor);
    const SPELL_CARD_HISTORY *const history = M_History(card);
    const int32_t difficulty = Progress_GetSpellCardDifficulty(card);
    const bool attempted = Progress_WasAttempted(card);
    ANM_VM *const details = select->details;
    if (all || timer == 11) {
        char number[M_TEXT_BYTES];
        char name[M_TEXT_BYTES];
        M_FormatNumber(number, card);
        M_DecodeText(history->name, sizeof(history->name), name);
        const char *shown = g_Strings[STRING_SPELL_CARD_UNKNOWN];
        if (attempted) {
            Note_Remove();
            shown = EngineConfig_GetSpellName(card, name);
        }
        Result_Log(
            Anm_RenderText(
                &details[0], 0xffffff, 0, g_Strings[STRING_SPELL_DETAIL_NAME],
                number, shown),
            LOG_LEVEL_WARNING);
    }
    if (all || timer == 9) {
        char comment[M_TEXT_BYTES];
        M_DecodeText(history->comment, sizeof(history->comment), comment);
        const char *const owner = attempted
            ? EngineConfig_GetSpellOwner(card, comment)
            : g_Strings[STRING_SPELL_CARD_UNKNOWN];
        const STRING last = Progress_IsLastSpell(card)
            ? STRING_SPELL_DETAIL_LAST
            : STRING_SPELL_BLANK;
        Result_Log(
            Anm_RenderText(
                &details[1], 0xffffff, 0, g_Strings[STRING_SPELL_DETAIL_USER],
                owner, g_Strings[m_DifficultyNames[difficulty]],
                g_Strings[last]),
            LOG_LEVEL_WARNING);
    }
    if (all) {
        const STRING shot = m_ShotNames[g_Session->run.character];
        Result_Log(
            Anm_RenderText(
                &details[2], 0xffffff, 0,
                g_Strings[STRING_SPELL_DETAIL_COUNTS_HEADER], g_Strings[shot]),
            LOG_LEVEL_WARNING);
    }
    if (all || timer == 7) {
        M_RenderCounts(&details[3], card);
    }
    if (all) {
        M_Render(&details[4], g_Strings[STRING_SPELL_DETAIL_NOTE_HEADER]);
    }
    if (all || timer == 5) {
        M_RenderNote(&details[5], card, 0, history->note);
    }
    if (all || timer == 3) {
        M_RenderNote(&details[6], card, 1, history->note2);
    }
    details[5].pos.x = 96.0f;
    details[6].pos.x = 96.0f;
    if (all || timer == 3) {
        for (int32_t i = 0; i < M_DETAIL_COUNT; i++) {
            Anm_SetAlpha(&details[i], 0xff);
        }
    }
    if (timer != 0) {
        select->detail_timer--;
    }
}

// Runs the original's character select of the spell card practice, which
// only the way back from a practice reaches and leaves in its first calc.
static CHAIN_STATUS M_ReturnBegin(M_SPELL_SELECT *const select)
{
    select->cursor = g_Session->run.character;
    Menu_Interrupt(8);
    const RESULT result = Anm_LoadSurface(0, "title/select00.png");
    if (!IS_OK(result)) {
        return M_FailLoad(result);
    }
    Menu_SkipLocked(
        &select->cursor, Menu_GetShotCount(), 1, Progress_HasClearedFinalA);
    Menu_ShowShot(select->cursor, 0, false);
    M_SetState(select, M_STATE_LISTS);
    select->cursor = g_Session->run.stage;
    return CHAIN_CONTINUE;
}

static void M_BeginLists(M_SPELL_SELECT *const select)
{
    Menu_Interrupt(0x12);
    Menu_GetSprite(M_SPRITE_ARROW_RIGHT)->pending_interrupt = 0x1b;
    Menu_GetSprite(M_SPRITE_ARROW_LEFT)->pending_interrupt = 0x1b;
    select->cursor = g_Session->run.character;
    Menu_SkipLocked(
        &select->cursor, Menu_GetShotCount(), 1, Progress_HasClearedFinalA);
    Session_SetCharacter((uint8_t)select->cursor);
    memset(select->shown_rates, 0, sizeof(select->shown_rates));
    select->cursor = g_Session->run.stage;
    Menu_ShowShot(g_Session->run.character, 1, false);
    ANM_VM *const texts = select->texts;
    M_InitText(&texts[M_TEXT_STAGE_HEADER], MENU_FIRST_RESULT_TEXT_SPRITE + 2);
    M_Render(&texts[M_TEXT_STAGE_HEADER], g_Strings[STRING_SPELL_STAGE_HEADER]);
    M_InitText(&texts[M_TEXT_RATE_HEADER], MENU_FIRST_RESULT_TEXT_SPRITE + 3);
    M_Render(&texts[M_TEXT_RATE_HEADER], g_Strings[STRING_SPELL_RATE_HEADER]);
    // The original sets the corner of the rate header twice and never the
    // one of the rate, which shows centered.
    Anm_ClearVm(&texts[M_TEXT_RATE]);
    Anm_ResetVm(&texts[M_TEXT_RATE]);
    Anm_SetSprite(&texts[M_TEXT_RATE], MENU_FIRST_SPRITE + M_SPRITE_RATE);
    select->state_frames = 0;
    Session_SetPractice(true);
    Session_SetSpellCardPractice(true);
}

static CHAIN_STATUS M_ListsBegin(M_SPELL_SELECT *const select)
{
    if (select->input_lockout == 0) {
        if (select->prev_state != M_STATE_CARDS) {
            const RESULT result = Anm_LoadSurface(0, "title/select00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
        }
        M_BeginLists(select);
    }
    if (select->returning) {
        select->cursor = 0;
        M_SetState(select, M_STATE_CARDS);
        if (g_Session->run.practice_spell_card >= SPELL_CARD_FIRST_LAST_WORD) {
            Session_SetStage(M_LIST_LAST_WORDS);
        }
        return M_Again();
    }
    if (select->input_lockout == M_INPUT_FROM) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

static CHAIN_STATUS M_ListsUpdate(M_SPELL_SELECT *const select)
{
    Menu_MoveCursor(&select->cursor, M_LIST_COUNT);
    int32_t shot = g_Session->run.character;
    const int32_t count = Menu_GetShotCount();
    const int32_t step = Menu_MoveCursorLR(&shot, count);
    if (step != 0) {
        Menu_SkipLocked(&shot, count, step, Progress_HasClearedFinalA);
        Session_SetCharacter((uint8_t)shot);
        Menu_ShowShot(shot, 1, false);
        select->input_lockout = 0;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        Session_SetStage(select->cursor);
        Sound_PlayEffect(SOUND_EFFECT_OK);
        select->cursor = 0;
        M_SetState(select, M_STATE_CARDS);
        return M_Again();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->sub_state = M_SUB_END;
        select->state_frames = 0;
        Session_SetStage(select->cursor);
        Menu_Interrupt(6);
    }
    return M_Count(select);
}

// Goes back to the title's Spell Practice. Like the original, it leaves
// the spell card practice on until the title starts something else.
static CHAIN_STATUS M_ListsEnd(M_SPELL_SELECT *const select)
{
    if (select->state_frames >= 20) {
        Menu_SetReturn(MENU_RETURN_MENU, M_TITLE_ENTRY);
        Session_SetPractice(false);
        Scene_Notify(SCENE_EVENT_DONE);
        return CHAIN_CONTINUE;
    }
    return M_Count(select);
}

static void M_BeginCards(M_SPELL_SELECT *const select)
{
    Menu_Interrupt(0x1a);
    select->returning = false;
    select->state_frames = 0;
    Session_SetPractice(true);
    Session_SetSpellCardPractice(true);
    Progress_UnlockLastWords();
    const int32_t count = M_CardCount();
    select->cursor = 0;
    for (int32_t i = 0; i < count; i++) {
        if (M_Card(i) == g_Session->run.practice_spell_card) {
            select->cursor = i;
            break;
        }
    }
    select->page = select->cursor / M_PAGE;
    M_RenderPage(select);
    ANM_VM *const header = &select->texts[M_TEXT_CARD_HEADER];
    M_InitText(header, MENU_FIRST_RESULT_TEXT_SPRITE + M_TEXT_CARD_HEADER + 2);
    M_Render(header, g_Strings[STRING_SPELL_CARD_HEADER]);
    M_Highlight(select);
    for (int32_t i = 0; i < M_DETAIL_COUNT; i++) {
        ANM_VM *const vm = &select->details[i];
        M_InitText(vm, M_DETAIL_SPRITE + i);
        const float gap = i < 4 ? 0.0f : 8.0f;
        vm->pos = (VEC3) { 64.0f, (float)(i * 16) + 344.0f + gap, 0.0f };
    }
    M_UpdateDetails(select);
    select->detail_timer = 0;
}

static CHAIN_STATUS M_CardsBegin(M_SPELL_SELECT *const select)
{
    if (select->input_lockout == 0) {
        M_BeginCards(select);
    }
    if (select->input_lockout == M_INPUT_FROM) {
        select->sub_state = M_SUB_UPDATE;
    }
    return M_Count(select);
}

// Moves the cursor a page left or right through count cards, as the
// original does: left from the first page goes to the last card, and right
// from the last page goes back to the first.
static void M_TurnPage(M_SPELL_SELECT *const select, const int32_t count)
{
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        select->cursor -= M_PAGE;
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        if (select->cursor < 0) {
            select->cursor = count - 1;
        }
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        if (count - select->cursor <= count % M_PAGE) {
            select->cursor %= M_PAGE;
        } else {
            select->cursor += M_PAGE;
            if (select->cursor >= count) {
                select->cursor = count - 1;
            }
        }
    }
}

// Returns whether card may be practised: once any shot attempted it, and
// a Last Word also once open.
static bool M_IsOpen(const int32_t card)
{
    return Progress_WasAttempted(card)
        || (card >= SPELL_CARD_FIRST_LAST_WORD
            && Progress_IsSpellCardSeen(card));
}

// Starts the practice of card. A Last Word plays on its stage on Normal.
static CHAIN_STATUS M_StartPractice(const int32_t card)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard((int16_t)card);
    int32_t difficulty = Progress_GetSpellCardDifficulty(card);
    if (difficulty > DIFFICULTY_EXTRA) {
        const int32_t index = card - SPELL_CARD_FIRST_LAST_WORD;
        Session_SetStage(m_LastWordStages[index]);
        difficulty = DIFFICULTY_NORMAL;
    }
    Session_SetDifficulty(difficulty);
    Session_SetReplay(false);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    Sound_StopMusic();
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_CardsUpdate(M_SPELL_SELECT *const select)
{
    const int32_t count = M_CardCount();
    const int32_t page = select->page;
    const int32_t cursor = select->cursor;
    if (count > M_PAGE) {
        M_TurnPage(select, count);
    }
    Menu_MoveCursor(&select->cursor, count);
    select->page = select->cursor / M_PAGE;
    if (page != select->page) {
        M_RenderPage(select);
    }
    if (cursor != select->cursor) {
        for (int32_t row = 0; row < M_PAGE; row++) {
            M_SetGrey(&select->texts[row], M_DIM);
        }
        M_Highlight(select);
        for (int32_t i = 0; i < M_DETAIL_COUNT; i++) {
            Anm_SetAlpha(&select->details[i], 0);
        }
        select->detail_timer = 0x15;
    }
    M_UpdateDetails(select);
    const int32_t card = M_Card(select->cursor);
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        if (M_IsOpen(card)) {
            return M_StartPractice(card);
        }
        Sound_PlayEffect(SOUND_EFFECT_INVALID);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Session_SetPracticeSpellCard((int16_t)card);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        select->cursor = g_Session->run.stage;
        M_SetState(select, M_STATE_LISTS);
        return M_Again();
    }
    return M_Count(select);
}

static CHAIN_STATUS M_Update(void)
{
    M_SPELL_SELECT *const select = &m_SpellSelect;
    switch (select->state) {
    case M_STATE_RETURN:
        return M_ReturnBegin(select);
    case M_STATE_LISTS:
        switch (select->sub_state) {
        case M_SUB_BEGIN:
            return M_ListsBegin(select);
        case M_SUB_UPDATE:
            return M_ListsUpdate(select);
        case M_SUB_END:
            return M_ListsEnd(select);
        }
        break;
    case M_STATE_CARDS:
        if (select->sub_state == M_SUB_BEGIN) {
            return M_CardsBegin(select);
        }
        return M_CardsUpdate(select);
    }
    return M_Count(select);
}

// Draws gauge n: a fan of diameter around center, filled by arc from 0 to
// 1 clockwise from the top.
static void M_DrawFan(
    const int32_t n, const VEC3 center, const uint32_t color, const float arc,
    const float diameter)
{
    ANM_FAN_VERTEX vertices[M_FAN_VERTEX_COUNT];
    vertices[0] = (ANM_FAN_VERTEX) { center, color };
    const VEC3 offset = { diameter / 2.0f, 0.0f, 0.0f };
    float angle = -MATH_HALF_PI;
    for (int32_t i = 1; i < M_FAN_VERTEX_COUNT; i++) {
        VEC3 pos;
        Angle_Rotate2D(&pos, &offset, -angle);
        pos.x += center.x;
        pos.y += center.y;
        pos.z = center.z;
        vertices[i] = (ANM_FAN_VERTEX) { pos, color };
        angle = Angle_AddNormalize(angle, 0.1013417f * arc);
    }
    ANM_DRAW draw = M_ScreenDraw();
    // Each gauge's quads take their own parts of the shared VM.
    draw.part = (uint32_t)n * M_FAN_VERTEX_COUNT;
    Anm_DrawColoredFan(&m_SpellSelect.fan, vertices, M_FAN_VERTEX_COUNT, &draw);
}

// Moves the rate shown toward rate over the first calcs of the input,
// keeps it and returns it.
static float M_ShowRate(
    M_SPELL_SELECT *const select, const int32_t index, float rate)
{
    float *const shown = &select->shown_rates[index];
    if (select->input_lockout < M_RATE_FRAMES && *shown != rate) {
        const float frames = (float)select->input_lockout;
        rate = (rate - *shown) * frames / (float)M_RATE_FRAMES + *shown;
    }
    *shown = rate;
    return rate;
}

// Draws two gauges at center, the practice rate around the game rate, and
// their percents at the two text positions.
static void M_DrawGauges(
    M_SPELL_SELECT *const select, const int32_t first, const VEC3 center,
    const float diameter, const uint32_t color, const VEC3 percent,
    const float step, const int32_t practice, const int32_t game)
{
    const float rate =
        M_ShowRate(select, first, (float)practice / (float)SPELL_CARD_COUNT);
    const float game_rate =
        M_ShowRate(select, first + 1, (float)game / (float)M_GAME_CARD_COUNT);
    VEC3 pos = center;
    pos.z = 0.02f;
    M_DrawFan(first, pos, (color & 0x00ffffff) | 0x60000000, rate, diameter);
    pos.z = 0.01f;
    const uint32_t inner = (color & 0x00ffffff) | 0x80000000;
    M_DrawFan(first + 1, pos, inner, game_rate, diameter / 2);
    VEC3 text = percent;
    Ascii_DrawPercent(text, (int32_t)(rate * 10000.0f), COLOR_WHITE);
    text.y += step;
    Ascii_DrawPercent(
        text, (int32_t)(game_rate * 10000.0f),
        COLOR_ARGB(0x80, 0xc0, 0xc0, 0x80));
}

// Draws the stage lists: for each list, its captures in practice by the
// shot and by every shot, the cards that every shot met and the cards, the
// totals below, and the gauges of the capture rates.
static void M_DrawLists(M_SPELL_SELECT *const select)
{
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
    VEC3 pos = Menu_GetSprite(M_SPRITE_FOOTER)->pos;
    pos.y -= 152.0f;
    pos.x -= 32.0f;
    select->texts[M_TEXT_STAGE_HEADER].pos = pos;
    M_DrawText(&select->texts[M_TEXT_STAGE_HEADER]);
    pos.y += 16.0f;
    const int32_t shot = g_Session->run.character;
    int32_t total_practice = 0;
    int32_t total_practice_all = 0;
    int32_t total_game = 0;
    int32_t total_game_all = 0;
    int32_t total_seen_all = 0;
    for (int32_t list = 0; list < M_LIST_COUNT; list++) {
        const bool chosen = list == select->cursor;
        Ascii_SetHighlight(chosen);
        Ascii_SetColor(
            chosen ? COLOR_WHITE : COLOR_ARGB(0xff, 0xa0, 0xa0, 0xa0));
        int32_t practice = 0;
        int32_t practice_all = 0;
        int32_t seen_all = 0;
        for (int32_t i = 0; i < m_Lists[list].count; i++) {
            const int32_t card = m_Lists[list].first + i;
            const SPELL_CARD_HISTORY *const h = M_History(card);
            practice += h->practice_captures[shot] != 0;
            practice_all += h->practice_captures[SCORE_ALL_SHOTS] != 0;
            total_game += h->captures[shot] != 0;
            total_game_all += h->captures[SCORE_ALL_SHOTS] != 0;
            if (Progress_WasAttempted(card)
                || (list >= M_LIST_LAST_WORDS
                    && Progress_IsSpellCardSeen(card))) {
                seen_all++;
            }
        }
        total_practice += practice;
        total_practice_all += practice_all;
        total_seen_all += seen_all;
        const int32_t count = m_Lists[list].count;
        Ascii_AddFormat(
            pos, g_Strings[STRING_SPELL_STAGE],
            M_Mark(practice, practice_all, count), m_ListNames[list]);
        pos.x += 182.0f;
        Ascii_SetScale(0.75f, 1.0f);
        Ascii_AddFormat(
            pos, g_Strings[STRING_SPELL_STAGE_COUNTS], practice, practice_all,
            seen_all, count);
        pos.x -= 182.0f;
        pos.y += 16.0f;
        Ascii_SetScale(1.0f, 1.0f);
    }
    pos.y += 5.0f;
    Ascii_SetHighlight(false);
    Ascii_SetColor(COLOR_ARGB(0xff, 0xd0, 0x60, 0x60));
    Ascii_AddFormat(
        pos, g_Strings[STRING_SPELL_STAGE_TOTAL],
        M_Mark(total_practice, total_practice_all, SPELL_CARD_COUNT));
    pos.x += 182.0f;
    Ascii_SetScale(0.75f, 1.0f);
    Ascii_AddFormat(
        pos, g_Strings[STRING_SPELL_STAGE_COUNTS], total_practice,
        total_practice_all, total_seen_all, SPELL_CARD_COUNT);
    Ascii_SetScale(1.0f, 1.0f);
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
    select->texts[M_TEXT_RATE_HEADER].pos = (VEC3) { 400.0f, 376.0f, 0.0f };
    M_DrawText(&select->texts[M_TEXT_RATE_HEADER]);
    select->texts[M_TEXT_RATE].pos = (VEC3) { 552.0f, 426.0f, 0.0f };
    M_DrawText(&select->texts[M_TEXT_RATE]);
    M_DrawGauges(
        select, 0, (VEC3) { 530.0f, 420.0f, 0.0f }, 48.0f, 0xc0c0f0,
        (VEC3) { 514.0f, 404.0f, 0.0f }, 8.0f, total_practice, total_game);
    M_DrawGauges(
        select, 2, (VEC3) { 562.0f, 438.0f, 0.0f }, 32.0f, 0x80c0c0,
        (VEC3) { 580.0f, 451.0f, 0.0f }, -8.0f, total_practice_all,
        total_game_all);
}

// Draws the cards of the page: the number marked "@" once the shot
// captured it in practice and "*" once any shot did, the name, and the
// captures and attempts of the shot in practice and in games. Then the
// details of the card at the cursor.
static void M_DrawCards(M_SPELL_SELECT *const select)
{
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
    VEC3 pos = { 16.0f, 78.0f, 0.0f };
    pos.x += 318.0f;
    select->texts[M_TEXT_CARD_HEADER].pos = pos;
    M_DrawText(&select->texts[M_TEXT_CARD_HEADER]);
    pos.x -= 318.0f;
    pos.y += 16.0f;
    const int32_t shot = g_Session->run.character;
    const int32_t count = M_CardCount();
    for (int32_t row = 0; row < M_PAGE; row++) {
        const int32_t index = row + select->page * M_PAGE;
        if (index >= count) {
            break;
        }
        ANM_VM *const vm = &select->texts[row];
        Ascii_SetColor(vm->color);
        const int32_t card = M_Card(index);
        const SPELL_CARD_HISTORY *const h = M_History(card);
        const char *mark = " ";
        if (h->practice_captures[shot] != 0) {
            mark = "@";
        } else if (h->practice_captures[SCORE_ALL_SHOTS] != 0) {
            mark = "*";
        }
        Ascii_AddFormat(pos, g_Strings[STRING_SPELL_CARD], mark, card + 1);
        pos.x += 414.0f;
        Ascii_SetScale(0.8f, 1.0f);
        Ascii_AddFormat(
            pos, g_Strings[STRING_SPELL_CARD_COUNTS],
            (int32_t)h->practice_captures[shot],
            (int32_t)h->practice_attempts[shot], (int32_t)h->captures[shot],
            (int32_t)h->attempts[shot]);
        Ascii_SetScale(1.0f, 1.0f);
        pos.x -= 414.0f;
        vm->pos = pos;
        vm->pos.x += 102.0f;
        M_DrawText(vm);
        pos.y += 16.0f;
    }
    for (int32_t i = 0; i < M_DETAIL_COUNT; i++) {
        M_DrawText(&select->details[i]);
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetHighlight(false);
}

static void M_Draw(void)
{
    M_SPELL_SELECT *const select = &m_SpellSelect;
    if (select->state == M_STATE_LISTS) {
        M_DrawLists(select);
    } else if (select->state == M_STATE_CARDS) {
        M_DrawCards(select);
    }
}

// Opens the stage lists, or after a practice the way back to the card
// list.
static RESULT M_Begin(const SCENE from)
{
    M_SPELL_SELECT *const select = &m_SpellSelect;
    memset(select, 0, sizeof(*select));
    for (int32_t i = 0; i < M_TEXT_COUNT; i++) {
        Anm_ClearVm(&select->texts[i]);
    }
    for (int32_t i = 0; i < M_DETAIL_COUNT; i++) {
        Anm_ClearVm(&select->details[i]);
    }
    Anm_ClearVm(&select->fan);
    Anm_ResetVm(&select->fan);
    select->returning = g_Menu->from_practice;
    M_SetState(select, select->returning ? M_STATE_RETURN : M_STATE_LISTS);
    return OK;
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneSpellSelect = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
