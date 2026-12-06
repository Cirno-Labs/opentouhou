#pragma once

#include "core/base/log.h"
#include "core/base/types.h"

// The names that more than one part of pc98/mdrv shares, to avoid a
// circular include between them.

typedef struct MDRV MDRV;

#define MDRV_NO_POSITION UINT32_MAX

#define MDRV_FATAL_IF(cond_, ...)                                              \
    do {                                                                       \
        if (cond_) {                                                           \
            LOG_FATAL(__VA_ARGS__);                                            \
        }                                                                      \
    } while (0)

// Holds one track's parser state. channel is the physical slot: FM 80..85,
// PCM 20, rhythm 10 and SSG 40..42. suppressed masks the ordinary output of
// a music SSG track while an effect holds its channel.
typedef struct {
    uint32_t position;
    uint32_t remaining;
    uint32_t gate_remaining;
    uint32_t return_position, repeat_one_start, repeat_one_end,
        repeat_two_start;
    uint8_t channel;
    uint8_t gate;
    uint8_t repeat_one_count;
    uint8_t repeat_two_count;
    bool active;
    bool key_on;
    bool legato;
    bool repeat_one;
    bool repeat_two;
    bool suppressed;
    bool effect;
} MDRV_TRACK_STATE;
