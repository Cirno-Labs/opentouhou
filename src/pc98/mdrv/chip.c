#include "pc98/mdrv/chip.h"

#include "pc98/mdrv/driver.h"
#include "pc98/opna.h"

void MdrvChip_Write(MDRV *const mdrv, const uint16_t reg, const uint8_t value)
{
    mdrv->registers[reg] = value;
    Opna_Write(mdrv->chip, reg, value);
}

void MdrvChip_WriteTrack(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track, const uint8_t reg,
    const uint8_t value, const bool raw)
{
    if (!raw && track->suppressed) {
        return;
    }
    const uint16_t bank = (track->channel >= 0x83 && reg >= 0x30) ? 0x100 : 0;
    MdrvChip_Write(
        mdrv, bank + reg, !raw && reg == 7 ? (value & 0x3f) | 0x80 : value);
}

void MdrvChip_Silence(MDRV *const mdrv)
{
    for (int i = 6; i >= 0; i--) {
        MdrvChip_Write(mdrv, 0x28, i);
    }
    MdrvChip_Write(mdrv, 0x10, 0xff);
    MdrvChip_Write(mdrv, 7, 0xb8);
    for (uint16_t reg = 8; reg <= 10; reg++) {
        MdrvChip_Write(mdrv, reg, 0);
    }
    MdrvChip_Write(mdrv, 0x10b, 0);
    MdrvChip_Write(mdrv, 0x100, 1);
    MdrvChip_Write(mdrv, 0x101, 0xc0);
    MdrvChip_Write(mdrv, 0x10c, 0xff);
    MdrvChip_Write(mdrv, 0x10d, 0xff);
}

void MdrvChip_Setup(MDRV *const mdrv)
{
    mdrv->music_mixer = 0xb8;
    mdrv->music_noise = mdrv->registers[6];
    MdrvChip_Write(mdrv, 7, 0xb8);
    for (int bank = 0; bank < 2; bank++) {
        for (int i = 0; i < 3; i++) {
            MdrvChip_Write(mdrv, bank * 256 + 0xb4 + i, 0xc0);
        }
        if (bank == 0) {
            for (int i = 0; i < 6; i++) {
                MdrvChip_Write(mdrv, 0x18 + i, 0xc0);
                mdrv->rhythm[i] = 0xc0;
            }
        }
    }
    MdrvChip_Write(mdrv, 0x22, 0);
    MdrvChip_Write(mdrv, 0x12, 0);
}
