#include "th04/scenes/logo.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/logo2.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    LOGO_MEASURE,
    LOGO_DRAW,
    LOGO_WAIT,
    LOGO_FADE,
    LOGO_COMPLETE,
    LOGO_FAILED,
} LOGO_PHASE;

static LOGO2 m_Fireworks;

static struct {
    const LOGO2_ASSETS *assets;
    FADE fade;
    uint8_t colors[15][3];
    LOGO_PHASE phase;
    uint16_t frame;
    uint8_t page;
    uint8_t fade_in;
    uint8_t fade_out;
    bool skip;
} m_Logo;

static void M_DrawFireworks(void)
{
    for (uint16_t i = 0; i < m_Fireworks.sprite_count; i++) {
        const LOGO2_SPRITE *const sprite = &m_Fireworks.sprites[i];
        Draw_ClippedPattern(
            sprite->bank, sprite->pattern, sprite->x, sprite->y);
    }
    for (uint16_t i = 0; i < m_Fireworks.explosions; i++) {
        Audio_PlayEffect(AUDIO_EFFECT_EXPLOSION);
    }
}

static void M_Draw(const INPUT_SAMPLE *const sample)
{
    Input_Accumulate(sample);
    if (g_Input->actions != 0) {
        m_Logo.skip = true;
    }
    Logo2_Tick(&m_Fireworks, m_Logo.assets, m_Logo.frame);
    Draw_Picture(&m_Logo.assets->picture, 0, 0, UINT16_MAX);
    M_DrawFireworks();
    Input_KeepSample(sample);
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
    Input_KeepSample(sample);
    m_Logo.phase = LOGO_DRAW;
}

static void M_FinishFrame(void)
{
    Wait_ResetFrame();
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
        Fade_Begin(&m_Logo.fade, PALETTE_FADE_TO_BLACK, 1);
        m_Logo.phase = LOGO_FADE;
    }
}

static RESULT M_Begin(const SCENE from)
{
    const LOGO2_ASSETS *const assets = &g_Assets->opening.logo;
    ASSERT(m_Logo.assets == nullptr && assets->picture.pixels != nullptr);
    memset(&m_Logo, 0, sizeof(m_Logo));
    m_Logo.assets = assets;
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
    const RESULT song = Audio_LoadSong(MUSIC_LOGO);
    if (!IS_OK(song)) {
        m_Logo.phase = LOGO_FAILED;
        return song;
    }
    Audio_StartSong();
    Logo2_Init(&m_Fireworks);
    return OK;
}

static bool M_Step(const INPUT_SAMPLE *const sample)
{
    while (true) {
        switch (m_Logo.phase) {
        case LOGO_MEASURE:
            if (!Audio_IsMusicOn()) {
                Wait_ResetFrame();
            } else if (Audio_GetSongMeasure() < 2) {
                return false;
            }
            M_Ready(sample);
            break;
        case LOGO_DRAW:
            M_Draw(sample);
            break;
        case LOGO_WAIT:
            if (Wait_Frames() < 2) {
                return false;
            }
            M_FinishFrame();
            break;
        case LOGO_FADE:
            if (!Fade_Update(&m_Logo.fade)) {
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

static void M_Update(void)
{
    ASSERT(m_Logo.assets != nullptr);
    if (m_Logo.phase == LOGO_FAILED) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (M_Step(g_InputSample)) {
        Session_MarkLogoShown();
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static void M_End(const SCENE next)
{
    memset(&m_Logo, 0, sizeof(m_Logo));
}

const SCENE_STRATEGY g_SceneLogo = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
