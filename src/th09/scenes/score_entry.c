#include "th09/scenes/score_entry.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/buttons.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/replay.h"
#include "th09/saves.h"
#include "th09/scenes/scores.h"
#include "th09/session.h"
#include "th09/sound.h"
#include "th09/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

#define M_NAME_END 0x5f
#define M_NAME_SPACE 0x5e
#define M_NAME_UNUSED 0x5d
#define M_MATCH_SPRITES 3
#define M_SCORE_FADE_FRAMES 30

typedef enum {
    M_SCORE_ENTER,
    M_SCORE_NAME,
    M_SAVE_SETUP,
    M_SAVE_ENTER,
    M_SAVE_PROMPT,
    M_SAVE_SLOTS,
    M_SAVE_OVERWRITE,
    M_SAVE_NAME,
    M_MATCH_MENU,
    M_MATCH_CLOSE,
} M_STATE;

typedef struct {
    M_STATE state;
    int32_t frames;
    int32_t lockout;
    int32_t cursor;
    int32_t name_cursor;
    int32_t rank;
    int32_t character;
    int32_t difficulty;
    int32_t slot;
    uint8_t name[9];
    bool over_gameplay;
    bool keep_recording;
    int32_t match_choice;
    ANM_VM match_sprites[M_MATCH_SPRITES];
} M_ENTRY;

static M_ENTRY m_Entry;
static CHAIN_ELEM m_MatchDraw;
static const char m_Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ.,:;_@abcdefghijklmnopqrstuvwxyz+-/"
    "*=%0123456789#!?'\"$(){}[]<>&\\|~^ --";

static void M_SetState(const M_STATE state)
{
    m_Entry.state = state;
    m_Entry.frames = 0;
    m_Entry.lockout = 0;
}

static void M_Close(void)
{
    Menu_SetReturn(MENU_RETURN_MENU, 0);
    Scene_Notify(SCENE_EVENT_DONE);
}

static CHAIN_STATUS M_Fail(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Menu_SetReturn(MENU_RETURN_LEAVE, 0);
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_CONTINUE;
}

static void M_Choices(const int32_t first, const int32_t interrupt)
{
    Menu_Interrupt((int16_t)interrupt);
    Menu_StepSprites();
    Menu_ShowChoice(first, 2, m_Entry.cursor);
}

static void M_StartSlots(void)
{
    m_Entry.state = M_SAVE_SLOTS;
    m_Entry.lockout = 0;
    m_Entry.cursor = 0;
    Menu_Interrupt(22);
    Menu_StepSprites();
    Saves_RequestReplayScan();
}

static void M_CopyLastName(void)
{
    memcpy(m_Entry.name, g_Progress->last_name.name, 8);
    m_Entry.name[8] = 0;
}

static RESULT M_StartSave(void)
{
    m_Entry.frames = 0;
    if (g_Session->run.continued) {
        M_Close();
        return OK;
    }
    MUST(Anm_LoadSurface(0, "title/replay00.png"));
    M_CopyLastName();
    m_Entry.cursor = 0;
    m_Entry.name_cursor = 0;
    if (g_Session->run.mode == SESSION_MODE_MATCH) {
        M_StartSlots();
    } else {
        M_SetState(M_SAVE_ENTER);
        M_Choices(0x7d, 19);
    }
    return OK;
}

static RESULT M_StartScore(void)
{
    Sound_StopMusic();
    MUST(Anm_LoadSurface(0, "title/result00.png"));
    Menu_StartSprites();
    Menu_HideHelp();
    Menu_Interrupt(16);
    Menu_StepSprites();
    if (g_Session->run.mode == SESSION_MODE_MATCH) {
        M_SetState(M_SAVE_SETUP);
        return OK;
    }
    m_Entry.character = g_Session->run.characters[SIDE_P1];
    m_Entry.difficulty = g_Session->run.difficulty;
    HIGH_SCORE score = {
        .magic = HIGH_SCORE_MAGIC,
        .size = sizeof(HIGH_SCORE),
        .size2 = sizeof(HIGH_SCORE),
        .version = 2,
        .score = g_Session->sides[SIDE_P1].score.value,
        .character = (uint8_t)m_Entry.character,
        .difficulty = (uint8_t)m_Entry.difficulty,
        .continues_used = g_Session->sides[SIDE_P1].continues_used,
    };
    memcpy(score.date, Saves_GetDate(), 9);
    m_Entry.rank = Progress_InsertHighScore(&score);
    M_CopyLastName();
    if (m_Entry.rank < HIGH_SCORE_LIST_SIZE) {
        Progress_SetHighScoreName(
            m_Entry.character, m_Entry.difficulty, m_Entry.rank, m_Entry.name);
    }
    for (int32_t i = 0; i < SCORE_CHARACTER_COUNT; i++) {
        ANM_VM *const vm = Menu_GetSprite(0x3c + i * 2);
        Anm_SetSprite(vm, vm->base_sprite + (i == m_Entry.character ? 0 : 1));
        vm->pending_interrupt = i == m_Entry.character ? 17 : 18;
    }
    m_Entry.cursor = M_NAME_END;
    return OK;
}

