#include "th04/screens/congratulations.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    CONGRATULATIONS_START,
    CONGRATULATIONS_FADE_IN,
    CONGRATULATIONS_RELEASE_POLL,
    CONGRATULATIONS_RELEASE_SENSE,
    CONGRATULATIONS_PRESS_POLL,
    CONGRATULATIONS_PRESS_SENSE,
    CONGRATULATIONS_FADE_OUT,
    CONGRATULATIONS_COMPLETE,
} CONGRATULATIONS_PHASE;

struct CONGRATULATIONS_DATA {
    PI_IMAGE pictures[CHARACTER_COUNT][5];
};

static struct {
    const CONGRATULATIONS_ASSETS *assets;
    const PI_IMAGE *picture;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE fade;
    CONGRATULATIONS_PHASE phase;
} m_Congratulations;

static RESULT M_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    CONGRATULATIONS_ASSETS *const out)
{
    CONGRATULATIONS_DATA *const data =
        Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t rank = 0; rank < 5; rank++) {
            char path[32];
            snprintf(path, sizeof(path), "op/CONG%zu%zu.PI", character, rank);
            PI_IMAGE *const picture = &data->pictures[character][rank];
            MUST(Pictures_Load(files, path, allocator, picture));
            FAIL_IF(
                picture->width != VIDEO_WIDTH
                    || picture->height != VIDEO_HEIGHT,
                "Congratulations picture must be 640 by 400: %s", path);
        }
    }
    return OK;
}

RESULT Congratulations_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    CONGRATULATIONS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, allocator, out);
    if (!IS_OK(result)) {
        Congratulations_Free(out, allocator);
    }
    return result;
}

void Congratulations_Free(
    CONGRATULATIONS_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Congratulations.assets != assets);
    CONGRATULATIONS_DATA *const data = (CONGRATULATIONS_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t character = 0; character < CHARACTER_COUNT; character++) {
            for (size_t rank = 0; rank < 5; rank++) {
                Pictures_Free(&data->pictures[character][rank], allocator);
            }
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}

void Congratulations_Begin(
    const CONGRATULATIONS_ASSETS *const assets, const SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    ASSERT(m_Congratulations.assets == nullptr && assets->data != nullptr);
    ASSERT(session->program == PROGRAM_ENDING);
    const uint8_t rank = session->end_sequence == END_SEQUENCE_EXTRA
        ? 4
        : (uint8_t)session->options.rank;
    memset(&m_Congratulations, 0, sizeof(m_Congratulations));
    m_Congratulations.assets = assets;
    m_Congratulations.picture =
        &assets->data->pictures[session->character][rank];
    m_Congratulations.clock = clock;
    m_Congratulations.input = input;
}

bool Congratulations_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Congratulations.assets != nullptr);
    while (true) {
        if (!Wait_IsReady(&m_Congratulations.wait, m_Congratulations.clock)) {
            return false;
        }
        m_Congratulations.wait.kind = WAIT_READY;
        switch (m_Congratulations.phase) {
        case CONGRATULATIONS_START:
            Video_AccessPage(1);
            Palette_Import(m_Congratulations.picture->palette);
            Palette_Show();
            Draw_Picture(m_Congratulations.picture, 0, 0, UINT16_MAX);
            Video_CopyPage(0);
            Palette_BeginFade(
                &m_Congratulations.fade, m_Congratulations.clock,
                PALETTE_BLACK_IN, 1);
            m_Congratulations.phase = CONGRATULATIONS_FADE_IN;
            break;
        case CONGRATULATIONS_FADE_IN:
            if (!Palette_UpdateFade(
                    &m_Congratulations.fade, m_Congratulations.clock)) {
                return false;
            }
            m_Congratulations.phase = CONGRATULATIONS_RELEASE_POLL;
            break;
        case CONGRATULATIONS_RELEASE_POLL:
        case CONGRATULATIONS_PRESS_POLL:
            Input_Reset(m_Congratulations.input, sample);
            m_Congratulations.phase =
                m_Congratulations.phase == CONGRATULATIONS_RELEASE_POLL
                ? CONGRATULATIONS_RELEASE_SENSE
                : CONGRATULATIONS_PRESS_SENSE;
            Wait_Delay(&m_Congratulations.wait, m_Congratulations.clock, 1);
            return false;
        case CONGRATULATIONS_RELEASE_SENSE:
            Input_Accumulate(m_Congratulations.input, sample);
            m_Congratulations.phase = m_Congratulations.input->actions == 0
                ? CONGRATULATIONS_PRESS_POLL
                : CONGRATULATIONS_RELEASE_POLL;
            break;
        case CONGRATULATIONS_PRESS_SENSE:
            Input_Accumulate(m_Congratulations.input, sample);
            if (m_Congratulations.input->actions == 0) {
                m_Congratulations.phase = CONGRATULATIONS_PRESS_POLL;
            } else {
                Palette_BeginFade(
                    &m_Congratulations.fade, m_Congratulations.clock,
                    PALETTE_BLACK_OUT, 4);
                m_Congratulations.phase = CONGRATULATIONS_FADE_OUT;
            }
            break;
        case CONGRATULATIONS_FADE_OUT:
            if (!Palette_UpdateFade(
                    &m_Congratulations.fade, m_Congratulations.clock)) {
                return false;
            }
            m_Congratulations.phase = CONGRATULATIONS_COMPLETE;
            break;
        case CONGRATULATIONS_COMPLETE:
            return true;
        }
    }
}

void Congratulations_End(void)
{
    memset(&m_Congratulations, 0, sizeof(m_Congratulations));
}
