#include "th02/assets/loaders/pictures.h"

#include "th02/display/video.h"

#include <string.h>

RESULT Pictures_LoadPi(
    VFS *const files, const char *const path, const VFS_MODE mode,
    const ALLOCATOR *const allocator, PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, mode, &reader));
    const RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    return OK;
}

RESULT Pictures_LoadBackdrop(
    VFS *const files, const ALLOCATOR *const allocator,
    STAGE_BACKDROP *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(Vfs_Open(files, "eye.pi", VFS_IN_MEMORY, &reader));
    out->allocator = *allocator;
    RESULT result = Pi_Load(&reader, allocator, &out->image);
    Reader_Close(&reader);
    if (IS_OK(result) && (out->image.width != 256 || out->image.height != 80)) {
        result = FAIL("EYE.PI must be 256 by 80 pixels");
    }
    if (!IS_OK(result)) {
        Pictures_FreeBackdrop(out);
    }
    return result;
}

void Pictures_FreeBackdrop(STAGE_BACKDROP *const backdrop)
{
    if (backdrop->image.pixels != nullptr) {
        Allocator_Free(
            &backdrop->allocator, backdrop->image.pixels,
            (size_t)backdrop->image.width * backdrop->image.height);
    }
    memset(backdrop, 0, sizeof(*backdrop));
}

RESULT Pictures_ReadPalette(READER *const reader, uint8_t colors[16][3])
{
    MUST(Reader_Result(reader));
    const size_t remaining = Reader_Remaining(reader);
    const size_t count = remaining < 48 ? remaining : 48;
    for (size_t i = 0; i < count; i++) {
        const uint8_t channel = Reader_ReadU8(reader);
        if (Reader_Failed(reader)) {
            break;
        }
        colors[i / 3][i % 3] = channel;
    }
    for (size_t i = 0; i < 16; i++) {
        for (size_t channel = 0; channel < 3; channel++) {
            const uint8_t value = colors[i][channel];
            colors[i][channel] = (uint8_t)(value | (value << 4));
        }
    }
    return Reader_Result(reader);
}

static const struct {
    const char *path;
    int32_t width;
    int32_t height;
} m_Images[ENDING_IMAGE_COUNT] = {
    [ENDING_IMAGE_STORY_1] = { "ed01.pi", 640, 400 },
    [ENDING_IMAGE_STORY_2] = { "ed02.pi", 640, 400 },
    [ENDING_IMAGE_STORY_3] = { "ed03.pi", 640, 400 },
    [ENDING_IMAGE_STORY_4] = { "ed04.pi", 640, 400 },
    [ENDING_IMAGE_STORY_5] = { "ed05.pi", 640, 400 },
    [ENDING_IMAGE_CREDITS_1] = { "ed06.pi", 640, 400 },
    [ENDING_IMAGE_CREDITS_2] = { "ed07.pi", 640, 400 },
    [ENDING_IMAGE_CREDITS_3] = { "ed08.pi", 640, 400 },
    [ENDING_IMAGE_VERDICT] = { "ed09.pi", 640, 400 },
    [ENDING_IMAGE_ALL_CLEAR] = { "all.pi", 640, 400 },
    [ENDING_IMAGE_EXTRA_UNLOCK] = { "but.pi", 288, 160 },
    [ENDING_IMAGE_EXTRA_CLEAR] = { "extra.pi", 320, 160 },
};

static const char *const m_Colors[ENDING_COLOR_COUNT] = {
    [ENDING_COLOR_CREDITS_1_B] = "ed06b.rgb",
    [ENDING_COLOR_CREDITS_1_C] = "ed06c.rgb",
    [ENDING_COLOR_CREDITS_2_A] = "ed07a.rgb",
    [ENDING_COLOR_CREDITS_2_B] = "ed07b.rgb",
    [ENDING_COLOR_CREDITS_3_A] = "ed08a.rgb",
    [ENDING_COLOR_CREDITS_3_B] = "ed08b.rgb",
    [ENDING_COLOR_CREDITS_3_C] = "ed08c.rgb",
    [ENDING_COLOR_STORY_3] = "ed03a.rgb",
};

static RESULT M_LoadEnding(VFS *const files, ENDING_IMAGES *const out)
{
    for (size_t i = 0; i < ENDING_IMAGE_COUNT; i++) {
        READER reader;
        MUST(Vfs_Open(files, m_Images[i].path, VFS_IN_MEMORY, &reader));
        const RESULT result =
            Pi_Load(&reader, &out->allocator, &out->images[i]);
        Reader_Close(&reader);
        MUST(result, "%s", m_Images[i].path);
        FAIL_IF(
            out->images[i].width != m_Images[i].width
                || out->images[i].height != m_Images[i].height,
            "Invalid ending image dimensions: %s", m_Images[i].path);
    }
    for (size_t i = 0; i < ENDING_COLOR_COUNT; i++) {
        READER reader;
        MUST(Vfs_Open(files, m_Colors[i], VFS_IN_MEMORY, &reader));
        ENDING_COLOR_DATA *const color = &out->colors[i];
        const size_t available = Reader_Remaining(&reader);
        color->size = (uint8_t)(available < 48 ? available : 48);
        Reader_ReadBytes(&reader, color->bytes, color->size);
        const RESULT result = Reader_Result(&reader);
        Reader_Close(&reader);
        MUST(result, "%s", m_Colors[i]);
    }
    return OK;
}

static void M_FreeEnding(ENDING_IMAGES *const images)
{
    for (size_t i = 0; i < ENDING_IMAGE_COUNT; i++) {
        PI_IMAGE *const image = &images->images[i];
        if (image->pixels != nullptr) {
            Allocator_Free(
                &images->allocator, image->pixels,
                (size_t)image->width * image->height);
        }
    }
    memset(images, 0, sizeof(*images));
}

RESULT Pictures_LoadEnding(
    VFS *const files, const ALLOCATOR *const allocator,
    ENDING_IMAGES *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadEnding(files, out);
    if (!IS_OK(result)) {
        M_FreeEnding(out);
    }
    return result;
}

RESULT Pictures_LoadPicture(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    PICTURE *const out)
{
    PI_IMAGE image;
    MUST(Pictures_LoadPi(files, path, VFS_STREAM, allocator, &image));
    FAIL_IF(
        image.width > VIDEO_WIDTH || image.height > VIDEO_HEIGHT
            || (image.width & 1) != 0,
        "Unsupported opening image dimensions: %s", path);
    out->view = (PICTURE_VIEW) {
        image.pixels,
        (int16_t)image.width,
        (int16_t)image.height,
    };
    memcpy(out->palette, image.palette, sizeof(out->palette));
    return OK;
}