static void M_MoveName(const int32_t dx, const int32_t dy)
{
    const int32_t row = m_Entry.cursor / 16;
    const int32_t col = m_Entry.cursor % 16;
    m_Entry.cursor = ((row + dy + 6) % 6) * 16 + (col + dx + 16) % 16;
    if (m_Entry.cursor == M_NAME_UNUSED) {
        m_Entry.cursor += dy < 0 ? -16 : dy > 0 ? -80 : dx;
    }
    Sound_PlayEffect(SOUND_EFFECT_SELECT);
    m_Entry.frames = 0;
}

static void M_MoveNameCursor(void)
{
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_up)) {
        M_MoveName(0, -1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_down)) {
        M_MoveName(0, 1);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_left)) {
        M_MoveName(-1, 0);
    }
    if (Buttons_IsRepeated(SIDE_SHARED, BUTTONS_MASK_right)) {
        M_MoveName(1, 0);
    }
}

static void M_Backspace(void)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    if (m_Entry.name_cursor == 7 && m_Entry.name[7] != ' ') {
        m_Entry.name[7] = ' ';
    } else if (m_Entry.name_cursor > 0) {
        m_Entry.name[--m_Entry.name_cursor] = ' ';
    } else if (m_Entry.state == M_SAVE_NAME) {
        M_StartSlots();
    }
    m_Entry.frames = 0;
}

static RESULT M_SaveReplay(void)
{
    char *name = nullptr;
    MUST(Cp932_DecodeText(
        (const char *)m_Entry.name, strlen((const char *)m_Entry.name), &name));
    char *const path = Saves_GetSlotPath(m_Entry.slot);
    const RESULT result = Replay_Save(path, name);
    Mem_Free(path);
    Mem_Free(name);
    MUST(result);
    Progress_SetLastName(m_Entry.name);
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_Close();
    return OK;
}

static RESULT M_EditName(const bool replay)
{
    if (replay || m_Entry.rank < HIGH_SCORE_LIST_SIZE) {
        M_MoveNameCursor();
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        if (m_Entry.cursor == M_NAME_END) {
            if (replay) {
                return M_SaveReplay();
            }
            // SaveScoreDat precedes copying the edited name to LAST_NAME.
            Progress_Save();
            if (m_Entry.rank < HIGH_SCORE_LIST_SIZE) {
                Progress_SetLastName(m_Entry.name);
            }
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            M_SetState(M_SAVE_SETUP);
            return OK;
        }
        m_Entry.name[m_Entry.name_cursor] = m_Entry.cursor == M_NAME_SPACE
            ? ' '
            : (uint8_t)m_Alphabet[m_Entry.cursor];
        Sound_PlayEffect(SOUND_EFFECT_OK);
        if (m_Entry.name_cursor < 7) {
            m_Entry.name_cursor++;
        } else {
            m_Entry.cursor = M_NAME_END;
        }
        m_Entry.frames = 0;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        M_Backspace();
    }
    if (!replay && m_Entry.rank < HIGH_SCORE_LIST_SIZE) {
        Progress_SetHighScoreName(
            m_Entry.character, m_Entry.difficulty, m_Entry.rank, m_Entry.name);
    }
    return OK;
}

static void M_UpdatePrompt(void)
{
    if (Menu_MoveCursorLR(&m_Entry.cursor, 2) != 0) {
        Menu_ShowChoice(0x7d, 2, m_Entry.cursor);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        if (m_Entry.cursor == 0) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            m_Entry.cursor = 1;
            Menu_ShowChoice(0x7d, 2, m_Entry.cursor);
            return;
        }
        M_Close();
    } else if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        if (m_Entry.cursor == 1) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            M_Close();
        } else {
            M_StartSlots();
        }
    }
}

static void M_UpdateSlots(void)
{
    if (m_Entry.lockout < 6) {
        return;
    }
    Menu_MoveCursor(&m_Entry.cursor, SAVED_REPLAY_SLOT_COUNT);
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        m_Entry.state = M_SAVE_PROMPT;
        m_Entry.lockout = 0;
        m_Entry.cursor = 0;
        M_Choices(0x7d, 19);
    } else if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        m_Entry.slot = m_Entry.cursor;
        M_CopyLastName();
        m_Entry.lockout = 0;
        if (Saves_GetSlot(m_Entry.slot)->valid) {
            m_Entry.state = M_SAVE_OVERWRITE;
            m_Entry.cursor = 0;
            M_Choices(0x81, 21);
        } else {
            m_Entry.state = M_SAVE_NAME;
            m_Entry.cursor = M_NAME_END;
            Menu_Interrupt(23);
            Menu_StepSprites();
        }
    }
}

