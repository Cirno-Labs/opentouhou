#pragma once

#include "th03/assets/loaders/data.h"

#include "core/io/reader.h"

#include <string.h>

static inline RESULT TestSound_Load(
    const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t id = 0; id < MUSIC_COUNT; id++) {
        uint8_t song[67] = {};
        for (size_t part = 0; part < 11; part++) {
            song[1 + part * 2] = part == 6 ? 32 : 26;
        }
        song[23] = 50;
        song[25] = 62;
        song[27] = 0x80;
        const uint8_t code[] = {
            0xfd, 15, (uint8_t)(((4 + id / 12) << 4) | (id % 12)), 255, 0x80,
        };
        memcpy(song + 33, code, sizeof(code));
        song[59] = 64;
        song[61] = 0x48;
        song[62] = 0xfe;
        song[64] = 0xff;
        READER reader;
        Reader_OpenBuffer(&reader, song, sizeof(song), nullptr);
        const RESULT result =
            PmdData_LoadSong(&reader, allocator, &out->songs[id]);
        Reader_Close(&reader);
        MUST(result);
    }
    uint8_t effects[256 + PMD_EFFECT_COUNT * 7 + 28] = {};
    for (size_t id = 0; id < PMD_EFFECT_COUNT; id++) {
        const uint16_t offset = (uint16_t)(256 + id * 7);
        effects[id * 2] = (uint8_t)offset;
        effects[id * 2 + 1] = (uint8_t)(offset >> 8);
        const uint8_t code[] = {
            0xff, 0,    0xfd, 127, (uint8_t)(((2 + id / 12) << 4) | (id % 12)),
            255,  0x80,
        };
        memcpy(effects + offset, code, sizeof(code));
    }
    const uint16_t instrument = 256 + PMD_EFFECT_COUNT * 7;
    effects[254] = (uint8_t)instrument;
    effects[255] = (uint8_t)(instrument >> 8);
    memset(effects + instrument + 1, 1, 4);
    memset(effects + instrument + 9, 31, 4);
    memset(effects + instrument + 21, 15, 4);
    effects[instrument + 25] = 7;
    effects[instrument + 27] = 0xff;
    READER reader;
    Reader_OpenBuffer(&reader, effects, sizeof(effects), nullptr);
    const RESULT result =
        PmdData_LoadEffects(&reader, allocator, &out->effects);
    Reader_Close(&reader);
    return result;
}
