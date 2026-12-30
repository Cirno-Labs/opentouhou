#include "replay/harness/native.h"
#include "replay/th09/harness.h"
#include "replay/th09/native_state.h"
#include "th09/anm.h"
#include "th09/game.h"
#include "th09/main.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/settings.h"
#include "th09/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

// Runs th09 on the native backend as th09native.

typedef struct {
    // Holds g_SoundEvents as of the last calc of the frame under way.
    SOUND_EVENTS seen;
    int32_t seen_effects;
    AUDIO_QUEUE queue;
} M_AUDIO;

static M_AUDIO m_Audio;

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE)
        && (Title_IsIdle() || Scene_IsOpen(SCENE_REPLAYS));
}

// Turns off music and sound, as the th09.cfg that retail_port.c stages
// does.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->date = 20000101;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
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

// Queues the fade out, the pause and the sound effects that g_SoundEvents
// asks for beyond seen, after the calc's music requests. g_SoundEvents
// gathers all the calcs of a frame until Sound_Update clears it, so seen
// keeps an event from being queued twice. th09 asks for no other fade.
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
    if (now->pause != SOUND_PAUSE_KEEP && now->pause != seen->pause) {
        const AUDIO_EVENT_KIND kind = now->pause == SOUND_PAUSE_MUSIC
            ? AUDIO_EVENT_MUSIC_PAUSE
            : AUDIO_EVENT_MUSIC_RESUME;
        AudioQueue_Add(queue, kind, 0, nullptr);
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
        AudioQueue_Add(queue, AUDIO_EVENT_EFFECT, now->queue[i], nullptr);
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
    if (Anm_HasScreenCopy()) {
        Native_DrawFrame();
    }
    DRIVER *const *const driver = arg;
    Driver_EndCalc(*driver);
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
            .game = &g_Th09Harness,
            .context = &driver,
            .sample = Th09Native_Sample,
            .idle = M_Idle,
            .audio = M_Audio,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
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
