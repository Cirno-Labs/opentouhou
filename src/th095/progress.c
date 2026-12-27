#include "th095/progress.h"

#include "core/base/assert.h"

#include <string.h>

#define M_LEVEL_OPEN_ATTEMPTS 10000u

// Counts the captures in all levels that open each level.
static const int32_t m_OpenCaptures[SCORE_LEVEL_COUNT] = {
    0, 4, 8, 14, 20, 25, 30, 35, 40, 45, 66, 99,
};

// Counts the captures in the level before that open each level.
static const int32_t m_OpenLevelCaptures[SCORE_LEVEL_COUNT] = {
    0, 3, 3, 3, 3, 3, 3, 3, 3, 3, 66, 99,
};

static PROGRESS m_Progress;
static bool m_Loaded;

const PROGRESS *const g_Progress = &m_Progress;

static int32_t M_CountLevelCaptures(const int32_t level)
{
    int32_t count = 0;
    for (int32_t scene = 0; scene < Saves_CountScenes(level); scene++) {
        if (m_Progress.records[level * SCORE_SCENE_STRIDE + scene].flags
            & SCORE_RECORD_CAPTURED) {
            count++;
        }
    }
    return count;
}

static uint32_t M_CountLevelAttempts(const int32_t level)
{
    uint32_t count = 0;
    for (int32_t scene = 0; scene < Saves_CountScenes(level); scene++) {
        count +=
            m_Progress.records[level * SCORE_SCENE_STRIDE + scene].attempts;
    }
    return count;
}

void Progress_Reset(void)
{
    memset(&m_Progress, 0, sizeof(m_Progress));
    m_Loaded = false;
}

void Progress_Load(void)
{
    Saves_LoadScoreRecords(m_Progress.records, &m_Progress.settings);
    m_Loaded = true;
}

void Progress_Save(void)
{
    if (m_Loaded) {
        Saves_PutScoreRecords(m_Progress.records, &m_Progress.settings);
    }
}

const SCORE_RECORD *Progress_GetRecord(const int32_t level, const int32_t scene)
{
    ASSERT(level >= 0 && level < SCORE_LEVEL_COUNT);
    ASSERT(scene >= 0 && scene < Saves_CountScenes(level));
    return &m_Progress.records[level * SCORE_SCENE_STRIDE + scene];
}

bool Progress_IsLevelOpen(const int32_t level)
{
    if (level == 0) {
        return true;
    }
    return M_CountLevelAttempts(level - 1) >= M_LEVEL_OPEN_ATTEMPTS
        || Progress_CountCaptures() >= m_OpenCaptures[level]
        || M_CountLevelCaptures(level - 1) >= m_OpenLevelCaptures[level];
}

int32_t Progress_GetLastOpenLevel(void)
{
    int32_t level = 1;
    while (level < SCORE_LEVEL_COUNT && Progress_IsLevelOpen(level)) {
        level++;
    }
    return level - 1;
}

int32_t Progress_CountCaptures(void)
{
    int32_t count = 0;
    for (int32_t level = 0; level < SCORE_LEVEL_COUNT; level++) {
        count += M_CountLevelCaptures(level);
    }
    return count;
}

int32_t Progress_GetTotalScore(void)
{
    uint32_t total = 0;
    for (int32_t i = 0; i < SCORE_SCENE_SLOT_COUNT; i++) {
        total += (uint32_t)m_Progress.records[i].high_score;
    }
    return (int32_t)total;
}

void Progress_DropBestShot(const int32_t level, const int32_t scene)
{
    SCORE_RECORD *const record =
        &m_Progress.records[level * SCORE_SCENE_STRIDE + scene];
    record->best_shot.score = 0;
    record->best_shot_time = 0;
}

void Progress_ToggleBestShotLock(const int32_t level, const int32_t scene)
{
    SCORE_RECORD *const record =
        &m_Progress.records[level * SCORE_SCENE_STRIDE + scene];
    if (record->saved) {
        record->flags ^= SCORE_RECORD_BEST_SHOT_LOCKED;
    }
}

void Progress_RecordBestShot(
    const BEST_SHOT *const file, const SCORE_BEST_SHOT *const shot,
    const int32_t time)
{
    const int32_t level = file->level - 1;
    const int32_t scene = file->scene - 1;
    SCORE_RECORD *const record =
        &m_Progress.records[level * SCORE_SCENE_STRIDE + scene];
    record->saved = true;
    record->best_shot = *shot;
    record->best_shot_time = time;
    record->best_shot_slowdown = file->slowdown;
    record->best_shot_checksum = Saves_ChecksumBestShot(file);
}

void Progress_SetLastScene(const int32_t level, const int32_t scene)
{
    m_Progress.settings.last_level = (int16_t)level;
    m_Progress.settings.last_scene = (int16_t)scene;
}

void Progress_RecordClear(
    const int32_t level, const int32_t scene, const int32_t score,
    const float slow_rate)
{
    SCORE_RECORD *const record =
        &m_Progress.records[level * SCORE_SCENE_STRIDE + scene];
    record->saved = true;
    record->flags |= SCORE_RECORD_CAPTURED;
    if (record->high_score < score) {
        record->high_score = score;
        record->high_score_slowdown = slow_rate;
    }
}

void Progress_CountAttempt(const int32_t level, const int32_t scene)
{
    SCORE_RECORD *const record =
        &m_Progress.records[level * SCORE_SCENE_STRIDE + scene];
    if (record->attempts < SCORE_ATTEMPT_COUNT_MAX) {
        record->attempts++;
    }
}

int32_t Progress_TakeNextLabel(const int32_t group, const int32_t count)
{
    ASSERT(group >= 0 && group < SCORE_LABEL_CURSOR_BYTES);
    uint8_t *const cursor = &m_Progress.settings.label_cursors[group];
    const int32_t label = *cursor;
    (*cursor)++;
    if (*cursor >= count) {
        *cursor = 0;
    }
    return label;
}

const char *Progress_GetReplayName(void)
{
    return (const char *)m_Progress.settings.replay_name;
}

void Progress_SetReplayName(const char *const name)
{
    uint8_t *const kept = m_Progress.settings.replay_name;
    size_t length = 0;
    while (length < SCORE_REPLAY_NAME_BYTES - 1 && name[length] != 0) {
        length++;
    }
    memcpy(kept, name, length);
    memset(kept + length, ' ', SCORE_REPLAY_NAME_BYTES - 1 - length);
    kept[SCORE_REPLAY_NAME_BYTES - 1] = 0;
}
