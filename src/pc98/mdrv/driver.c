// Derives the driver from Regulus's MDRV2 3.4f documentation, compiled author
// examples and an analysis of TH01's driver, with command sizes from
// HertzDevil's MDT decoder. Contains no driver source or machine code.
// References: https://www.vector.co.jp/soft/dos/art/se018677.html and
// https://gist.github.com/HertzDevil/036304c692b0f26b7a9d7cfe1126a0ac

#include "pc98/mdrv/driver.h"

#include "pc98/mdrv/chip.h"
#include "pc98/opna.h"

#include <string.h>

static const MDRV_SSG_PROGRAM m_DefaultEnvelope = {
    .initial = 255,
    .attack = 255,
    .decay = 255,
    .sustain = 210,
    .sustain_rate = 3,
    .release = 1,
};

static void M_Timer(
    void *const context, OPNA *const chip, const unsigned timer,
    const uint64_t time)
{
    MDRV *const mdrv = context;
    const uint8_t status = Opna_ReadPort(chip, 0) & 3;
    if (status == 0) {
        return;
    }
    MdrvChip_Write(mdrv, 0x27, 0x3f);
    if ((status & 2) == 0) {
        return;
    }
    MdrvSequence_Tick(mdrv);
    if (mdrv->fading && --mdrv->fade_counter == 0) {
        mdrv->fade_counter = mdrv->fade_interval;
        if (mdrv->fade_direction == 1) {
            if (++mdrv->fade_amount >= 127) {
                Mdrv_Stop(mdrv);
            }
        } else if (--mdrv->fade_amount == 0) {
            mdrv->fading = false;
        }
    }
}

// Initialization

static void M_ReadSsg(READER *const reader, MDRV_SSG_PROGRAM *const out)
{
    out->initial = Reader_ReadU8(reader);
    out->attack = Reader_ReadU8(reader);
    out->decay = Reader_ReadU8(reader);
    out->sustain = Reader_ReadU8(reader);
    out->sustain_rate = Reader_ReadU8(reader);
    out->release = Reader_ReadU8(reader);
}

static RESULT M_LoadSong(
    const MDRV_SONG *const asset, const ALLOCATOR *const allocator,
    MDRV_DECODED_SONG *const song)
{
    song->asset = asset;
    song->fm = Allocator_AllocZ(allocator, asset->fm_count * sizeof(*song->fm));
    song->ssg =
        Allocator_AllocZ(allocator, asset->ssg_count * sizeof(*song->ssg));
    READER reader;
    Reader_OpenBuffer(&reader, asset->bytes, asset->size, nullptr);
    Reader_Seek(&reader, asset->fm_offset);
    for (uint16_t n = 0; n < asset->fm_count; n++) {
        MDRV_FM_PROGRAM *const program = &song->fm[n];
        Reader_Skip(&reader, 3);
        program->mask = (Reader_ReadU8(&reader) & 0x78) << 1;
        program->algorithm = Reader_ReadU8(&reader);
        Reader_Skip(&reader, 1);
        uint8_t *const rows[] = {
            program->dt_mul, program->tl, program->ks_ar,
            program->am_dr,  program->sr, program->sl_rr,
        };
        for (size_t row = 0; row < 6; row++) {
            for (size_t op = 0; op < 4; op++) {
                rows[row][op] = Reader_ReadU8(&reader);
            }
        }
        Reader_Skip(&reader, 2);
    }
    Reader_Seek(&reader, asset->ssg_offset);
    for (uint16_t n = 0; n < asset->ssg_count; n++) {
        M_ReadSsg(&reader, &song->ssg[n]);
    }
    return Reader_Result(&reader);
}

