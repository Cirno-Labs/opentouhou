#include "th03/screens/title.h"

#include "th03/audio.h"
#include "th03/display/draw.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"

#include <string.h>

typedef enum {
    TITLE_SHIFT,
    TITLE_BACKGROUND_FADE,
    TITLE_PAUSE,
    TITLE_FIRST_FLASH,
    TITLE_PICTURE_WHITE,
    TITLE_PICTURE_NORMAL,
    TITLE_SECOND_FLASH,
    TITLE_FAST_FADE,
    TITLE_COMPLETE,
} TITLE_PHASE;

typedef struct {
    const PI_IMAGE *title;
    const PI_IMAGE *background;
    WAIT_CLOCK *clock;
    WAIT wait;
    TITLE_PHASE phase;
    uint16_t step;
    uint16_t brightness;
    uint16_t shifts[2];
    uint8_t page;
} TITLE;

static TITLE m_Title;
static const CLIP m_Screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };

static void M_Wait(const uint16_t frames)
{
    Wait_Delay(&m_Title.wait, m_Title.clock, frames);
}

static void M_TitlePage(const uint8_t page, const uint16_t shift)
{
    Video_AccessPage(page);
    Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 15);
    Draw_Picture(m_Title.title, -(int16_t)shift, 0, false);
}

static void M_Background(const uint8_t page)
{
    Video_AccessPage(page);
    Draw_Picture(m_Title.background, 0, 0, false);
}

static void M_Gray(const uint8_t index, const uint16_t value)
{
    Palette_SetColor(index, (uint8_t)value, (uint8_t)value, (uint8_t)value);
    Palette_Show();
}

static void M_Fast(void)
{
    m_Title.phase = TITLE_FAST_FADE;
    Video_ShowPage(0);
    M_Background(1);
    M_Background(0);
    Palette_Import(m_Title.background->palette);
    Palette_SetTone(0);
    m_Title.brightness = 4;
    Audio_StartSong();
}

void Title_Begin(
    const PI_IMAGE *const title, const PI_IMAGE *const background,
    SESSION *const session, WAIT_CLOCK *const clock)
{
    memset(&m_Title, 0, sizeof(m_Title));
    m_Title.title = title;
    m_Title.background = background;
    m_Title.clock = clock;
    Audio_StopSong();
    Audio_LoadSong(MUSIC_OP);
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    if (session->fast_title) {
        session->fast_title = false;
        M_Fast();
    } else {
        session->fast_title = true;
        m_Title.shifts[0] = 2;
        M_TitlePage(1, 0);
        M_TitlePage(0, 2);
        Palette_Import(title->palette);
        M_Gray(15, 0);
        M_Gray(11, 0);
        Video_ShowPage(1);
    }
    M_Wait(1);
}

void Title_BeginReturn(
    const PI_IMAGE *const title, const PI_IMAGE *const background,
    WAIT_CLOCK *const clock)
{
    memset(&m_Title, 0, sizeof(m_Title));
    m_Title.title = title;
    m_Title.background = background;
    m_Title.clock = clock;
    Audio_StopSong();
    Audio_LoadSong(MUSIC_OP);
    Video_SetMode(VIDEO_400_LINES);
    Text_Clear(TEXT_WHITE);
    Palette_SetTone(0);
    M_Fast();
    M_Wait(1);
}

bool Title_Update(void)
{
    if (m_Title.phase == TITLE_COMPLETE) {
        return true;
    }
    if (!Wait_Ready(&m_Title.wait, m_Title.clock, false, 0)) {
        return false;
    }
    while (true) {
        switch (m_Title.phase) {
        case TITLE_SHIFT:
            M_Gray(15, m_Title.brightness);
            if (m_Title.brightness <= 128) {
                M_Gray(11, m_Title.brightness);
            }
            if (m_Title.brightness <= 100) {
                Palette_SetTone((int16_t)m_Title.brightness);
            }
            m_Title.brightness += 2;
            Video_ShowPage(m_Title.page);
            m_Title.page ^= 1;
            m_Title.shifts[m_Title.page] += 4;
            M_TitlePage(m_Title.page, m_Title.shifts[m_Title.page]);
            if (++m_Title.step < 72) {
                M_Wait(1);
                return false;
            }
            m_Title.phase = TITLE_BACKGROUND_FADE;
            break;
        case TITLE_BACKGROUND_FADE:
            if (m_Title.brightness < 255) {
                M_Gray(15, m_Title.brightness);
                m_Title.brightness += 2;
                M_Wait(1);
                return false;
            }
            m_Title.phase = TITLE_PAUSE;
            m_Title.step = 0;
            M_Wait(16);
            return false;
        case TITLE_PAUSE:
            m_Title.phase = TITLE_FIRST_FLASH;
            Palette_SetTone(200);
            M_Wait(1);
            return false;
        case TITLE_FIRST_FLASH:
            m_Title.step++;
            if (m_Title.step < 16) {
                Palette_SetTone((m_Title.step & 1) != 0 ? 100 : 200);
                M_Wait(1);
                return false;
            }
            m_Title.phase = TITLE_PICTURE_WHITE;
            Palette_SetTone(200);
            Audio_StartSong();
            Video_ShowPage(0);
            M_Background(0);
            Palette_Import(m_Title.background->palette);
            Palette_Show();
            M_Wait(1);
            return false;
        case TITLE_PICTURE_WHITE:
            m_Title.phase = TITLE_PICTURE_NORMAL;
            Palette_SetTone(100);
            M_Wait(1);
            return false;
        case TITLE_PICTURE_NORMAL:
            m_Title.phase = TITLE_SECOND_FLASH;
            m_Title.step = 0;
            Palette_SetTone(200);
            M_Wait(1);
            return false;
        case TITLE_SECOND_FLASH:
            m_Title.step++;
            if (m_Title.step < 16) {
                Palette_SetTone((m_Title.step & 1) != 0 ? 100 : 200);
                M_Wait(1);
                return false;
            }
            M_Background(1);
            Video_AccessPage(0);
            m_Title.phase = TITLE_COMPLETE;
            break;
        case TITLE_FAST_FADE:
            if (m_Title.brightness <= 100) {
                Palette_SetTone((int16_t)m_Title.brightness);
                m_Title.brightness += 4;
                M_Wait(1);
                return false;
            }
            m_Title.phase = TITLE_COMPLETE;
            break;
        case TITLE_COMPLETE:
            return true;
        }
    }
}
