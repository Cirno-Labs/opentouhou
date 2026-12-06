#pragma once

#include "core/audio/types.h"
#include "core/base/result.h"

// Controls playback volume and mute per group and overall, read by the
// mixer callback on the audio thread.

RESULT Audio_SetMasterVolume(float volume);
void Audio_SetMuted(bool muted);
RESULT Audio_SetGroupVolume(AUDIO_GROUP group, float volume);

// Silences output while playback positions continue advancing.
void Audio_SetGroupMuted(AUDIO_GROUP group, bool muted);

// Suspends sample and stream positions for the group. Silences live PCM
// buses while their shared timeline continues advancing.
void Audio_SetGroupPaused(AUDIO_GROUP group, bool paused);

// Creates the mixer lock and resets every level to full volume. Audio_Init
// opens the mixer and Audio_Shutdown closes it.
RESULT Audio_OpenMixer(void);
void Audio_CloseMixer(void);

// Fails while the mixer is closed.
RESULT Audio_CheckMixer(void);

// Guards every sample, playback, stream and live input against the mixer
// callback. TryLock fails while the lock is held or the mixer is closed.
void Audio_Lock(void);
void Audio_Unlock(void);
bool Audio_TryLock(void);

// Returns the gain of one channel (0 left, 1 right) for the options after
// the master and group levels. Call with the lock held.
float Audio_GetGain(const AUDIO_PLAY_OPTIONS *options, int channel);

// Returns whether the group is paused. Call with the lock held.
bool Audio_IsGroupPaused(AUDIO_GROUP group);

// Validate playback settings. A loop is checked against the source length
// when info is not nullptr.
bool Audio_IsValidGroup(AUDIO_GROUP group);
RESULT Audio_CheckVolume(float volume);
RESULT Audio_CheckPan(float pan);
RESULT Audio_CheckPitch(float pitch);
RESULT Audio_CheckLoop(AUDIO_LOOP loop, const AUDIO_INFO *info);
RESULT Audio_CheckOptions(const AUDIO_PLAY_OPTIONS *options);