RESULT Mdrv_Create(
    const MDRV_SONG *const songs, const size_t song_count,
    const MDRV_EFFECTS *const effects, const uint8_t fm_balance,
    const uint8_t rhythm_balance, const ALLOCATOR *const allocator,
    MDRV **const out)
{
    *out = nullptr;
    FAIL_IF(
        fm_balance > 127 || rhythm_balance > 63,
        "Invalid MDRV balance configuration");
    FAIL_IF(song_count == 0 || song_count > 256, "Invalid MDRV song bank size");
    size_t max_size = 0;
    uint16_t max_tracks = 0;
    for (size_t i = 0; i < song_count; i++) {
        MUST(MdrvSequence_Validate(&songs[i]));
        if (songs[i].size > max_size) {
            max_size = songs[i].size;
        }
        if (songs[i].track_count > max_tracks) {
            max_tracks = songs[i].track_count;
        }
    }
    MDRV *const mdrv = Allocator_AllocZ(allocator, sizeof(*mdrv));
    mdrv->songs =
        Allocator_AllocZ(allocator, song_count * sizeof(*mdrv->songs));
    mdrv->song_count = song_count;
    mdrv->fm_balance = fm_balance;
    mdrv->rhythm_balance = rhythm_balance;
    mdrv->effects = effects;
    for (size_t i = 0; i < song_count; i++) {
        MUST(M_LoadSong(&songs[i], allocator, &mdrv->songs[i]));
    }
    mdrv->effect_programs = Allocator_AllocZ(
        allocator, effects->ssg_count * sizeof(*mdrv->effect_programs));
    READER reader;
    Reader_OpenBuffer(&reader, effects->bytes, effects->size, nullptr);
    Reader_Seek(&reader, effects->ssg_offset);
    for (uint16_t n = 0; n < effects->ssg_count; n++) {
        M_ReadSsg(&reader, &mdrv->effect_programs[n]);
    }
    MUST(Reader_Result(&reader));
    MdrvSequence_Create(&mdrv->music_sequence, max_size, max_tracks, allocator);
    mdrv->music_sequence.song = &songs[0];
    MdrvSequence_Create(
        &mdrv->effect_sequence, effects->size, MDRV_EFFECT_MAX_CHANNELS,
        allocator);
    MDRV_SEQUENCE *const sequence = &mdrv->effect_sequence;
    sequence->commands_start = 16 + (uint32_t)effects->effect_count * 4;
    sequence->commands_end = effects->ssg_offset;
    memcpy(sequence->work, effects->bytes, effects->size);
    mdrv->chip = Opna_Create(allocator, M_Timer, mdrv);
    for (size_t i = 0; i < 6; i++) {
        mdrv->patterns[i] = m_DefaultEnvelope;
    }
    MdrvVoice_ResetControls(mdrv);
    mdrv->timer_b = 0xd0;
    Opna_Reset(mdrv->chip);
    MdrvChip_Write(mdrv, 0x22, 0);
    MdrvChip_Write(mdrv, 0x10, 0xbf);
    MdrvChip_Write(mdrv, 0x29, 0x83);
    MdrvChip_Write(mdrv, 0x24, 0);
    MdrvChip_Write(mdrv, 0x25, 0);
    MdrvChip_Write(mdrv, 0x26, 0xe0);
    MdrvChip_Write(mdrv, 0x27, 0x3f);
    MdrvChip_Silence(mdrv);
    MdrvChip_Setup(mdrv);
    *out = mdrv;
    return OK;
}

// Controls

void Mdrv_Play(MDRV *const mdrv, const size_t song)
{
    MDRV_FATAL_IF(
        song >= mdrv->song_count, "Invalid MDRV song index %zu", song);
    mdrv->song = song;
    MdrvSequence_Stop(mdrv, &mdrv->effect_sequence, false);
    MdrvSequence_Load(&mdrv->music_sequence, mdrv->songs[song].asset);
    memset(mdrv->music, 0, sizeof(mdrv->music));
    memset(mdrv->effect, 0, sizeof(mdrv->effect));
    MdrvVoice_ResetControls(mdrv);
    MdrvChip_Silence(mdrv);
    MdrvChip_Setup(mdrv);
    MdrvChip_Write(mdrv, 0x26, mdrv->timer_b);
}

void Mdrv_PlayEffect(MDRV *const mdrv, const uint16_t effect)
{
    if (effect == 0) {
        return;
    }
    MDRV_FATAL_IF(
        effect > mdrv->effects->effect_count, "Invalid MDRV effect %u", effect);
    MdrvSequence_StartEffect(
        &mdrv->effect_sequence, &mdrv->effects->effects[effect - 1]);
}

void Mdrv_Stop(MDRV *const mdrv)
{
    MdrvSequence_Stop(mdrv, &mdrv->music_sequence, false);
    MdrvSequence_Stop(mdrv, &mdrv->effect_sequence, false);
    MdrvVoice_ResetControls(mdrv);
    MdrvChip_Silence(mdrv);
    MdrvChip_Setup(mdrv);
    MdrvChip_Silence(mdrv);
}

void Mdrv_Fade(MDRV *const mdrv, const uint8_t interval)
{
    mdrv->fading = true;
    mdrv->fade_interval = interval & 0x7f;
    mdrv->fade_counter = mdrv->fade_interval;
    mdrv->fade_direction = interval < 128 ? 1 : 2;
    mdrv->fade_amount = interval < 128 ? 0 : 127;
}

void Mdrv_Render(
    MDRV *const mdrv, MDRV_FRAME *const output, const size_t frames)
{
    const MDRV_SEQUENCE *const effects = &mdrv->effect_sequence;
    for (size_t i = 0; i < frames; i++) {
        OPNA_FRAME frame;
        Opna_Render(mdrv->chip, &frame, 1);
        if (output == nullptr) {
            continue;
        }
        bool effect[3] = {};
        for (size_t track = 0; track < effects->track_count; track++) {
            if (effects->tracks[track].active) {
                effect[effects->tracks[track].channel & 3] = true;
            }
        }
        for (size_t stereo = 0; stereo < 2; stereo++) {
            output[i].music[stereo] = frame.fm_rhythm[stereo];
            output[i].effects[stereo] = 0;
            for (size_t channel = 0; channel < 3; channel++) {
                if (effect[channel]) {
                    output[i].effects[stereo] += frame.ssg[channel];
                } else {
                    output[i].music[stereo] += frame.ssg[channel];
                }
            }
        }
    }
}
