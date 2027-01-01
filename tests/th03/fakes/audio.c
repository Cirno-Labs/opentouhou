#include "tests/th03/fakes/audio.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

FAKE_AUDIO fake_Audio;

static void M_Log(const FAKE_AUDIO_KIND kind, const int16_t value)
{
    if (fake_Audio.count < FAKE_AUDIO_MAX_CALLS) {
        fake_Audio.calls[fake_Audio.count] = (FAKE_AUDIO_CALL) {
            .kind = kind,
            .value = value,
        };
        fake_Audio.count++;
    }
}

void FakeAudio_Reset(void)
{
    memset(&fake_Audio, 0, sizeof(fake_Audio));
}

size_t FakeAudio_Count(const FAKE_AUDIO_KIND kind, const int16_t value)
{
    size_t count = 0;
    for (size_t i = 0; i < fake_Audio.count; i++) {
        const FAKE_AUDIO_CALL *const call = &fake_Audio.calls[i];
        if (call->kind == kind
            && (value == FAKE_AUDIO_ANY || call->value == value)) {
            count++;
        }
    }
    return count;
}

int16_t FakeAudio_GetValue(const FAKE_AUDIO_KIND kind, size_t n)
{
    for (size_t i = 0; i < fake_Audio.count; i++) {
        if (fake_Audio.calls[i].kind == kind) {
            if (n == 0) {
                return fake_Audio.calls[i].value;
            }
            n--;
        }
    }
    return -1;
}

void Audio_InitMusic(
    PMD *const pmd, PMD_OUTPUT *const output, const MUSIC_ASSETS *const songs,
    const bool on)
{
    Fake_Called("Audio_InitMusic");
}

void Audio_InitMidi(const MIDI_SETTINGS *const settings, VFS *const files)
{
    Fake_Called("Audio_InitMidi");
}

RESULT Audio_Advance(const uint64_t elapsed_nanoseconds)
{
    Fake_Called("Audio_Advance");
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    Fake_Called("Audio_LoadSong");
    M_Log(FAKE_AUDIO_LOAD_SONG, (int16_t)song);
}

void Audio_StartSong(void)
{
    Fake_Called("Audio_StartSong");
    M_Log(FAKE_AUDIO_START_SONG, 0);
}

void Audio_StopSong(void)
{
    Fake_Called("Audio_StopSong");
    M_Log(FAKE_AUDIO_STOP_SONG, 0);
}

void Audio_SwitchSong(const MUSIC_ID song)
{
    Fake_Called("Audio_SwitchSong");
    M_Log(FAKE_AUDIO_SWITCH_SONG, (int16_t)song);
}

void Audio_RestartMusic(const bool on)
{
    Fake_Called("Audio_RestartMusic");
    M_Log(FAKE_AUDIO_RESTART_MUSIC, on);
}

void Audio_FadeSong(const int8_t speed)
{
    Fake_Called("Audio_FadeSong");
    M_Log(FAKE_AUDIO_FADE_SONG, speed);
}

bool Audio_IsSongFaded(void)
{
    Fake_Called("Audio_IsSongFaded");
    return fake_Audio.song_faded;
}

bool Audio_IsMusicOn(void)
{
    Fake_Called("Audio_IsMusicOn");
    return fake_Audio.music_on;
}

uint16_t Audio_GetSongMeasure(void)
{
    Fake_Called("Audio_GetSongMeasure");
    return fake_Audio.song_measure;
}

void Audio_InitEffects(PMD *const pmd)
{
    Fake_Called("Audio_InitEffects");
}

void Audio_ResetEffects(void)
{
    Fake_Called("Audio_ResetEffects");
    M_Log(FAKE_AUDIO_RESET_EFFECTS, 0);
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    Fake_Called("Audio_PlayEffect");
    if (id >= 0) {
        M_Log(FAKE_AUDIO_PLAY_EFFECT, id);
    }
}

void Audio_UpdateEffects(void)
{
    Fake_Called("Audio_UpdateEffects");
    M_Log(FAKE_AUDIO_UPDATE_EFFECTS, 0);
}

void Audio_PlayEffectNow(const uint8_t id)
{
    Fake_Called("Audio_PlayEffectNow");
    M_Log(FAKE_AUDIO_PLAY_EFFECT_NOW, id);
}