static void M_UpdateOverwrite(void)
{
    if (m_Entry.lockout < 10) {
        return;
    }
    if (Menu_MoveCursorLR(&m_Entry.cursor, 2) != 0) {
        Menu_ShowChoice(0x81, 2, m_Entry.cursor);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)
        || (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)
            && m_Entry.cursor == 1)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        m_Entry.state = M_SAVE_SLOTS;
        m_Entry.cursor = 0;
        Menu_Interrupt(22);
        Menu_StepSprites();
    } else if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        m_Entry.state = M_SAVE_NAME;
        m_Entry.cursor = M_NAME_END;
        Menu_Interrupt(23);
        Menu_StepSprites();
    }
}

static void M_UpdateMatch(void)
{
    // Marks the cursor's item before reading the buttons, so a move shows
    // on the next frame.
    if (m_Entry.state == M_MATCH_MENU) {
        for (int32_t i = 0; i < M_MATCH_SPRITES; i++) {
            ANM_VM *const vm = &m_Entry.match_sprites[i];
            const bool chosen = i == m_Entry.cursor;
            vm->color = chosen ? COLOR_WHITE : 0xff505050;
            vm->pos_offset = chosen ? (VEC3) { -4.0f, -4.0f, 0.0f } : (VEC3) {};
        }
    }
    if (m_Entry.state == M_MATCH_MENU && m_Entry.frames >= 4) {
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_up)) {
            m_Entry.cursor = (m_Entry.cursor + 2) % 3;
            Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_down)) {
            m_Entry.cursor = (m_Entry.cursor + 1) % 3;
            Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
        }
        if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
            m_Entry.match_choice = m_Entry.cursor;
            M_SetState(M_MATCH_CLOSE);
            for (int32_t i = 0; i < M_MATCH_SPRITES; i++) {
                m_Entry.match_sprites[i].pending_interrupt = 2;
            }
        }
    } else if (m_Entry.state == M_MATCH_CLOSE && m_Entry.frames >= 20) {
        SCENE_EVENT event = SCENE_EVENT_SCORE_ENTRY;
        if (m_Entry.match_choice == 0) {
            event = SCENE_EVENT_RESTART;
        } else if (m_Entry.match_choice == 1) {
            event = SCENE_EVENT_DONE;
        }
        m_Entry.keep_recording = m_Entry.match_choice == 2;
        Scene_Notify(SCENE_EVENT_DONE);
        Scene_Notify(event);
        return;
    }
    for (int32_t i = 0; i < M_MATCH_SPRITES; i++) {
        Anm_Step(&m_Entry.match_sprites[i]);
    }
}

