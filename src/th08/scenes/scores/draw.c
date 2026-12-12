#include "th08/scenes/scores/draw.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/progress.h"
#include "th08/saves.h"
#include "th08/scenes/scores/state.h"
#include "th08/session.h"
#include "th08/strings.h"

#include "core/base/color.h"

#include <string.h>

#define M_STAGE_NUMBER_COUNT 11

static const STRING m_ShotTypeNames[SCORE_SHOT_COUNT] = {
    STRING_SHOT_TYPE_BARRIER_TEAM, STRING_SHOT_TYPE_MAGIC_TEAM,
    STRING_SHOT_TYPE_SCARLET_TEAM, STRING_SHOT_TYPE_GHOST_TEAM,
    STRING_SHOT_TYPE_REIMU,        STRING_SHOT_TYPE_YUKARI,
    STRING_SHOT_TYPE_MARISA,       STRING_SHOT_TYPE_ALICE,
    STRING_SHOT_TYPE_SAKUYA,       STRING_SHOT_TYPE_REMILIA,
    STRING_SHOT_TYPE_YOUMU,        STRING_SHOT_TYPE_YUYUKO,
};

static const STRING m_DifficultyNames[SCORE_DIFFICULTY_COUNT] = {
    STRING_RESULT_DIFFICULTY_EASY,  STRING_RESULT_DIFFICULTY_NORMAL,
    STRING_RESULT_DIFFICULTY_HARD,  STRING_RESULT_DIFFICULTY_LUNATIC,
    STRING_RESULT_DIFFICULTY_EXTRA,
};

// Marks the difficulty of the last attempt at a spell card.
static const char *const m_DifficultyLetters[SCORE_DIFFICULTY_COUNT] = {
    "E", "N", "H", "L", "-",
};

// Gives the number that the high scores show for each STAGE_NUMBER.
static const int32_t m_StageNumbers[M_STAGE_NUMBER_COUNT] = {
    1, 2, 3, 4, 4, 5, 6, 6, 1, 1, 1,
};

static void M_DrawSprite(const ANM_VM *const vm, const uint32_t part)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(
        (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f }, ANM_VIEW_SCREEN);
    draw.interpolate = true;
    draw.part = part;
    Anm_DrawUnrotated(vm, &draw);
}

// Returns the list of difficulty and shot. The original indexes its lists
// as one array, so a shot past the end of a row reaches into the next
// difficulty. Returns nullptr outside the array.
static const HIGH_SCORE_LIST *M_List(
    const SCORES_BOARD *const board, const int32_t difficulty,
    const int32_t shot)
{
    const int32_t index = difficulty * SCORE_SHOT_COUNT + shot;
    if (index < 0 || index >= SCORE_DIFFICULTY_COUNT * SCORE_SHOT_COUNT) {
        return nullptr;
    }
    return &board->scores[index / SCORE_SHOT_COUNT][index % SCORE_SHOT_COUNT];
}

static void M_AddNameCursor(
    const SCORES_BOARD *const board, const VEC3 pos, const char *const format)
{
    char name[9] = "        ";
    name[Scores_GetNamePosition()] = '_';
    Ascii_AddFormat(pos, format, name);
}

static void M_AddEntry(VEC3 pos, const HIGH_SCORE *const entry)
{
    char name[sizeof(entry->name) + 1] = {};
    memcpy(name, entry->name, sizeof(entry->name));
    const int8_t used = (int8_t)entry->continues_used;
    const int32_t continues = used >= 10 ? 9 : used;
    if (entry->stage < M_STAGE_NUMBER_COUNT) {
        Ascii_AddFormat(
            pos, g_Strings[STRING_RESULT_ENTRY], name, entry->score, continues,
            m_StageNumbers[entry->stage]);
    } else {
        Ascii_AddFormat(
            pos, g_Strings[STRING_RESULT_ENTRY_CLEAR], name, entry->score,
            continues);
    }
    char date[sizeof(entry->date) + 1] = {};
    memcpy(date, entry->date, sizeof(entry->date));
    pos.x += 320.0f;
    Ascii_AddFormat(
        pos, g_Strings[STRING_RESULT_DATE], date, (double)entry->slowdown);
}

