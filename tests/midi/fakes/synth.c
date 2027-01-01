#include "tests/midi/fakes/synth.h"

#include <string.h>

FAKE_SYNTH fake_Synth;

RESULT MidiSynth_Create(VFS *, const ALLOCATOR *, MIDI_SYNTH **const out)
{
    memset(&fake_Synth, 0, sizeof(fake_Synth));
    *out = (MIDI_SYNTH *)&fake_Synth;
    return OK;
}

void MidiSynth_Send(
    MIDI_SYNTH *, const uint8_t *const data, const uint32_t size)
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

void MidiSynth_Render(MIDI_SYNTH *, float *const out, const size_t frames)
{
    memset(out, 0, frames * 2 * sizeof(float));
    fake_Synth.rendered_frames += frames;
}

void MidiSynth_Reset(MIDI_SYNTH *)
{
    fake_Synth.resets++;
}

void MidiSynth_Destroy(MIDI_SYNTH *)
{
}
