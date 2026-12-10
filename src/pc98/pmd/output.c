#include "pc98/pmd/output.h"

#include "core/audio/live.h"
#include "pc98/dc_filter.h"

#define M_BLOCK_FRAMES 800
#define M_QUEUE_FRAMES (M_BLOCK_FRAMES * 4)
#define M_PRIME_FRAMES (M_BLOCK_FRAMES * 2)

struct PMD_OUTPUT {
    AUDIO_LIVE *input;
    OPNA_FRAME raw[M_BLOCK_FRAMES];
    float samples[M_BLOCK_FRAMES * 2];
    DC_FILTER filters[2];
};

RESULT PmdOutput_Open(const ALLOCATOR *const allocator, PMD_OUTPUT **const out)
{
    *out = nullptr;
    const AUDIO_GROUP group = AUDIO_GROUP_MUSIC;
    AUDIO_LIVE *input = nullptr;
    MUST(AudioLive_Create(&group, 1, M_QUEUE_FRAMES, M_PRIME_FRAMES, &input));
    PMD_OUTPUT *const output = Allocator_AllocZ(allocator, sizeof(*output));
    output->input = input;
    *out = output;
    return OK;
}

RESULT PmdOutput_Render(PMD_OUTPUT *const output, PMD *const pmd, size_t frames)
{
    if (output == nullptr) {
        Pmd_Render(pmd, nullptr, frames);
        return OK;
    }
    while (frames != 0) {
        const size_t count = frames < M_BLOCK_FRAMES ? frames : M_BLOCK_FRAMES;
        Pmd_Render(pmd, output->raw, count);
        for (size_t i = 0; i < count; i++) {
            const OPNA_FRAME *const raw = &output->raw[i];
            const int32_t ssg = raw->ssg[0] + raw->ssg[1] + raw->ssg[2];
            for (size_t channel = 0; channel < 2; channel++) {
                const float input =
                    (float)(raw->fm_rhythm[channel] + ssg) / 65536.0f;
                output->samples[i * 2 + channel] =
                    DcFilter_Apply(&output->filters[channel], input);
            }
        }
        const float *const samples[] = { output->samples };
        MUST(AudioLive_Submit(output->input, samples, (uint32_t)count));
        frames -= count;
    }
    return OK;
}

void PmdOutput_Close(PMD_OUTPUT *const output)
{
    if (output != nullptr) {
        AudioLive_Destroy(output->input);
        output->input = nullptr;
    }
}