static void M_DrawScores(const SCORES_BOARD *const board, VEC3 pos)
{
    pos.y += 18.0f;
    pos.x += 24.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xe0, 0xef));
    Ascii_AddString(pos, g_Strings[STRING_RESULT_HEADER]);
    pos.y += 18.0f;
    const HIGH_SCORE_LIST *const list =
        M_List(board, board->difficulty, board->shot);
    if (list == nullptr) {
        return;
    }
    const bool naming = board->state == SCORES_STATE_NAME_ENTRY;
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list->entries[i];
        if (!naming) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xc0, 0xc0));
        } else if (entry->is_new) {
            Ascii_SetColor(COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff));
        } else {
            Ascii_SetColor(COLOR_ARGB(0xc0, 0xff, 0xc0, 0xc0));
        }
        Ascii_AddFormat(pos, g_Strings[STRING_RESULT_RANK], i + 1);
        pos.x += 48.0f;
        if (naming && entry->is_new) {
            M_AddNameCursor(board, pos, "%8s");
        }
        M_AddEntry(pos, entry);
        pos.y += 18.0f;
        pos.x -= 48.0f;
    }
}

static void M_AddSpellCounts(
    const VEC3 pos, const uint32_t captures, const uint32_t attempts,
    const uint8_t difficulty)
{
    if (attempts == 0) {
        Ascii_AddString(pos, g_Strings[STRING_RESULT_SPELL_NO_COUNTS]);
        return;
    }
    const char *const letter = difficulty < SCORE_DIFFICULTY_COUNT
        ? m_DifficultyLetters[difficulty]
        : "-";
    Ascii_AddFormat(
        pos, g_Strings[STRING_RESULT_SPELL_COUNTS], captures, attempts, letter);
}

static void M_DrawSpellCards(const SCORES_BOARD *const board, VEC3 pos)
{
    ANM_VM header = board->text_sprites[SCORES_SPELL_HEADER_TEXT];
    header.pos = (VEC3) { pos.x + 320.0f, pos.y - 16.0f, pos.z };
    M_DrawSprite(&header, 0x100 + SCORES_SPELL_HEADER_TEXT);
    pos.y += 16.0f;
    const int32_t shot = board->shown_spell_shot;
    const int32_t total = board->spell_list_sizes[board->spell_list];
    for (int32_t i = 0; i < SCORES_SPELL_PAGE_SIZE; i++) {
        const int32_t index = board->spell_page * SCORES_SPELL_PAGE_SIZE + i;
        if (index >= total) {
            break;
        }
        ANM_VM divider = board->divider;
        divider.pos = (VEC3) { pos.x + 320.0f, pos.y + 16.0f, pos.z };
        divider.scale_x = 2.375f;
        M_DrawSprite(&divider, 0x200 + (uint32_t)i);
        if (index >= 0) {
            const int32_t card = board->spell_lists[board->spell_list][index];
            const SPELL_CARD_HISTORY *const history =
                &g_Progress->spell_cards[card];
            ANM_VM text = board->text_sprites[i];
            text.pos = pos;
            if (history->attempts[shot] == 0) {
                Ascii_SetColor(COLOR_ARGB(0xc0, 0xc0, 0xc0, 0xff));
            } else if (history->captures[shot] == 0) {
                Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xa0, 0xa0));
            } else {
                Ascii_SetColor(
                    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff) - (uint32_t)i * 0x80800);
            }
            Ascii_AddFormat(
                pos, g_Strings[STRING_RESULT_SPELL_NUMBER], card + 1);
            text.pos.x += 78.0f;
            M_DrawSprite(&text, 0x100 + (uint32_t)i);
            const VEC3 rate = { pos.x + 446.0f, pos.y, pos.z };
            if (card < SPELL_CARD_FIRST_LAST_WORD) {
                M_AddSpellCounts(
                    rate, history->captures[shot], history->attempts[shot],
                    history->difficulty);
            } else {
                M_AddSpellCounts(
                    rate, history->practice_captures[shot],
                    history->practice_attempts[shot], history->difficulty);
            }
            Ascii_SetColor(COLOR_ARGB(0xff, 0xa0, 0x80, 0x90));
            Ascii_SetScale(0.8f, 0.8f);
            if (history->captures[shot] != 0) {
                Ascii_AddFormat(
                    (VEC3) { pos.x + 424.0f, pos.y - 13.0f, pos.z },
                    g_Strings[STRING_RESULT_MAX_BONUS],
                    history->max_bonus[shot]);
            }
            Ascii_SetScale(1.0f, 1.0f);
        }
        if (!board->spell_rows_sliding) {
            pos.y += 33.0f;
        } else if (board->frame < 10) {
            pos.y += (float)((10 - board->frame) * 33 / 10);
        } else {
            pos.y += (float)((board->frame - 10) * 33 / 10);
        }
    }
}

