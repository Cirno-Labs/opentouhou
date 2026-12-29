#include "replay/harness/native.h"
#include "replay/th08/harness.h"
#include "replay/th08/native_state.h"
#include "th08/anm.h"
#include "th08/game.h"
#include "th08/gui.h"
#include "th08/main.h"
#include "th08/scene.h"
#include "th08/scenes/title.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

// Runs th08 on the native backend as th08native.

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

static void M_RequestFullRepaint(void *const context)
{
    Gui_RedrawHud((int32_t)g_Th08Harness.draw_frames);
}

// Turns off music and sound, as the th08.cfg that retail_port.c stages
// does. The rest of that file matches the settings' defaults.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
}

static void M_ForgetSeen(void)
{
    memset(&m_Audio.seen, 0, sizeof(m_Audio.seen));
    m_Audio.seen_effects = 0;
}

static AUDIO_EVENT_KIND M_FadeKind(const SOUND_FADE_CHANGE fade)
{
    switch (fade) {
    case SOUND_FADE_IN:
        return AUDIO_EVENT_MUSIC_FADE_IN;
    case SOUND_FADE_DOWN:
        return AUDIO_EVENT_MUSIC_FADE_DOWN;
    case SOUND_FADE_UP:
        return AUDIO_EVENT_MUSIC_FADE_UP;
    default:
        return AUDIO_EVENT_MUSIC_FADE;
    }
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

// Queues each pause and resume as the game asks for it.
static void M_Pause(void *const arg, void *const data)
{
    const SOUND_PAUSE_CHANGE *const pause = data;
    const AUDIO_EVENT_KIND kind = *pause == SOUND_PAUSE_MUSIC
        ? AUDIO_EVENT_MUSIC_PAUSE
        : AUDIO_EVENT_MUSIC_RESUME;
    AudioQueue_Add(&m_Audio.queue, kind, 0, nullptr);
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
    if (now->fade != SOUND_FADE_KEEP
        && (now->fade != seen->fade
            || now->fade_seconds != seen->fade_seconds)) {
        // Sound_Update fades over 60 frames a second.
        const int32_t frames = X87_Ftol(now->fade_seconds * 60.0f);
        AudioQueue_Add(queue, M_FadeKind(now->fade), frames, nullptr);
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

static void M_RunSkippedCalcs(void *const context, const uint32_t calcs)
{
    Scene_SetLoadCalcs((int32_t)calcs);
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
            .game = &g_Th08Harness,
            .context = &driver,
            .sample = Th08Native_Sample,
            .idle = M_Idle,
            .request_full_repaint = M_RequestFullRepaint,
            .run_skipped_calcs = M_RunSkippedCalcs,
            .audio = M_Audio,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
        .in_frame_loop = M_InFrameLoop,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
        { CHAIN_EVENT_CALC_END, M_CalcEnd, &driver },
        { SOUND_EVENT_MUSIC, M_Music, nullptr },
        { SOUND_EVENT_PAUSE, M_Pause, nullptr },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
