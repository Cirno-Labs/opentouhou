#include "th02/scenes/high_scores.h"

#include "th02/assets/loaders/saves.h"
#include "th02/assets/state.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/high_scores.h"
#include "th02/input.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/strings.h"
#include "th02/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    uint16_t wait_frames;
    bool done;
} HIGH_SCORES_VIEW_EVENTS;

typedef enum {
    HIGH_SCORES_VIEW_POLL,
    HIGH_SCORES_VIEW_FLIP,
    HIGH_SCORES_VIEW_EXIT,
    HIGH_SCORES_VIEW_HOLD,
    HIGH_SCORES_VIEW_DONE,
} HIGH_SCORES_VIEW_PHASE;

typedef struct {
    const HIGH_SCORES_ASSETS *assets;
    HIGH_SCORES_VIEW_PHASE phase;
    int16_t frame;
    uint16_t duration;
    uint8_t visible_page;
    bool input_allowed;
} HIGH_SCORES_VIEWER;

static HIGH_SCORES_VIEWER m_Viewer;

static const STRING m_Difficulties[] = {
    STRING_HIGH_SCORES_DIFFICULTY_EASY,
    STRING_HIGH_SCORES_DIFFICULTY_NORMAL,
    STRING_HIGH_SCORES_DIFFICULTY_HARD,
    STRING_HIGH_SCORES_DIFFICULTY_LUNATIC,
};

static void M_Glyph(
    const HIGH_SCORES_ASSETS *const assets, const uint16_t x, const uint16_t y,
    const uint8_t code)
{
    ASSERT(
        code >= HIGH_SCORES_DATE_FIRST
        && code < HIGH_SCORES_DATE_FIRST + HIGH_SCORES_DATE_GLYPHS);
    Text_PutGlyph(
        x, y, &assets->dates[code - HIGH_SCORES_DATE_FIRST], TEXT_WHITE);
}

static void M_Number(
    const HIGH_SCORES_ASSETS *const assets, const uint16_t x, const uint16_t y,
    const int16_t value, const uint16_t digits)
{
    int16_t divisor = digits == 4 ? 1000 : 10;
    for (uint16_t i = 0; i < digits; i++) {
        M_Glyph(assets, x + i, y, (uint8_t)('0' + value / divisor % 10));
        divisor /= 10;
    }
}

static void M_Table(
    const HIGH_SCORES *const high_scores, const SETTINGS *const settings,
    const HIGH_SCORES_ASSETS *const assets)
{
    const int32_t difficulty = settings->difficulty;
    ASSERT(difficulty >= DIFFICULTY_EASY && difficulty <= DIFFICULTY_LUNATIC);
    const HIGH_SCORE_LIST *const list = &high_scores->lists[difficulty];
    Text_PutLabel(22, 2, g_Strings[STRING_HIGH_SCORES_TITLE], TEXT_GREEN);
    Text_PutLabel(40, 2, g_Strings[m_Difficulties[difficulty]], TEXT_GREEN);
    Text_PutText(8, 4, &assets->header, UINT16_MAX, TEXT_GREEN);
    for (int16_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list->entries[i];
        ASSERT(
            memchr(entry->name_glyphs, 0, HIGH_SCORE_NAME_GLYPHS) != nullptr);
        ASSERT(entry->shot_type < SHOT_TYPE_COUNT);
        const uint16_t y = 7 + i;
        Text_PutGaijiText(12, y, entry->name_glyphs, TEXT_WHITE);
        Text_PutNumber(26, y, 8, entry->score, TEXT_WHITE, false);
        Text_PutGaiji(
            44, y,
            entry->stage == STAGE_ENDING //
                ? GAIJI_ALL
                : GAIJI_DIGIT_0 + entry->stage,
            TEXT_WHITE);
        Text_PutText(
            48, y, &assets->shot_types[entry->shot_type], UINT16_MAX,
            TEXT_WHITE);
        M_Number(assets, 56, y, entry->year, 4);
        M_Glyph(assets, 60, y, '/');
        M_Number(assets, 61, y, (int8_t)entry->month, 2);
        M_Glyph(assets, 63, y, '/');
        M_Number(assets, 64, y, (int8_t)entry->day, 2);
    }
    for (int16_t i = 0; i < HIGH_SCORE_LIST_SIZE - 1; i++) {
        Text_PutGaiji(9, 7 + i, GAIJI_DIGIT_0 + 1 + i, TEXT_WHITE);
    }
    Text_PutGaiji(8, 16, GAIJI_DIGIT_0 + 1, TEXT_WHITE);
    Text_PutGaiji(10, 16, GAIJI_DIGIT_0, TEXT_WHITE);
}

static void M_Fill(void)
{
    const CLIP *const clip = g_DrawClip;
    Draw_BoxFill(clip, clip->left, clip->top, clip->right, clip->bottom, 10);
}