static void M_DrawAlphabet(const SCORES_BOARD *const board)
{
    VEC3 pos = { 160.0f, 356.0f, 0.0f };
    for (int32_t row = 0; row < 6; row++) {
        int32_t column = 0;
        for (column = 0; column < 16; column++) {
            const int32_t index = row * 16 + column;
            float shift = 0.0f;
            if (board->char_index == index) {
                Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0xc0));
                float scale = 0.0f;
                if (board->frame % 64 < 32) {
                    scale = 0.8f * (float)(board->frame % 32) / 32.0f + 1.2f;
                } else {
                    scale = 2.0f - 0.8f * (float)(board->frame % 32) / 32.0f;
                }
                Ascii_SetScale(scale, scale);
                shift = -(scale - 1.0f) * 8.0f;
            } else {
                Ascii_SetColor(COLOR_ARGB(0xc0, 0xc0, 0xc0, 0xc0));
                Ascii_SetScale(1.0f, 1.0f);
            }
            char glyph[2] = { g_ScoresNameAlphabet[index], 0 };
            if (row == 5 && column == 14) {
                glyph[0] = (char)0x80;
            } else if (row == 5 && column == 15) {
                glyph[0] = (char)0x81;
            }
            Ascii_AddString(
                (VEC3) { pos.x + shift, pos.y + shift, pos.z }, glyph);
            pos.x += 20.0f;
        }
        pos.x -= (float)(column * 20);
        pos.y += 18.0f;
    }
}

static void M_DrawSlots(const SCORES_BOARD *const board)
{
    for (int32_t i = 0; i < 6; i++) {
        M_DrawSprite(
            &board->sprites[SCORES_SLOT_FRAME_SPRITE + i], 0x300 + (uint32_t)i);
    }
    Ascii_AddString(
        board->sprites[SCORES_SLOT_HEADER_SPRITE].pos,
        g_Strings[STRING_REPLAY_SAVE_HEADER]);
    const int32_t shot = g_Session->run.shot_index;
    char name[sizeof(board->name) + 1] = {};
    memcpy(name, board->name, sizeof(board->name));
    char date[sizeof(board->replay_date) + 1] = {};
    memcpy(date, board->replay_date, sizeof(board->replay_date));
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        const VEC3 pos = board->sprites[SCORES_SLOT_SPRITE + i].pos;
        Ascii_SetColor(
            i == board->replay_slot //
                ? COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
                : COLOR_ARGB(0xff, 0x80, 0x80, 0x80));
        const SAVED_REPLAY *const slot = &board->slots[i];
        if (board->state == SCORES_STATE_REPLAY_NAME) {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1, name, date,
                g_Strings[m_ShotTypeNames[shot]], board->replay_score);
            Ascii_SetColor(COLOR_ARGB(0xff, 0xf0, 0xf0, 0xff));
            M_AddNameCursor(board, pos, g_Strings[STRING_REPLAY_SAVE_CURSOR]);
        } else if (!slot->valid) {
            Ascii_AddFormat(pos, g_Strings[STRING_REPLAY_SAVE_EMPTY], i + 1);
        } else {
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1,
                slot->summary.name, slot->summary.date,
                g_Strings[m_ShotTypeNames[slot->summary.shot]],
                slot->summary.score);
        }
    }
}

