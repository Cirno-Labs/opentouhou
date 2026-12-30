#include "th095/session.h"

#include "th095/game_time.h"
#include "th095/saves.h"
#include "th095/sound.h"

#include "core/base/utils.h"

#include <string.h>

#define M_FRAMES_PER_SECOND 60
#define M_WARNING_SECONDS 10
#define M_URGENT_SECONDS 5

// The worlds of the scenes of Extra and the last level, by scene.
static const int8_t m_ExtraWorlds[] = { 5, 5, 6, 6, 9, 9, 10, 10 };

// The enmNN.anm of each scene, by level and scene.
static const int8_t m_Enemies[SCORE_LEVEL_COUNT][SCORE_SCENE_STRIDE] = {
    { 1, 2, 1, 2, 1, 2 },
    { 3, 4, 3, 4, 3, 4 },
    { 6, 5, 6, 5, 6, 5, 6, 5 },
    { 7, 9, 8, 7, 9, 7, 9, 8, 7 },
    { 10, 11, 10, 11, 10, 11, 10, 11 },
    { 12, 13, 12, 13, 12, 13, 12, 13 },
    { 14, 15, 14, 15, 14, 15, 14, 15 },
    { 16, 17, 16, 17, 16, 17, 16, 17 },
    { 18, 19, 18, 19, 18, 19, 18, 19 },
    { 20, 21, 20, 21, 20, 21, 20, 21 },
    { 22, 22, 23, 23, 24, 24, 25, 25 },
    { 22, 22, 23, 23, 24, 24, 25, 25 },
};

// The music of each level's scenes; the last scene of level 10 plays
// SESSION_MUSIC_WIND_GOD_GIRL instead.
static const SESSION_MUSIC m_LevelMusic[SCORE_LEVEL_COUNT] = {
    SESSION_MUSIC_WIND_TOUR,
    SESSION_MUSIC_WIND_TOUR,
    SESSION_MUSIC_BLACK_EYES,
    SESSION_MUSIC_BLACK_EYES,
    SESSION_MUSIC_BLACK_EYES,
    SESSION_MUSIC_SLEEPLESS_EASTERN_NIGHT,
    SESSION_MUSIC_SLEEPLESS_EASTERN_NIGHT,
    SESSION_MUSIC_RETROSPECTIVE_KYOTO,
    SESSION_MUSIC_RETROSPECTIVE_KYOTO,
    SESSION_MUSIC_RETROSPECTIVE_KYOTO,
    SESSION_MUSIC_SLEEPLESS_EASTERN_NIGHT,
    SESSION_MUSIC_SLEEPLESS_EASTERN_NIGHT,
};
#define M_LAST_LEVEL 9
#define M_LAST_LEVEL_FINAL_SCENE 7

static const char *const m_MusicPaths[SESSION_MUSIC_COUNT] = {
    [SESSION_MUSIC_WIND_TOUR] = "bgm/th095_01.wav",
    [SESSION_MUSIC_BLACK_EYES] = "bgm/th095_02.wav",
    [SESSION_MUSIC_SLEEPLESS_EASTERN_NIGHT] = "bgm/th095_03.wav",
    [SESSION_MUSIC_RETROSPECTIVE_KYOTO] = "bgm/th095_04.wav",
    [SESSION_MUSIC_WIND_GOD_GIRL] = "bgm/th09_08_2.wav",
};

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

static int32_t M_World(const int32_t level, const int32_t scene)
{
    if (level < SCORE_LEVEL_EXTRA) {
        return level + 1;
    }
    const int32_t count = (int32_t)ARRAY_SIZE(m_ExtraWorlds);
    return m_ExtraWorlds[scene < count ? scene : count - 1];
}

static SESSION_MUSIC M_Music(const int32_t level, const int32_t scene)
{
    if (level == M_LAST_LEVEL && scene == M_LAST_LEVEL_FINAL_SCENE) {
        return SESSION_MUSIC_WIND_GOD_GIRL;
    }
    return m_LevelMusic[level];
}

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.world = 1;
    m_Session.enemy = m_Enemies[0][0];
}

void Session_StartScene(void)
{
    FrameTimer_Set(&m_Session.time_left, 0);
    m_Session.time_limit = 0;
    m_Session.score = 0;
    m_Session.score_multiplier = 1.0f;
    m_Session.sounds_muted = false;
}

void Session_SetScene(const int32_t level, const int32_t scene)
{
    m_Session.level = level;
    m_Session.scene = scene;
    m_Session.world = M_World(level, scene);
    m_Session.enemy = m_Enemies[level][scene];
    m_Session.music = M_Music(level, scene);
    m_Session.ecl = 0;
    for (int32_t i = 0; i < scene; i++) {
        m_Session.ecl += m_Enemies[level][i] == m_Session.enemy ? 1 : 0;
    }
    FrameTimer_Set(&m_Session.time_left, 0);
}

const char *Session_GetMusicPath(void)
{
    return m_MusicPaths[m_Session.music];
}

void Session_SetTimeLimit(const int32_t frames)
{
    FrameTimer_Set(&m_Session.time_left, frames);
    m_Session.time_limit = frames;
}

void Session_AddScore(const int32_t score)
{
    m_Session.score += score;
}

void Session_SetScoreMultiplier(const float multiplier)
{
    m_Session.score_multiplier = multiplier;
}

void Session_SetSoundsMuted(const bool muted)
{
    m_Session.sounds_muted = muted;
}

void Session_SetRestarted(const bool restarted)
{
    m_Session.restarted = restarted;
}

bool Session_CountDownTime(void)
{
    if (m_Session.time_left.current <= 0) {
        return false;
    }
    const int32_t before = m_Session.time_left.current / M_FRAMES_PER_SECOND;
    FrameTimer_Advance(&m_Session.time_left, -1.0f, GameTime_GetSpeed());
    const int32_t after = m_Session.time_left.current / M_FRAMES_PER_SECOND;
    if (after <= M_URGENT_SECONDS && before != after) {
        Sound_PlayEffect(SOUND_EFFECT_TIMEOUT_2);
    } else if (after <= M_WARNING_SECONDS && before != after) {
        Sound_PlayEffect(SOUND_EFFECT_TIMEOUT);
    }
    return m_Session.time_left.current <= 0;
}
