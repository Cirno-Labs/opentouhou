#include "th02/screens/title.h"

#include "th02/assets/pictures.h"
#include "th02/audio.h"

#include <string.h>

typedef struct {
    SOUND_EFFECT force_effect;
    bool release_images;
    bool complete;
} TITLE_FLASH_EVENTS;

typedef struct {
    const TITLE_FLASH_IMAGE *images;
    uint8_t frame;
} TITLE_FLASH;

typedef enum {
    TITLE_PREPARE,
    TITLE_MENU_BACKGROUND,
    TITLE_BACKGROUND,
    TITLE_DOOR,
    TITLE_HOLD,
    TITLE_FLASHING,
    TITLE_CREDITS,
    TITLE_FADE_BEGIN,
    TITLE_FADE,
    TITLE_DONE,
} TITLE_PHASE;

typedef struct {
    const TITLE_ASSETS *assets;
    uint8_t demo_num;
    PALETTE_FADE fade;
    TITLE_PHASE phase;
    uint8_t door_step;
} TITLE;

static TITLE m_Title;
static TITLE_FLASH m_Flash;

static const char m_Zun[] = "ZUN";

static void M_Image(const TITLE_IMAGE *const image, const uint8_t page)
{
    Video_AccessPage(page);
    Palette_Import(image->palette);
    Palette_Show();
    Video_PutImage8(
        g_DrawClip, image->view.pixels, image->view.width, image->view.height,
        0, 0);
}

static void M_Door(void)
{
    const uint8_t step = m_Title.door_step++;
    if (step < 40) {
        const TEXT_CHARACTER space = { .code = ' ' };
        for (uint16_t y = 0; y < TRAM_ROWS; y++) {
            Text_PutCharacter(39 - step, y, &space, TRAM_WHITE);
            Text_PutCharacter(40 + step, y, &space, TRAM_WHITE);
        }
    }
    Palette_SetTone(200 - step * 2);
}

static void M_Credits(void)
{
    const GAIJI *const glyphs = m_Title.assets->glyphs;
    const TEXT_GAIJI zun = Text_ToGaiji(m_Zun);
    Palette_SetTone(200);
    Video_AccessPage(1);
    Draw_Gaiji(glyphs, 548, 384, 0xdf, 0, false);
    Draw_GaijiString(glyphs, 564, 384, 16, zun.glyphs, 0);
    Draw_Gaiji(glyphs, 544, 380, 0xdf, 6, false);
    Draw_GaijiString(glyphs, 560, 380, 16, zun.glyphs, 6);
    Video_CopyPage(0);
}

// Starts the 18-frame title flash, requesting the pillar effect first.
static TITLE_FLASH_EVENTS M_BeginFlash(
    const TITLE_FLASH_IMAGE images[TITLE_FLASH_IMAGE_COUNT])
{
    memset(&m_Flash, 0, sizeof(m_Flash));

    m_Flash.images = images;
    return (TITLE_FLASH_EVENTS) { .force_effect = SOUND_EFFECT_PILLAR };
}

// Advances the flash one frame; completion restores page zero.
static TITLE_FLASH_EVENTS M_AdvanceFlash(void)
{
    TITLE_FLASH_EVENTS events = { .force_effect = SOUND_EFFECT_NONE };
    if (m_Flash.frame == 18) {
        Video_ShowPage(0);
        m_Flash.images = nullptr;
        events.release_images = events.complete = true;
        return events;
    }
    const uint8_t frame = m_Flash.frame++;
    Video_ShowPage(1 - frame % 2);
    if (frame == 0 || frame == 5 || frame == 10) {
        const TITLE_FLASH_IMAGE *const image = &m_Flash.images[frame / 5];
        Video_PutImage8(
            g_DrawClip, image->pixels, image->width, image->height, 0, 0);
    }
    if (frame % 3 < 2) {
        Palette_SetTone(frame % 3 == 0 ? 150 : 100);
    }
    return events;
}

void Title_Init(void)
{
    memset(&m_Title, 0, sizeof(m_Title));
    memset(&m_Flash, 0, sizeof(m_Flash));
}

void Title_Begin(const TITLE_ASSETS *const assets, const uint8_t demo_num)
{
    Title_Init();
    m_Title.assets = assets;
    m_Title.demo_num = demo_num;
}

