// Implements th07/sound/events.h: records the queued sounds and the music
// calls in fake_Sound and plays nothing.
#include "tests/th07/fakes/fake.h"
#include "th07/sound/events.h"

#include "core/base/utils.h"

SOUND_EVENTS g_SoundEvents;
FAKE_SOUND fake_Sound;

void Sound_Reset(void)
{
}

void Sound_Queue(const int32_t sound)
{
    const int32_t index = MIN(fake_Sound.sound_count, FAKE_MAX_CALLS - 1);
    fake_Sound.sounds[index] = sound;
    fake_Sound.sound_count++;
    if (fake_Sound.on_queue != nullptr) {
        fake_Sound.on_queue(sound);
    }
}

void Sound_PlayMusic(const char *const path)
{
    fake_Sound.music = path;
    fake_Sound.music_plays++;
    if (fake_Sound.on_play_music != nullptr) {
        fake_Sound.on_play_music(path);
    }
}

void Sound_StopMusic(void)
{
    fake_Sound.music_stops++;
    if (fake_Sound.on_stop_music != nullptr) {
        fake_Sound.on_stop_music();
    }
}

void Sound_PauseMusic(void)
{
    fake_Sound.music_pauses++;
    if (fake_Sound.on_pause_music != nullptr) {
        fake_Sound.on_pause_music();
    }
}

void Sound_ResumeMusic(void)
{
}

void Sound_FadeOutMusic(const float seconds)
{
    fake_Sound.music_fades++;
    fake_Sound.music_fade = seconds;
}
