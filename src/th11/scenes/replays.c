#include "th11/scenes/replays.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/menu.h"
#include "th11/saves.h"
#include "th11/scenes/title.h"
#include "th11/screen_effect.h"
#include "th11/sound.h"

#include "core/base/color.h"

#include <string.h>

#define M_ROWS 25
#define M_STAGES 7
#define M_FRAME_SCRIPT 92
#define M_BACKDROP_SCRIPT 99
#define M_LAYER 22
#define M_LOADING_SCRIPT 16

typedef enum {
    M_PHASE_INIT,
    M_PHASE_OPEN,
    M_PHASE_SLOTS,
    M_PHASE_LAUNCH,
    M_PHASE_STAGES,
    M_PHASE_CLOSE,
} M_PHASE;

typedef struct {
    ANM_ID footer;
    int32_t picked;
    int32_t stage;
} M_REPLAYS;

static M_REPLAYS m_Replays;
static int32_t m_LastSlot;

static const char *const m_Characters[] = {
    "ReimuA ", "ReimuB ", "ReimuC ", "MarisaA", "MarisaB", "MarisaC",
};

static const char *const m_Difficulties[] = {
    "Easy   ", "Normal ", "Hard   ", "Lunatic", "Extra  ",
};

static const char *const m_Stages[] = {
    "test   ", "Stage 1", "Stage 2", "Stage 3", "Stage 4",
    "Stage 5", "Stage 6", "Extra  ", "Clear  ", "ExClear",
};

static const char *const m_StageLabels[] = {
    "tst", "St1", "St2", "St3", "St4", "St5", "St6", "Ex ", "All", "ExA",
};

static const char *const m_Formats[] = {
    "No.%.2d %s %.2d/%.2d/%.2d %.2d:%.2d %s %s %s %2.1f%%",
    "No.%.2d -------- --/--/-- --:-- ------- ------- --- ---%%",
    "%s  %s %.2d/%.2d/%.2d %.2d:%.2d %s %s %s %2.1f%%",
    "User  -------- --/--/-- --:-- ------- ------- --- ---%%",
};

static int32_t M_Selected(const MENU_CURSOR_KIND cursor)
{
    return g_Menu->cursors[cursor].selection;
}

static bool M_Move(
    const MENU_CURSOR_KIND cursor, const uint32_t previous, const uint32_t next)
{
    const int32_t old = M_Selected(cursor);
    if (Buttons_IsRepeated(previous)) {
        Menu_MoveCursorBy(cursor, -1);
    }
    if (Buttons_IsRepeated(next)) {
        Menu_MoveCursorBy(cursor, 1);
    }
    return old != M_Selected(cursor);
}

static void M_Open(void)
{
    Menu_SetCount(MENU_CURSOR_PRIMARY, M_ROWS);
    Menu_Select(MENU_CURSOR_PRIMARY, m_LastSlot % M_ROWS);
    Menu_SetCount(MENU_CURSOR_TERTIARY, 3);
    Menu_Select(MENU_CURSOR_TERTIARY, m_LastSlot / M_ROWS);
    Menu_SetClamp(MENU_CURSOR_TERTIARY, false);
    m_LastSlot = 0;
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Replays.footer =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, 18, M_LAYER);
    }
    Menu_Spawn(M_BACKDROP_SCRIPT);
    Menu_SetPhase(M_PHASE_OPEN);
    Saves_RequestReplayScan();
}

