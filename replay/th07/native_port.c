#include "replay/harness/native.h"
#include "replay/th07/harness.h"
#include "replay/th07/native_state.h"
#include "th07/anm.h"
#include "th07/game.h"
#include "th07/main.h"
#include "th07/scene.h"
#include "th07/scenes/title.h"
#include "th07/settings.h"
#include "th07/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"

#include <string.h>

// Runs th07 on the native backend as th07native.

typedef struct {
    // Holds g_SoundEvents as of the last calc of the frame under way.
    SOUND_EVENTS seen;
    int32_t seen_effects;
    AUDIO_QUEUE queue;
} M_AUDIO;

static M_AUDIO m_Audio;

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && Title_IsIdle();
}

// Turns off the fixes, which retail 1.00b lacks, and music and sound, as
// the th07.cfg that retail_port.c stages does. The rest of that file
// matches the settings' defaults.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.fix_replay_desync = false;
    start->settings.fix_input_lag = false;
}

static void M_ForgetSeen(void)
{
    memset(&m_Audio.seen, 0, sizeof(m_Audio.seen));
    m_Audio.seen_effects = 0;
}

// Queues what g_SoundEvents asks for beyond seen, in the order that
// Sound_Update applies it: the music change, the fade and the pause,
// then the sound effects. g_SoundEvents gathers all the calcs of a frame
// until Sound_Update clears it, so seen keeps an event from being queued
// twice.
static void M_CollectAudio(void)
{
    const SOUND_EVENTS *const now = g_SoundEvents;
    const SOUND_EVENTS *const seen = &m_Audio.seen;
    AUDIO_QUEUE *const queue = &m_Audio.queue;
    for (int32_t i = seen->music_stops; i < now->music_stops; i++) {
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_STOP, 0, nullptr);
    }
    if (now->music == SOUND_MUSIC_PLAY
        && (seen->music != SOUND_MUSIC_PLAY
            || strcmp(now->music_path, seen->music_path) != 0)) {
        char track[AUDIO_TRACK_SIZE];
        AudioEvents_TrackName(now->music_path, track);
        AudioQueue_Add(queue, AUDIO_EVENT_MUSIC_PLAY, 0, track);
    }
    if (now->fade_out
        && (!seen->fade_out || now->fade_seconds != seen->fade_seconds)) {
        // Sound_Update fades over 60 frames a second.
        AudioQueue_Add(
            queue, AUDIO_EVENT_MUSIC_FADE, now->fade_seconds * 60, nullptr);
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

static bool M_InFrameLoop(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && Title_IsSplashing();
}

static void M_CalcEnd(void *const arg, void *const data)
{
    M_CollectAudio();
    if (Anm_HasScreenCopy()) {
        Native_DrawFrame();
    }
    if (M_InFrameLoop(nullptr)) {
        // The original is still in the calc that adds the title.
        return;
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
            .game = &g_Th07Harness,
            .context = &driver,
            .sample = Th07Native_Sample,
            .idle = M_Idle,
            .audio = M_Audio,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
        .in_frame_loop = M_InFrameLoop,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
        { CHAIN_EVENT_CALC_END, M_CalcEnd, &driver },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
