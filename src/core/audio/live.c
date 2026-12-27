#include "core/audio/live.h"

#include "core/audio/backend.h"
#include "core/audio/mixer.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <math.h>
#include <string.h>

struct AUDIO_LIVE {
    AUDIO_LIVE *next;
    float *pcm;
    AUDIO_GROUP groups[AUDIO_GROUP_COUNT];
    uint32_t bus_count;
    uint32_t capacity;
    uint32_t prime;
    uint32_t read;
    uint32_t count;
    // Frames mixed in the current trim window.
    uint32_t window;
    // The fewest frames queued at any pull in the current trim window.
    uint32_t low;
    // The most frames queued at any pull in the current trim window.
    uint32_t high;
    bool playing;
};

static AUDIO_LIVE *m_LiveInputs;

static void M_Free(AUDIO_LIVE *const input)
{
    Mem_Free(input->pcm);
    Mem_Free(input);
}

static void M_Mix(
    AUDIO_LIVE *const input, float *const out, const uint32_t frames)
{
    if (!input->playing && input->count < input->prime) {
        return;
    }
    // Drops what stayed queued through a whole second of pulls, beyond a
    // margin of the prime plus how much the queue swung: that much is lag.
    input->low = MIN(input->low, input->count);
    input->high = MAX(input->high, input->count);
    input->window += frames;
    if (input->window >= AUDIO_OUTPUT_RATE) {
        const uint32_t margin = input->prime + (input->high - input->low);
        if (input->low > margin + input->prime) {
            const uint32_t excess = input->low - margin;
            input->read =
                (uint32_t)(((uint64_t)input->read + excess) % input->capacity);
            input->count -= excess;
        }
        input->window = 0;
        input->low = UINT32_MAX;
        input->high = 0;
    }
    const uint32_t count = MIN(frames, input->count);
    input->playing = count == frames;
    for (uint32_t bus = 0; bus < input->bus_count; bus++) {
        const AUDIO_GROUP group = input->groups[bus];
        const AUDIO_PLAY_OPTIONS options = { .group = group, .volume = 1.0f };
        const float gain =
            Audio_IsGroupPaused(group) ? 0.0f : Audio_GetGain(&options, 0);
        if (gain == 0.0f) {
            continue;
        }
        const float *const pcm = input->pcm + (size_t)bus * input->capacity * 2;
        uint32_t at = input->read;
        for (uint32_t i = 0; i < count; i++) {
            out[(size_t)i * 2] += pcm[(size_t)at * 2] * gain;
            out[(size_t)i * 2 + 1] += pcm[(size_t)at * 2 + 1] * gain;
            if (++at == input->capacity) {
                at = 0;
            }
        }
    }
    input->read = (uint32_t)(((uint64_t)input->read + count) % input->capacity);
    input->count -= count;
}

RESULT AudioLive_Create(
    const AUDIO_GROUP *const groups, const uint32_t bus_count,
    const uint32_t capacity_frames, const uint32_t prime_frames,
    AUDIO_LIVE **const out)
{
    FAIL_IF(out == nullptr, "Missing live PCM output pointer");
    *out = nullptr;
    MUST(Audio_CheckMixer());
    FAIL_IF(groups == nullptr, "Missing live PCM groups");
    FAIL_IF(
        bus_count == 0 || bus_count > AUDIO_GROUP_COUNT,
        "Invalid live PCM bus count");
    FAIL_IF(capacity_frames == 0, "Invalid live PCM capacity");
    FAIL_IF(prime_frames > capacity_frames, "Invalid live PCM prime");
    FAIL_IF(
        capacity_frames > SIZE_MAX / (bus_count * 2 * sizeof(float)),
        "Live PCM capacity exceeds addressable storage");
    for (uint32_t i = 0; i < bus_count; i++) {
        FAIL_IF(!Audio_IsValidGroup(groups[i]), "Invalid live PCM group");
        for (uint32_t j = 0; j < i; j++) {
            FAIL_IF(groups[i] == groups[j], "Duplicate live PCM group");
        }
    }
    AUDIO_LIVE *const input = Mem_AllocZ(sizeof(*input));
    input->capacity = capacity_frames;
    input->prime = prime_frames;
    input->low = UINT32_MAX;
    input->bus_count = bus_count;
    memcpy(input->groups, groups, bus_count * sizeof(*groups));
    input->pcm = Mem_AllocArr(capacity_frames, bus_count * 2 * sizeof(float));
    Audio_Lock();
    input->next = m_LiveInputs;
    m_LiveInputs = input;
    Audio_Unlock();
    *out = input;
    return OK;
}

RESULT AudioLive_Submit(
    AUDIO_LIVE *const input, const float *const *const buses,
    const uint32_t frames)
{
    MUST(Audio_CheckMixer());
    FAIL_IF(input == nullptr, "Missing live PCM input");
    if (frames == 0) {
        return OK;
    }
    FAIL_IF(buses == nullptr, "Missing live PCM buffers");
    const size_t samples = (size_t)frames * 2;
    FAIL_IF(
        samples / 2 != frames || samples > SIZE_MAX / sizeof(float),
        "Live PCM submission exceeds addressable storage");
    for (uint32_t bus = 0; bus < input->bus_count; bus++) {
        FAIL_IF(buses[bus] == nullptr, "Missing live PCM bus buffer");
        for (size_t i = 0; i < samples; i++) {
            FAIL_IF(!isfinite(buses[bus][i]), "Nonfinite live PCM sample");
        }
    }
    const uint32_t count = MIN(frames, input->capacity);
    const size_t skip = (size_t)(frames - count) * 2;
    Audio_Lock();
    const uint32_t dropped = count - MIN(count, input->capacity - input->count);
    input->read =
        (uint32_t)(((uint64_t)input->read + dropped) % input->capacity);
    input->count -= dropped;
    const uint32_t at =
        (uint32_t)(((uint64_t)input->read + input->count) % input->capacity);
    const uint32_t first = MIN(count, input->capacity - at);
    for (uint32_t bus = 0; bus < input->bus_count; bus++) {
        float *const pcm = input->pcm + (size_t)bus * input->capacity * 2;
        memcpy(
            pcm + (size_t)at * 2, buses[bus] + skip,
            (size_t)first * 2 * sizeof(float));
        memcpy(
            pcm, buses[bus] + skip + (size_t)first * 2,
            (size_t)(count - first) * 2 * sizeof(float));
    }
    input->count += count;
    Audio_Unlock();
    return OK;
}

void AudioLive_Clear(AUDIO_LIVE *const input)
{
    if (input == nullptr) {
        return;
    }
    Audio_Lock();
    input->read = 0;
    input->count = 0;
    input->playing = false;
    Audio_Unlock();
}

void AudioLive_Destroy(AUDIO_LIVE *const input)
{
    if (input == nullptr) {
        return;
    }
    Audio_Lock();
    AUDIO_LIVE **link = &m_LiveInputs;
    while (*link != input) {
        link = &(*link)->next;
    }
    *link = input->next;
    Audio_Unlock();
    M_Free(input);
}

void AudioLive_MixAll(float *const out, const uint32_t frames)
{
    for (AUDIO_LIVE *at = m_LiveInputs; at != nullptr; at = at->next) {
        M_Mix(at, out, frames);
    }
}

void AudioLive_DestroyAll(void)
{
    while (m_LiveInputs != nullptr) {
        AUDIO_LIVE *const input = m_LiveInputs;
        m_LiveInputs = input->next;
        M_Free(input);
    }
}