static void M_UpdateSlots(void)
{
    const bool row_changed =
        M_Move(MENU_CURSOR_PRIMARY, BUTTONS_MASK_up, BUTTONS_MASK_down);
    const bool group_changed =
        M_Move(MENU_CURSOR_TERTIARY, BUTTONS_MASK_left, BUTTONS_MASK_right);
    if (group_changed) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (row_changed) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Menu_SetPhase(M_PHASE_CLOSE);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        return;
    }
    const int32_t slot = M_Selected(MENU_CURSOR_TERTIARY) * M_ROWS
        + M_Selected(MENU_CURSOR_PRIMARY);
    const SAVED_REPLAY *const entry = Saves_GetSlot(slot);
    if (!Buttons_IsPressed(BUTTONS_MASK_ok) || entry == nullptr
        || !entry->valid) {
        return;
    }
    m_Replays.picked = slot;
    Menu_SetPhase(M_PHASE_STAGES);
    Menu_Push(MENU_CURSOR_PRIMARY);
    Sound_PlayEffect(SOUND_EFFECT_OK);
    Menu_SetCount(MENU_CURSOR_PRIMARY, M_STAGES);
    Menu_Select(MENU_CURSOR_PRIMARY, 0);
    for (int32_t stage = 1; stage <= M_STAGES; stage++) {
        if (!entry->summary.stages[stage]) {
            Menu_Disable(MENU_CURSOR_PRIMARY, stage - 1);
        }
    }
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
    Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
}

static void M_UpdateStages(void)
{
    if (g_Menu->timer.current < 15) {
        return;
    }
    if (M_Move(MENU_CURSOR_PRIMARY, BUTTONS_MASK_up, BUTTONS_MASK_down)) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        Menu_Pop(MENU_CURSOR_PRIMARY);
        Menu_SetCount(MENU_CURSOR_PRIMARY, M_ROWS);
        Menu_SetPhase(M_PHASE_SLOTS);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        return;
    }
    const SAVED_REPLAY *const entry = Saves_GetSlot(m_Replays.picked);
    const int32_t stage = M_Selected(MENU_CURSOR_PRIMARY) + 1;
    if (Buttons_IsPressed(BUTTONS_MASK_ok) && entry != nullptr && entry->valid
        && stage >= 1 && stage <= M_STAGES && entry->summary.stages[stage]) {
        m_Replays.stage = stage;
        Menu_SetPhase(M_PHASE_LAUNCH);
    }
}