static void M_ViewBegin(
    const HIGH_SCORES *const high_scores, const SETTINGS *const settings,
    const HIGH_SCORES_ASSETS *const assets)
{
    Video_AccessPage(0);
    Video_Clear();
    Video_AccessPage(1);
    Video_Clear();
    Palette_Import(assets->palette);
    Palette_Show();
    Draw_ClipSetScoreTable();
    M_Fill();
    M_Table(high_scores, settings, assets);
    Video_AccessPage(0);
    Video_ShowPage(1);
}

static void M_ViewFrame(
    const HIGH_SCORES_ASSETS *const assets, const int16_t frame)
{
    M_Fill();
    for (int16_t offset = 0; offset <= 320; offset += 320) {
        for (int16_t i = 0; i < 4; i++) {
            int16_t x = (int16_t)(frame + 160 * i + offset);
            x %= 640;
            int16_t y = (int16_t)(100 * i - frame);
            while (y < 0) {
                y += 400;
            }
            Draw_SpriteRect(&assets->logo[0], x, y);
            Draw_SpriteRect(&assets->logo[1], x + 64, y);
        }
    }
}

static void M_ViewFlip(const uint8_t drawing_page, const uint8_t visible_page)
{
    Video_AccessPage(drawing_page);
    Video_ShowPage(visible_page);
}

static void M_ViewEnd(void)
{
    Draw_ClipReset();
}

// Shows the scores for duration+1 frames and a 20-frame hold.
static void M_BeginView(
    const HIGH_SCORES *const high_scores, const SETTINGS *const settings,
    const HIGH_SCORES_ASSETS *const assets, const uint16_t duration)
{
    ASSERT(duration <= 32766);
    memset(&m_Viewer, 0, sizeof(m_Viewer));
    m_Viewer.assets = assets;
    m_Viewer.duration = duration;
    m_Viewer.visible_page = 1;
    M_ViewBegin(high_scores, settings, assets);
}

// Runs one frame; after a clear poll, the next nonzero mask exits.
static HIGH_SCORES_VIEW_EVENTS M_UpdateView(const uint16_t keys)
{
    if (m_Viewer.phase == HIGH_SCORES_VIEW_DONE) {
        return (HIGH_SCORES_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == HIGH_SCORES_VIEW_HOLD) {
        M_ViewEnd();
        m_Viewer.phase = HIGH_SCORES_VIEW_DONE;
        return (HIGH_SCORES_VIEW_EVENTS) { .done = true };
    }
    if (m_Viewer.phase == HIGH_SCORES_VIEW_FLIP) {
        const uint8_t drawing_page = m_Viewer.visible_page;
        m_Viewer.visible_page ^= 1;
        M_ViewFlip(drawing_page, m_Viewer.visible_page);
        m_Viewer.phase = m_Viewer.frame > m_Viewer.duration
            ? HIGH_SCORES_VIEW_EXIT
            : HIGH_SCORES_VIEW_POLL;
    }
    if (m_Viewer.phase == HIGH_SCORES_VIEW_POLL) {
        if (!m_Viewer.input_allowed && keys == 0) {
            m_Viewer.input_allowed = true;
        } else if (m_Viewer.input_allowed && keys != 0) {
            m_Viewer.phase = HIGH_SCORES_VIEW_EXIT;
        }
        if (m_Viewer.phase == HIGH_SCORES_VIEW_POLL) {
            m_Viewer.frame++;
            M_ViewFrame(m_Viewer.assets, m_Viewer.frame);
            m_Viewer.phase = HIGH_SCORES_VIEW_FLIP;
            return (HIGH_SCORES_VIEW_EVENTS) { .wait_frames = 1 };
        }
    }
    m_Viewer.phase = HIGH_SCORES_VIEW_HOLD;
    return (HIGH_SCORES_VIEW_EVENTS) { .wait_frames = 20 };
}

// Holds the view's frame wait.
static WAIT m_Wait;

static void M_Step(void)
{
    const HIGH_SCORES_VIEW_EVENTS events =
        M_UpdateView(Input_Sense(g_InputSample));
    if (events.done) {
        Scene_Notify(SCENE_EVENT_DONE);
    } else {
        Wait_Delay(&m_Wait, events.wait_frames);
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Wait, 0, sizeof(m_Wait));
    const bool demo = from == SCENE_OPENING;
    if (demo) {
        Palette_SetTone(100);
    }
    M_BeginView(g_HighScores, g_Settings, &g_Assets->scores, demo ? 350 : 2000);
    M_Step();
    return OK;
}

static void M_Update(void)
{
    if (Wait_Ready(&m_Wait)) {
        Wait_Cancel(&m_Wait);
        M_Step();
    }
}

// Loads the high scores once, for this scene and the name entry.
static RESULT M_Init(void)
{
    return HighScores_Load();
}

const SCENE_STRATEGY g_SceneHighScores = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
