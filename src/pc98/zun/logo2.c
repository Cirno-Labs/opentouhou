#include "pc98/zun/logo2.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    uint16_t frame;
    int16_t x;
    int16_t y;
    uint16_t count;
    uint8_t pattern;
} M_SPAWN;

static const M_SPAWN m_Spawns[] = {
    { 0, 180, 180, 20, 0 },  { 16, 460, 220, 20, 10 },
    { 24, 220, 160, 20, 0 }, { 32, 380, 240, 20, 10 },
    { 40, 200, 190, 20, 0 }, { 44, 340, 200, 20, 10 },
    { 48, 280, 170, 20, 0 }, { 52, 380, 260, 20, 10 },
    { 56, 200, 190, 20, 0 }, { 60, 440, 210, 20, 10 },
    { 64, 320, 200, 64, 0 }, { 68, 320, 200, 64, 10 },
};

static const char *const m_FireworkNames[] = {
    "op/zun02.bft",
    "op/zun04.bft",
    "op/zun01.bft",
    "op/zun03.bft",
};

static void M_Spawn(ZUN_LOGO2 *const logo, const M_SPAWN *const spawn)
{
    uint16_t count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(logo->pyros); i++) {
        ZUN_LOGO2_PYRO *const pyro = &logo->pyros[i];
        if (!pyro->alive) {
            pyro->alive = true;
            pyro->age = 0;
            pyro->origin.x = Math16_FromPixel(spawn->x);
            pyro->origin.y = Math16_FromPixel(spawn->y);
            pyro->previous_distance = pyro->distance = 0;
            pyro->speed = Random_U15() % 224 + 64;
            pyro->angle = (uint8_t)Random_U15();
            pyro->pattern = spawn->pattern;
            if (++count == spawn->count) {
                break;
            }
        }
    }
}

static void M_Put(
    ZUN_LOGO2 *const logo, const ZUN_LOGO2_ASSETS *const assets,
    uint16_t pattern, const int16_t x, const int16_t y)
{
    for (size_t i = 0; i < ARRAY_SIZE(assets->fireworks); i++) {
        const BFNT *const bank = &assets->fireworks[i];
        if (pattern < bank->count) {
            logo->sprites[logo->sprite_count++] = (ZUN_LOGO2_SPRITE) {
                .bank = bank,
                .pattern = pattern,
                .x = x,
                .y = y,
            };
            return;
        }
        pattern -= bank->count;
    }
    ASSERT(false);
}

static void M_Age(ZUN_LOGO2 *const logo, const ZUN_LOGO2_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(logo->pyros); i++) {
        ZUN_LOGO2_PYRO *const pyro = &logo->pyros[i];
        if (!pyro->alive) {
            continue;
        }
        pyro->age++;
        if (pyro->age >= 40) {
            pyro->alive = false;
            pyro->age = 0;
            continue;
        }
        int16_t x;
        int16_t y;
        if (pyro->age < 16) {
            x = pyro->origin.x / 16 - 8;
            y = pyro->origin.y / 16 - 8;
        } else {
            if (pyro->age == 16) {
                logo->explosions++;
            }
            pyro->previous_distance = pyro->distance;
            pyro->distance = Math16_Wrap(pyro->distance + pyro->speed);
            const int16_t offset = pyro->age < 32 ? 128 : 256;
            const int16_t polar_x =
                Math16_PolarX(pyro->origin.x, pyro->distance, pyro->angle);
            const int16_t polar_y =
                Math16_PolarY(pyro->origin.y, pyro->distance, pyro->angle);
            x = Math16_Wrap(polar_x - offset) / 16;
            y = Math16_Wrap(polar_y - offset) / 16;
        }
        M_Put(logo, assets, pyro->pattern + pyro->age / 4, x, y);
    }
}

void ZunLogo2_Init(ZUN_LOGO2 *const logo)
{
    for (size_t i = 0; i < ARRAY_SIZE(logo->pyros); i++) {
        logo->pyros[i].alive = false;
        logo->pyros[i].age = 0;
    }
    logo->sprite_count = 0;
    logo->explosions = 0;
}

void ZunLogo2_Tick(
    ZUN_LOGO2 *const logo, const ZUN_LOGO2_ASSETS *const assets,
    const uint16_t frame)
{
    logo->sprite_count = 0;
    logo->explosions = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_Spawns); i++) {
        if (m_Spawns[i].frame == frame) {
            M_Spawn(logo, &m_Spawns[i]);
            break;
        }
    }
    M_Age(logo, assets);
}

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(out->bits_per_pixel != 4, "Logo fireworks require four-bit colors");
    return OK;
}

RESULT ZunLogo2_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    ZUN_LOGO2_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    ZUN_LOGO2_ASSETS assets = {};
    READER reader;
    MUST(Vfs_Open(files, "op/zun00.pi", VFS_STREAM, &reader));
    const RESULT result = Pi_Load(&reader, allocator, &assets.picture);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        assets.picture.width != 640 || assets.picture.height != 400,
        "Logo background must be 640 by 400");
    int32_t count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_FireworkNames); i++) {
        MUST(M_LoadBank(
            files, m_FireworkNames[i], allocator, &assets.fireworks[i]));
        count += assets.fireworks[i].count;
    }
    FAIL_IF(count < 20, "Logo fireworks require twenty patterns");
    *out = assets;
    return OK;
}