static void M_Launch(void)
{
    const SAVED_REPLAY *const entry = Saves_GetSlot(m_Replays.picked);
    if (entry == nullptr || !entry->valid
        || !entry->summary.stages[m_Replays.stage]) {
        return;
    }
    Menu_SetScreen(MENU_SCREEN_LEAVE);
    Sound_FadeOutMusic(6.0f);
    SCENE_EVENT_START_ARGS args = {};
    args.kind = SCENE_EVENT_START_REPLAY;
    args.stage = m_Replays.stage;
    args.character = entry->summary.character;
    args.partner = entry->summary.partner;
    args.difficulty = entry->summary.difficulty;
    memcpy(args.replay_path, entry->path, sizeof(args.replay_path));
    MENU_CHOICES choices = *g_MenuChoices;
    choices.character = args.character;
    choices.partner = args.partner;
    choices.difficulty = args.difficulty;
    Menu_SetChoices(&choices);
    m_LastSlot = m_Replays.picked;
    Title_SetReplayReturn();
    Scene_NotifyWith(SCENE_EVENT_START, &args, sizeof(args));
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    Title_UpdateTimers();
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_INIT:
        M_Open();
        break;
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 6) {
            Menu_SetPhase(M_PHASE_SLOTS);
        }
        break;
    case M_PHASE_SLOTS:
        M_UpdateSlots();
        break;
    case M_PHASE_STAGES:
        M_UpdateStages();
        break;
    case M_PHASE_LAUNCH:
        if (g_Menu->timer.current == 2) {
            const VEC3 loading_pos = { 480.0f, 392.0f, 0.0f };
            ScreenEffect_FadeOut(57, 32, 0);
            Ascii_StartLoadingSprite(M_LOADING_SCRIPT, loading_pos);
        }
        if (g_Menu->timer.current >= 32 && Saves_AreReplaysReady()) {
            M_Launch();
        }
        break;
    case M_PHASE_CLOSE:
        if (g_Menu->timer.current >= 6 && Saves_AreReplaysReady()) {
            Menu_Release(M_BACKDROP_SCRIPT);
            Menu_Release(M_FRAME_SCRIPT);
            Anm_Interrupt(m_Replays.footer, 1);
            m_Replays.footer = 0;
            Menu_SetScreen(MENU_SCREEN_MAIN);
            Menu_Pop(MENU_CURSOR_PRIMARY);
            Scene_Notify(SCENE_EVENT_DONE);
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

static void M_DrawHeader(const int32_t slot, const VEC3 pos)
{
    const SAVED_REPLAY *const entry = Saves_GetSlot(slot);
    const bool user = slot >= M_ROWS;
    if (entry == nullptr || !entry->valid) {
        Ascii_AddFormat(pos, m_Formats[user ? 3 : 1], slot + 1);
        return;
    }
    const REPLAY_SUMMARY *const summary = &entry->summary;
    const REPLAY_CALENDAR *const date = &entry->calendar;
    const char *const character =
        m_Characters[summary->character * 3 + summary->partner];
    const char *const difficulty = m_Difficulties[summary->difficulty];
    const char *const stage = m_StageLabels[summary->last_stage];
    if (!date->valid) {
        if (user) {
            Ascii_AddFormat(
                pos, "%s  %s --/--/-- --:-- %s %s %s %2.1f%%",
                entry->user_label, entry->display_name, character, difficulty,
                stage, (double)summary->slowdown);
        } else {
            Ascii_AddFormat(
                pos, "No.%.2d %s --/--/-- --:-- %s %s %s %2.1f%%", slot + 1,
                entry->display_name, character, difficulty, stage,
                (double)summary->slowdown);
        }
    } else if (user) {
        Ascii_AddFormat(
            pos, m_Formats[2], entry->user_label, entry->display_name,
            date->year, date->month, date->day, date->hour, date->minute,
            character, difficulty, stage, (double)summary->slowdown);
    } else {
        Ascii_AddFormat(
            pos, m_Formats[0], slot + 1, entry->display_name, date->year,
            date->month, date->day, date->hour, date->minute, character,
            difficulty, stage, (double)summary->slowdown);
    }
}

static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAYS
        || (g_Menu->phase != M_PHASE_SLOTS
            && g_Menu->phase != M_PHASE_STAGES)) {
        return;
    }
    Ascii_SetShadow(true);
    Ascii_SetFont(ASCII_FONT_NORMAL);
    VEC3 pos = { 58, 80, 0 };
    const int32_t selected = M_Selected(MENU_CURSOR_PRIMARY);
    if (g_Menu->phase == M_PHASE_SLOTS) {
        const int32_t first = M_Selected(MENU_CURSOR_TERTIARY) * M_ROWS;
        for (int32_t row = 0; row < M_ROWS; row++) {
            Ascii_SetColor(row == selected ? 0xffffff00 : 0xff808080);
            M_DrawHeader(first + row, pos);
            pos.y += 15;
        }
    } else {
        Ascii_SetColor(COLOR_WHITE);
        if (g_Menu->timer.current < 10) {
            pos.y = (float)(80.0
                            + (m_Replays.picked % M_ROWS * 15)
                                * (10.0 - g_Menu->timer.elapsed) / 10.0);
        }
        M_DrawHeader(m_Replays.picked, pos);
        const SAVED_REPLAY *const entry = Saves_GetSlot(m_Replays.picked);
        if (g_Menu->timer.current >= 10 && entry != nullptr && entry->valid) {
            pos.x = 220;
            pos.y = 128;
            for (int32_t stage = 1; stage <= M_STAGES; stage++) {
                Ascii_SetColor(stage - 1 == selected ? 0xffffff00 : 0xff808080);
                if (entry->summary.stages[stage]) {
                    Ascii_AddFormat(
                        pos, "%s  %.8d%d", m_Stages[stage],
                        entry->summary.stage_scores[stage],
                        entry->summary.stage_score_digits[stage]);
                } else {
                    Ascii_AddFormat(pos, "%s  ---------", m_Stages[stage]);
                }
                pos.y += 18;
            }
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetShadow(false);
}

static void M_End(const SCENE next)
{
    if (next != SCENE_NONE) {
        Anm_Interrupt(m_Replays.footer, 1);
        m_Replays.footer = 0;
    }
}

const SCENE_STRATEGY g_SceneReplays = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = 6,
    .draw_priority = 54,
};

void Replays_Reset(void)
{
    m_LastSlot = 0;
}