static void M_DrawStatistics(void)
{
    const ANM_VM *const panel =
        &g_ScoresBoard->sprites[SCORES_STATISTICS_SPRITE];
    Ascii_SetColor(panel->color);
    const float frames = (float)g_Session->run.progress_frames;
    const bool extra = g_Session->run.difficulty >= DIFFICULTY_EXTRA;
    float progress = extra ? frames / 80000.0f : frames / 195559.0f;
    const float glyph = (float)g_AsciiText->glyph_width;
    VEC3 pos = panel->pos;
    pos.x += 210.0f;
    pos.y += 32.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->score.shown);
    pos.x += glyph * 9.0f;
    const int32_t continues = g_Session->stats.continues_used;
    Ascii_AddFormat(pos, "%1d", continues >= 10 ? 9 : continues);
    pos.x -= glyph * 9.0f;
    pos.y += 22.0f;
    Ascii_AddString(
        pos, g_Strings[m_DifficultyNames[g_Session->run.difficulty]]);
    pos.x += glyph;
    pos.y += 22.0f;
    if (!g_Session->run.game_cleared) {
        if (progress >= 1.0f) {
            progress = 0.99f;
        }
        Ascii_AddFormat(pos, "    %3.2f%%", (double)(progress * 100.0f));
    } else {
        Ascii_AddString(pos, "      100%");
    }
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", continues);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", (int32_t)g_Session->stats.deaths);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", (int32_t)g_Session->stats.bombs_used);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "%9d", g_Session->stats.spell_cards_captured);
    pos.y += 22.0f;
    Ascii_AddFormat(pos, "    %3.2f%%", (double)Scores_GetSlowdown());
    Ascii_SetColor(COLOR_WHITE);
}

void Scores_Draw(void)
{
    const SCORES_BOARD *const board = g_ScoresBoard;
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    for (int32_t i = 0; i < SCORES_SPRITE_COUNT; i++) {
        ANM_VM sprite = board->sprites[i];
        sprite.pos = Vec3_Add(sprite.pos, sprite.pos_offset);
        M_DrawSprite(&sprite, (uint32_t)i);
    }
    const ANM_VM *const panel = &board->sprites[SCORES_PANEL_SPRITE];
    if (panel->pos.x < 640.0f) {
        if (board->state != SCORES_STATE_SPELL_CARDS) {
            M_DrawScores(board, panel->pos);
        } else {
            M_DrawSpellCards(board, panel->pos);
        }
    }
    if (board->state == SCORES_STATE_NAME_ENTRY
        || board->state == SCORES_STATE_REPLAY_NAME) {
        M_DrawAlphabet(board);
    }
    Ascii_SetScale(1.0f, 1.0f);
    if (board->state >= SCORES_STATE_REPLAY_PROMPT
        && board->state <= SCORES_STATE_REPLAY_OVERWRITE) {
        M_DrawSlots(board);
    }
    Ascii_SetColor(COLOR_WHITE);
    if (board->state == SCORES_STATE_STATISTICS
        || board->state == SCORES_STATE_STATISTICS_LEAVE) {
        M_DrawStatistics();
    }
    if (board->state >= SCORES_STATE_PLAY_STATS_OPEN) {
        for (int32_t i = 0; i < SCORES_STATS_TEXT_COUNT; i++) {
            M_DrawSprite(&board->text_sprites[i], 0x100 + (uint32_t)i);
        }
    }
}