TITLE_EVENTS Title_Update(void)
{
    TITLE_EVENTS events = { .demo_num = m_Title.demo_num };
    if (m_Title.phase == TITLE_DONE) {
        events.wait = TITLE_COMPLETE;
        return events;
    }
    switch (m_Title.phase) {
    case TITLE_PREPARE:
        Text_Fill(' ', TRAM_BLACK | TRAM_REVERSE);
        m_Title.phase = TITLE_MENU_BACKGROUND;
        break;
    case TITLE_MENU_BACKGROUND:
        M_Image(&m_Title.assets->menu_background, 1);
        events.release_images = 1;
        m_Title.phase = TITLE_BACKGROUND;
        break;
    case TITLE_BACKGROUND:
        M_Image(&m_Title.assets->title_background, 0);
        events.release_images = 2;
        m_Title.phase = TITLE_DOOR;
        Palette_SetTone(200);
        break;
    case TITLE_DOOR:
        if (m_Title.door_step < 50) {
            M_Door();
            events.wait = TITLE_WAIT_FRAMES;
            events.count = 1;
            break;
        }
        Palette_SetTone(100);
        if (m_Title.demo_num == 0) {
            Audio_LoadSong(MUSIC_OP);
        }
        events.wait = TITLE_WAIT_FRAMES;
        events.count = 18;
        m_Title.phase = TITLE_HOLD;
        break;
    case TITLE_HOLD: {
        const TITLE_FLASH_EVENTS flash_events =
            M_BeginFlash(m_Title.assets->flash);
        Audio_ForceEffect(flash_events.force_effect);
        m_Title.phase = TITLE_FLASHING;
        break;
    }
    case TITLE_FLASHING: {
        const TITLE_FLASH_EVENTS flash_events = M_AdvanceFlash();
        if (flash_events.complete) {
            events.release_images = flash_events.release_images ? 0x1c : 0;
            m_Title.phase = TITLE_CREDITS;
        } else {
            events.wait = TITLE_WAIT_FRAMES;
            events.count = 1;
        }
        break;
    }
    case TITLE_CREDITS:
        M_Credits();
        if (m_Title.demo_num == 0) {
            Audio_StartSong();
        }
        m_Title.demo_num = 0;
        m_Title.phase = TITLE_FADE_BEGIN;
        break;
    case TITLE_FADE_BEGIN:
        Palette_Import(m_Title.assets->menu_palette);
        Palette_Show();
        Palette_BeginFade(&m_Title.fade, PALETTE_WHITE_IN, 6);
        events.wait = TITLE_WAIT_VSYNC;
        events.count = 1;
        m_Title.phase = TITLE_FADE;
        break;
    case TITLE_FADE:
        if (Palette_FadeVSync(&m_Title.fade)) {
            events.wait = TITLE_COMPLETE;
            m_Title.phase = TITLE_DONE;
        } else {
            events.wait = TITLE_WAIT_VSYNC;
            events.count = 1;
        }
        break;
    case TITLE_DONE:
        events.wait = TITLE_COMPLETE;
        break;
    }
    events.demo_num = m_Title.demo_num;
    return events;
}

static const char *const m_TitleFlashImages[] = {
    "opa.pi",
    "opb.pi",
    "opc.pi",
};

RESULT Title_LoadImage(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TITLE_IMAGE *const out)
{
    PI_IMAGE image;
    MUST(Pictures_LoadPi(files, path, VFS_STREAM, allocator, &image));
    FAIL_IF(
        image.width > VIDEO_WIDTH || image.height > VIDEO_HEIGHT
            || (image.width & 1) != 0,
        "Unsupported opening image dimensions: %s", path);
    out->view = (TITLE_FLASH_IMAGE) { image.pixels, (int16_t)image.width,
                                      (int16_t)image.height };
    memcpy(out->palette, image.palette, sizeof(out->palette));
    return OK;
}

RESULT Title_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    MUST(Title_LoadImage(files, "op2.pi", allocator, &assets->menu_background));
    MUST(Title_LoadImage(files, "op.pi", allocator, &assets->title_background));
    for (size_t i = 0; i < ARRAY_SIZE(m_TitleFlashImages); i++) {
        TITLE_IMAGE image;
        MUST(Title_LoadImage(files, m_TitleFlashImages[i], allocator, &image));
        assets->flash[i] = image.view;
    }

    uint8_t colors[16][3];
    for (size_t i = 0; i < 16; i++) {
        const GFX_COLOR color = assets->title_background.palette[i];
        colors[i][0] = color.red;
        colors[i][1] = color.green;
        colors[i][2] = color.blue;
    }
    READER rgb;
    MUST(Vfs_Open(files, "op.rgb", VFS_STREAM, &rgb));
    const RESULT result = Pictures_ReadPalette(&rgb, colors);
    Reader_Close(&rgb);
    MUST(result);
    for (size_t i = 0; i < 16; i++) {
        assets->menu_palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    return OK;
}
