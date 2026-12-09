#pragma once

#include "pc98/mdrv/types.h"

// Writes the YM2608 registers for the MDRV98 driver and mirrors them for
// later reads.

// Writes a register and keeps its value.
void MdrvChip_Write(MDRV *mdrv, uint16_t reg, uint8_t value);

// Writes a register for a track in its channel's bank. Unless raw is set,
// skips a suppressed track and keeps the SSG mixer's port bits.
void MdrvChip_WriteTrack(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, uint8_t reg, uint8_t value,
    bool raw);

// Keys off every FM voice, dumps the rhythm, mutes the SSG and resets the
// ADPCM unit.
void MdrvChip_Silence(MDRV *mdrv);

// Sets the music SSG mixer, centers every FM and rhythm pan and turns off
// the hardware LFO.
void MdrvChip_Setup(MDRV *mdrv);
