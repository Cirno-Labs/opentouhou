#include "replay/harness/native.h"
#include "replay/th095/harness.h"
#include "replay/th095/native_state.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game.h"
#include "th095/main.h"
#include "th095/scenes/title.h"
#include "th095/settings.h"
#include "th095/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

// Runs th095 on the native backend as th095native.

// Tells whether the title came up, from the calc in which it started.
static bool m_TitleStarted;

typedef struct {
    // Holds g_SoundEvents as of the last calc of the frame under way.
    SOUND_EVENTS seen;
    int32_t seen_effects;
    AUDIO_QUEUE queue;
} M_AUDIO;

static M_AUDIO m_Audio;

// Rests once the title came up.
static bool M_Idle(void *const context)
{
    return m_TitleStarted;
}

// Sets the RNG to 0 and turns off music and sound, as retail_port.c does
// as the title's load ends and as the th095.cfg that it stages does.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
}

// Starts the rows at the calc in which the title first starts, with both
// RNGs and the ascii frame count at 0, as retail_port.c sets them where the
// title's first load ends. A title after a scene keeps them.
static void M_TitleStart(void *const arg, void *const data)
{
    if (m_TitleStarted) {
        return;
    }
    m_TitleStarted = true;
    Random_Seed(0);
    Anm_EffectRandomSeed(0);
    Ascii_ResetUpdateCount();
}

static void M_ForgetSeen(void)
{
    memset(&m_Audio.seen, 0, sizeof(m_Audio.seen));
    m_Audio.seen_effects = 0;
}

// Queues each music request as the game asks for it.
static void M_Music(void *const arg, void *const data)
{
    const char *const *const path = data;
    if (*path == nullptr) {
        AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_STOP, 0, nullptr);
        return;
    }
    char track[AUDIO_TRACK_SIZE];
    AudioEvents_TrackName(*path, track);
    AudioQueue_Add(&m_Audio.queue, AUDIO_EVENT_MUSIC_PLAY, 0, track);
}

// Queues the fade and the sound effects that g_SoundEvents asks for beyond
// seen, after the calc's music requests. g_SoundEvents gathers all the
// calcs of a frame until Sound_Update clears it, so seen keeps an event
// from being queued twice.
static void M_CollectAudio(void)
{
    const SOUND_EVENTS *const now = g_SoundEvents;
    const SOUND_EVENTS *const seen = &m_Audio.seen;
    AUDIO_QUEUE *const queue = &m_Audio.queue;
    if (now->fade == SOUND_FADE_OUT
        && (seen->fade != SOUND_FADE_OUT
            || now->fade_seconds != seen->fade_seconds)) {
        // Sound_Update fades over 60 frames a second.
        const int32_t frames = X87_Ftol(now->fade_seconds * 60.0f);
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_FADE, frames, nullptr);
    }
    int32_t effects = 0;
    while (effects < SOUND_QUEUE_SIZE && now->queue[effects] >= 0) {
        effects++;
    }
    // A queue that no longer starts with seen's effects was cleared since,
    // and all of it is new.
    const bool grown = effects >= m_Audio.seen_effects
        && memcmp(
               now->queue, seen->queue,
               (size_t)m_Audio.seen_effects * sizeof(now->queue[0]))
            == 0;
    for (int32_t i = grown ? m_Audio.seen_effects : 0; i < effects; i++) {
        const AUDIO_EVENT_KIND kind = now->pan_counts[i] == SOUND_STOP_COUNT
            ? AUDIO_EVENT_EFFECT_STOP
            : AUDIO_EVENT_EFFECT;
        AudioQueue_Add(queue, kind, now->queue[i], nullptr);
    }
    m_Audio.seen = *now;
    m_Audio.seen_effects = effects;
}

static size_t M_Audio(
    void *const context, AUDIO_EVENT *const out, const size_t max)
{
    return AudioQueue_Take(&m_Audio.queue, out, max);
}

static void M_CalcEnd(void *const arg, void *const data)
{
    M_CollectAudio();
    DRIVER *const *const driver = arg;
    if (m_TitleStarted) {
        Driver_EndCalc(*driver);
    } else {
        Driver_SkipCalc(*driver);
    }
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    DRIVER **const hooked = context;
    *hooked = driver;
    M_ForgetSeen();
}

int main(int argc, char **argv)
{
    DRIVER *driver = nullptr;
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th095Harness,
            .context = &driver,
            .sample = Th095Native_Sample,
            .idle = M_Idle,
            .audio = M_Audio,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
        { TITLE_EVENT_START, M_TitleStart, nullptr },
        { CHAIN_EVENT_CALC_END, M_CalcEnd, &driver },
        { SOUND_EVENT_MUSIC, M_Music, nullptr },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
