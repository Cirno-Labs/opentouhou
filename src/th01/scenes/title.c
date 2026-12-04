#include "th01/scenes/title.h"

#include "th01/assets.h"
#include "th01/music.h"
#include "th01/program.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/sound.h"
#include "th01/video.h"

#include "core/base/assert.h"
#include "core/base/hook.h"

static void M_Music(const OPENING_EVENTS events)
{
    switch (events.audio) {
    case OPENING_AUDIO_NONE:
        break;
    case OPENING_AUDIO_STOP:
        Music_Stop();
        break;
    case OPENING_AUDIO_FADE:
        Music_Fade();
        break;
    case OPENING_AUDIO_PLAY: {
        static const uint8_t songs[OPENING_TRACK_COUNT] = {
            15, 16, 0, 1, 2, 3, 4, 5, 7, 8, 9, 13, 14, 12, 17,
        };
        ASSERT(events.track >= 0 && events.track < OPENING_TRACK_COUNT);
        Sound_Load(songs[events.track]);
        Music_Play(songs[events.track]);
        break;
    }
    }
}

static void M_Events(const OPENING_EVENTS events)
{
    if (events.clear_key_buffer) {
        Program_ClearIntro();
    }
    if (events.action == OPENING_ACTION_QUIT) {
        Scene_Request(SCENE_NONE);
        return;
    }
    M_Music(events);
    if (events.action == OPENING_ACTION_START
        || events.action == OPENING_ACTION_CONTINUE) {
        Session_Begin(
            events.action == OPENING_ACTION_START //
                ? SESSION_START
                : SESSION_CONTINUE,
            &g_Settings, g_Opening->frame_rand);
        if (events.action == OPENING_ACTION_START) {
            Hook_Call(PROGRAM_EVENT_START, nullptr);
        }
        Score_SyncSession();
        Scene_Request(SCENE_GAMEPLAY);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Video_SetScroll(0);
    M_Events(Opening_Init(&g_Assets->opening));
    // OP starts after a program switch, unless the logo ran first.
    if (from != SCENE_LOGO) {
        Opening_CountSwitchedVSync();
    }
    return OK;
}

static void M_Update(void)
{
    if (g_Tick->reference_edge) {
        M_Events(Opening_Tick(g_Tick->raw, g_Tick->intro_pressed));
    }
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
