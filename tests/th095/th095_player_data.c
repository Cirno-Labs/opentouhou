#include "tests/th095/th095_player_data.h"

#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"

#include <stdint.h>
#include <string.h>

// bullet.anm's scripts run up to the focused charge's particle, 0x124.
#define M_BULLET_SCRIPTS 0x125
// photo.anm's scripts run up to the charge glyph's, 0x24, and its sprites
// up to the breakdown's last label, 0x32, each in its own cell of 8 by 8
// so that a quad's uv names its sprite.
#define M_PHOTO_SCRIPTS 0x25
#define M_PHOTO_SPRITES 0x33
#define M_SCRIPTS_PER_ANM 100

// Adds a script that shows sprite 0 and holds.
static void M_AddHoldingScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const uint32_t args[1] = { 0 };
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
    AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
    AnmBuilder_End(anm, script);
}

// Writes the ANM files, bullet.anm's scripts spread over ANMs of 100.
static void M_WriteAnms(const char *const directory)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const player = AnmBuilder_Add(&builder, 64, 64, "@");
    // Sprites 0x18-0x1f show Aya aiming the camera.
    for (int32_t i = 0; i < 0x20; i++) {
        AnmBuilder_AddSprite(player, i, 0.0f, 0.0f, 32.0f, 48.0f);
    }
    for (int32_t i = 0; i < 6; i++) {
        M_AddHoldingScript(player, i);
    }
    AnmBuilder_WriteFile(&builder, directory, "player.anm");

    AnmBuilder_Init(&builder);
    const int32_t anm_count =
        (M_BULLET_SCRIPTS + M_SCRIPTS_PER_ANM - 1) / M_SCRIPTS_PER_ANM;
    for (int32_t n = 0; n < anm_count; n++) {
        const int32_t first = n * M_SCRIPTS_PER_ANM;
        ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
        AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
        const int32_t left = M_BULLET_SCRIPTS - first;
        const int32_t count =
            left < M_SCRIPTS_PER_ANM ? left : M_SCRIPTS_PER_ANM;
        for (int32_t i = 0; i < count; i++) {
            M_AddHoldingScript(anm, first + i);
        }
    }
    AnmBuilder_WriteFile(&builder, directory, "bullet.anm");

    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const photo = AnmBuilder_Add(&builder, 64, 64, "@");
    for (int32_t i = 0; i < M_PHOTO_SPRITES; i++) {
        const float x = (float)(i % 8 * 8);
        const float y = (float)(i / 8 * 8);
        AnmBuilder_AddSprite(photo, i, x, y, 8.0f, 8.0f);
    }
    for (int32_t i = 0; i < M_PHOTO_SCRIPTS; i++) {
        M_AddHoldingScript(photo, i);
    }
    AnmBuilder_WriteFile(&builder, directory, "photo.anm");
}

static void M_WriteSht(const char *const directory, const size_t size)
{
    uint8_t sht[TH095_PLAYER_SHT_SIZE] = {};
    const float hitbox = 4.0f;
    const float item_box = 16.0f;
    const float speeds[2] = { 5.0f, 2.0f };
    memcpy(&sht[0x04], &hitbox, sizeof(hitbox));
    memcpy(&sht[0x10], &item_box, sizeof(item_box));
    memcpy(&sht[0x14], speeds, sizeof(speeds));
    Th095Data_WriteFile(directory, "player.sht", sht, size);
}

void Th095PlayerData_Write(const char *const directory, const size_t sht_size)
{
    M_WriteAnms(directory);
    M_WriteSht(directory, sht_size);
}
