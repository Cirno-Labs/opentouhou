#include "th04/screens/logo.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"
#include "th04/random.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    LOGO_MEASURE,
    LOGO_DRAW,
    LOGO_WAIT,
    LOGO_FADE,
    LOGO_COMPLETE,
    LOGO_FAILED,
} LOGO_PHASE;

typedef struct {
    bool alive;
    uint8_t age;
    MATH16_VECTOR origin;
    int16_t previous_distance;
    int16_t distance;
    int16_t speed;
    uint8_t angle;
    uint8_t pattern;
} PYRO;

typedef struct {
    uint16_t frame;
    int16_t x;
    int16_t y;
    uint16_t count;
    uint8_t pattern;
} SPAWN;

static const char *const m_FireworkNames[] = {
    "op/zun02.bft",
    "op/zun04.bft",
    "op/zun01.bft",
    "op/zun03.bft",
};

static const SPAWN m_Spawns[] = {
    { 0, 180, 180, 20, 0 },  { 16, 460, 220, 20, 10 },
    { 24, 220, 160, 20, 0 }, { 32, 380, 240, 20, 10 },
    { 40, 200, 190, 20, 0 }, { 44, 340, 200, 20, 10 },
    { 48, 280, 170, 20, 0 }, { 52, 380, 260, 20, 10 },
    { 56, 200, 190, 20, 0 }, { 60, 440, 210, 20, 10 },
    { 64, 320, 200, 64, 0 }, { 68, 320, 200, 64, 10 },
};

static PYRO m_Pyros[256];

static struct {
    const LOGO_ASSETS *assets;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    PALETTE_FADE fade;
    uint8_t colors[15][3];
    LOGO_PHASE phase;
    uint16_t frame;
    uint8_t page;
    uint8_t fade_in;
    uint8_t fade_out;
    bool skip;
} m_Logo;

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

static void M_Spawn(const SPAWN *const spawn)
{
    uint16_t count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(m_Pyros); i++) {
        PYRO *const pyro = &m_Pyros[i];
        if (!pyro->alive) {
            pyro->alive = true;
            pyro->age = 0;
            pyro->origin.x = Math16_FromPixel(spawn->x);
            pyro->origin.y = Math16_FromPixel(spawn->y);
            pyro->previous_distance = pyro->distance = 0;
            pyro->speed = Random_Next() % 224 + 64;
            pyro->angle = (uint8_t)Random_Next();
            pyro->pattern = spawn->pattern;
            if (++count == spawn->count) {
                break;
            }
        }
    }
}

static void M_Pattern(uint16_t pattern, const int16_t x, const int16_t y)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Logo.assets->fireworks); i++) {
        const BFNT *const bank = &m_Logo.assets->fireworks[i];
        if (pattern < bank->count) {
            Draw_ClippedPattern(bank, pattern, x, y);
            return;
        }
        pattern -= bank->count;
    }
    ASSERT(false);
}

static void M_UpdatePyros(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Pyros); i++) {
        PYRO *const pyro = &m_Pyros[i];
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
                Audio_PlayEffect(15);
            }
            pyro->previous_distance = pyro->distance;
            pyro->distance = Math16_Wrap(pyro->distance + pyro->speed);
            const int16_t offset = pyro->age < 32 ? 128 : 256;
            x = Math16_Wrap(
                    Math16_PolarX(pyro->origin.x, pyro->distance, pyro->angle)
                    - offset)
                / 16;
            y = Math16_Wrap(
                    Math16_PolarY(pyro->origin.y, pyro->distance, pyro->angle)
                    - offset)
                / 16;
        }
        M_Pattern(pyro->pattern + pyro->age / 4, x, y);
    }
}

static void M_Draw(const INPUT_SAMPLE *const sample)
{
    Input_Accumulate(m_Logo.input, sample);
    if (m_Logo.input->actions != 0) {
        m_Logo.skip = true;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Spawns); i++) {
        if (m_Spawns[i].frame == m_Logo.frame) {
            M_Spawn(&m_Spawns[i]);
            break;
        }
    }
    Draw_Picture(&m_Logo.assets->picture, 0, 0, UINT16_MAX);
    M_UpdatePyros();
    Input_Reset(m_Logo.input, sample);
    m_Logo.phase = LOGO_WAIT;
}

