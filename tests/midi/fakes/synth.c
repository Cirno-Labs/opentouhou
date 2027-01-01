#include "tests/midi/fakes/synth.h"

#include <string.h>

FAKE_SYNTH fake_Synth;
bool fake_SynthFails;

void MidiSynth_LoadSettings(
    [[maybe_unused]] const INI *const ini, MIDI_SETTINGS *const out)
{
    memset(out, 0, sizeof(*out));
}

RESULT MidiSynth_Create(
    [[maybe_unused]] const MIDI_SETTINGS *const settings,
    [[maybe_unused]] VFS *const files,
    [[maybe_unused]] const ALLOCATOR *const allocator, MIDI_SYNTH **const out)
{
    *out = nullptr;
    FAIL_IF(fake_SynthFails, "the fake synth fails");
    memset(&fake_Synth, 0, sizeof(fake_Synth));
    *out = (MIDI_SYNTH *)&fake_Synth;
    return OK;
}

void MidiSynth_Send(
    [[maybe_unused]] MIDI_SYNTH *const synth, const uint8_t *const data,
    const uint32_t size)
{
    if (fake_Synth.message_count == FAKE_SYNTH_MESSAGES) {
        return;
    }
    FAKE_SYNTH_MESSAGE *const message =
        &fake_Synth.messages[fake_Synth.message_count++];
    message->frame = fake_Synth.rendered_frames;
    message->size = size;
    memcpy(message->data, data, size < 4 ? size : 4);
}

void MidiSynth_Render(
    [[maybe_unused]] MIDI_SYNTH *const synth, float *const out,
    const size_t frames)
{
    memset(out, 0, frames * 2 * sizeof(float));
    fake_Synth.rendered_frames += frames;
}

void MidiSynth_Reset([[maybe_unused]] MIDI_SYNTH *const synth)
{
    fake_Synth.resets++;
}

void MidiSynth_Destroy([[maybe_unused]] MIDI_SYNTH *const synth)
{
}