static CHAIN_STATUS M_DrawMatch(void *const arg)
{
    const ANM_DRAW draw = Anm_GetScreenDraw();
    for (int32_t i = 0; i < M_MATCH_SPRITES; i++) {
        Anm_DrawUnrotated(&m_Entry.match_sprites[i], &draw);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Step(void)
{
    RESULT result = OK;
    switch (m_Entry.state) {
    case M_SCORE_ENTER:
        if (m_Entry.lockout == 0) {
            result = M_StartScore();
        }
        if (m_Entry.state == M_SCORE_ENTER && m_Entry.lockout == 8) {
            m_Entry.state = M_SCORE_NAME;
        }
        break;
    case M_SCORE_NAME:
        result = M_EditName(false);
        break;
    case M_SAVE_SETUP:
        result = M_StartSave();
        break;
    case M_SAVE_ENTER:
        if (m_Entry.lockout == 8) {
            m_Entry.state = M_SAVE_PROMPT;
        }
        break;
    case M_SAVE_PROMPT:
        M_UpdatePrompt();
        break;
    case M_SAVE_SLOTS:
        M_UpdateSlots();
        break;
    case M_SAVE_OVERWRITE:
        M_UpdateOverwrite();
        break;
    case M_SAVE_NAME:
        if (m_Entry.lockout >= 10) {
            result = M_EditName(true);
        }
        break;
    case M_MATCH_MENU:
    case M_MATCH_CLOSE:
        M_UpdateMatch();
        break;
    }
    MUST(result);
    m_Entry.frames++;
    m_Entry.lockout++;
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    const RESULT result = M_Step();
    return IS_OK(result) ? CHAIN_CONTINUE : M_Fail(result);
}

static void M_DrawAlphabet(const float x, const float y)
{
    for (int32_t i = 0; i < 96; i++) {
        const bool chosen = m_Entry.cursor == i;
        const int32_t phase = m_Entry.frames % 64;
        float scale = 1.0f;
        if (chosen) {
            scale = phase < 32 //
                ? (float)phase * 0.025f + 1.2f
                : 2.0f - (float)(phase % 32) * 0.025f;
        }
        const float offset = chosen ? (scale - 1.0f) * -8.0f : 0.0f;
        Ascii_SetColor(chosen ? 0xffffffc0 : 0xc0c0c0c0);
        Ascii_SetScale(scale, scale);
        char glyph = m_Alphabet[i];
        if (i == M_NAME_SPACE) {
            glyph = 0x7f;
        } else if (i == M_NAME_END) {
            glyph = (char)0x80;
        }
        const char text[2] = { glyph, 0 };
        Ascii_AddString(
            (VEC3) {
                x + (float)(i % 16 + 1) * 12.0f + offset,
                y + (float)(i / 16) * 16.0f + offset,
                0.0f,
            },
            text);
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetScale(1.0f, 1.0f);
}

static void M_Draw(void)
{
    if (m_Entry.over_gameplay) {
        return;
    }
    if (m_Entry.state == M_SCORE_ENTER || m_Entry.state == M_SCORE_NAME) {
        Scores_DrawTables(
            m_Entry.character, m_Entry.lockout, m_Entry.difficulty,
            m_Entry.rank);
        if (m_Entry.rank < HIGH_SCORE_LIST_SIZE) {
            const float x = m_Entry.difficulty % 2 == 0 ? 102.0f : 358.0f;
            const float y = 80.0f + (float)(m_Entry.difficulty / 2) * 112.0f;
            const uint32_t alpha = m_Entry.lockout < M_SCORE_FADE_FRAMES
                ? (uint32_t)(m_Entry.lockout * 255 / M_SCORE_FADE_FRAMES)
                : 255;
            Ascii_SetColor((alpha << 24) | 0xfff0ef);
            Ascii_AddString(
                (VEC3) {
                    x + (float)(m_Entry.name_cursor + 4) * 9.0f,
                    y + (float)(m_Entry.rank + 1) * 16.0f,
                    0.0f,
                },
                "_");
            if (m_Entry.state == M_SCORE_NAME) {
                M_DrawAlphabet(348.0f, 336.0f);
            }
        }
    } else if (m_Entry.state == M_SAVE_SLOTS) {
        VEC3 pos = { 32.0f, 90.0f, 0.0f };
        for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
            const SAVED_REPLAY *const replay = Saves_GetSlot(i);
            Ascii_SetColor(i == m_Entry.cursor ? COLOR_WHITE : 0xff808080);
            Ascii_AddFormat(
                pos, g_Strings[STRING_REPLAY_SAVE_SLOT], i + 1,
                replay->valid ? replay->summary.name : "--------",
                replay->valid ? replay->summary.date : "--/--/--");
            pos.y += 13.0f;
        }
    } else if (
        m_Entry.state == M_SAVE_OVERWRITE || m_Entry.state == M_SAVE_NAME) {
        VEC3 pos = { 32.0f, (float)m_Entry.slot * 13.0f + 90.0f, 0.0f };
        if (m_Entry.lockout < 10) {
            const float t = (float)m_Entry.lockout * 0.1f;
            pos.x += (224.0f - pos.x) * t;
            pos.y += (224.0f - pos.y) * t;
        } else {
            pos.x = 224.0f;
            pos.y = 224.0f;
        }
        Ascii_AddFormat(
            pos, g_Strings[STRING_REPLAY_SAVE_SLOT], m_Entry.slot + 1,
            (const char *)m_Entry.name, Saves_GetDate());
        pos.x += (float)(m_Entry.name_cursor + 6) * 9.0f;
        Ascii_AddString(pos, "_");
        if (m_Entry.state == M_SAVE_NAME) {
            M_DrawAlphabet(224.0f, 320.0f);
        }
    }
    Ascii_SetColor(COLOR_WHITE);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Entry, 0, sizeof(m_Entry));
    m_Entry.over_gameplay = from == SCENE_GAMEPLAY;
    if (m_Entry.over_gameplay) {
        m_Entry.state = M_MATCH_MENU;
        Session_SetPaused(true);
        for (int32_t i = 0; i < M_MATCH_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&m_Entry.match_sprites[i], 0xd + i);
            m_Entry.match_sprites[i].pending_interrupt = 1;
        }
        Chain_InitElem(&m_MatchDraw, M_DrawMatch, nullptr);
        return Chain_AddDraw(&m_MatchDraw, 0x22);
    }
    // The title opens this scene in its calc at priority 4. Its own
    // element, at priority 1, starts running from the next calc.
    return M_Step();
}

static void M_End(const SCENE to)
{
    if (m_Entry.over_gameplay) {
        Chain_Remove(&m_MatchDraw);
    }
    if (!m_Entry.keep_recording) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = 1,
    .draw_priority = 0,
};