static void M_Ready(const INPUT_SAMPLE *const sample)
{
    Palette_SetTone(100);
    for (size_t i = 0; i < ARRAY_SIZE(m_Logo.assets->fireworks); i++) {
        if (m_Logo.assets->fireworks[i].has_palette) {
            Palette_Import(m_Logo.assets->fireworks[i].palette);
        }
    }
    Video_AccessPage(1);
    Video_ShowPage(0);
    Input_Reset(m_Logo.input, sample);
    m_Logo.phase = LOGO_DRAW;
}

static void M_FinishFrame(void)
{
    Wait_ResetCount(m_Logo.clock);
    Video_AccessPage(m_Logo.page);
    m_Logo.page = 1 - m_Logo.page;
    Video_ShowPage(m_Logo.page);
    if (!m_Logo.skip) {
        if (m_Logo.frame >= 16 && m_Logo.fade_in < 100) {
            m_Logo.fade_in += 2;
        }
        for (size_t color = 0; color < 15; color++) {
            Palette_SetColor(
                color, m_Logo.colors[color][0] * m_Logo.fade_in / 100,
                m_Logo.colors[color][1] * m_Logo.fade_in / 100,
                m_Logo.colors[color][2] * m_Logo.fade_in / 100);
        }
        Palette_Show();
    } else {
        if (m_Logo.fade_out == 0) {
            m_Logo.phase = LOGO_COMPLETE;
            return;
        }
        m_Logo.fade_out -= 2;
        Palette_SetTone(m_Logo.fade_out);
    }
    Audio_UpdateEffects();
    if (++m_Logo.frame < 170) {
        m_Logo.phase = LOGO_DRAW;
    } else {
        Palette_BeginFade(&m_Logo.fade, m_Logo.clock, PALETTE_BLACK_OUT, 1);
        m_Logo.phase = LOGO_FADE;
    }
}

RESULT Logo_Load(
    VFS *const files, const ALLOCATOR *const allocator, LOGO_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    LOGO_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/zun00.pi", allocator, &assets.picture));
    FAIL_IF(
        assets.picture.width != VIDEO_WIDTH
            || assets.picture.height != VIDEO_HEIGHT,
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

RESULT Logo_Begin(
    const LOGO_ASSETS *const assets, WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Logo.assets == nullptr);
    memset(&m_Logo, 0, sizeof(m_Logo));
    m_Logo.assets = assets;
    m_Logo.clock = clock;
    m_Logo.input = input;
    m_Logo.fade_out = 100;
    Palette_SetTone(0);
    Video_AccessPage(1);
    Palette_Import(assets->picture.palette);
    Palette_Show();
    Draw_Picture(&assets->picture, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    Video_AccessPage(1);
    Video_Clear();
    Video_AccessPage(0);
    Video_Clear();
    memcpy(m_Logo.colors, g_Palette->colors, sizeof(m_Logo.colors));
    for (uint8_t color = 0; color < 15; color++) {
        Palette_SetColor(color, 0, 0, 0);
    }
    const RESULT song = Audio_LoadSong("logo");
    if (!IS_OK(song)) {
        m_Logo.phase = LOGO_FAILED;
        return song;
    }
    Audio_StartSong();
    for (size_t i = 0; i < ARRAY_SIZE(m_Pyros); i++) {
        m_Pyros[i].alive = false;
        m_Pyros[i].age = 0;
    }
    return OK;
}

bool Logo_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Logo.assets != nullptr && m_Logo.phase != LOGO_FAILED);
    while (true) {
        switch (m_Logo.phase) {
        case LOGO_MEASURE:
            if (g_Audio->music == MUSIC_OFF) {
                Wait_ResetCount(m_Logo.clock);
            } else if (Audio_GetSongMeasure() < 2) {
                return false;
            }
            M_Ready(sample);
            break;
        case LOGO_DRAW:
            M_Draw(sample);
            break;
        case LOGO_WAIT:
            if (m_Logo.clock->count1 < 2) {
                return false;
            }
            M_FinishFrame();
            break;
        case LOGO_FADE:
            if (!Palette_UpdateFade(&m_Logo.fade, m_Logo.clock)) {
                return false;
            }
            m_Logo.phase = LOGO_COMPLETE;
            break;
        case LOGO_COMPLETE:
            return true;
        case LOGO_FAILED:
            ASSERT(false);
        }
    }
}

void Logo_End(void)
{
    memset(&m_Logo, 0, sizeof(m_Logo));
}
