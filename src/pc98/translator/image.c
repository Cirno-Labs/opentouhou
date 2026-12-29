#include "pc98/translator/image.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"

static struct {
    VFS *files;
    const char *folder;
} m_Use;

static bool M_Decode(
    const char *const path, READER *const reader, IMAGE *const out)
{
    if (!Result_Ignore(Image_Decode(reader, &g_HeapAllocator, out))) {
        LOG_WARNING("%s skipped: the file cannot be decoded", path);
        return false;
    }
    return true;
}

static bool M_HasClear(const IMAGE *const image)
{
    const size_t count = (size_t)image->width * (size_t)image->height;
    for (size_t i = 0; i < count; i++) {
        if (TranslatorImage_Pixel(&image->pixels[i * 4])
            == TRANSLATOR_PIXEL_CLEAR) {
            return true;
        }
    }
    return false;
}

void TranslatorImage_Use(VFS *const files, const char *const folder)
{
    m_Use.files = files;
    m_Use.folder = folder;
}

// What TranslatorImage_Load passes M_PasteLayer for each copy.
typedef struct {
    const char *file;
    int32_t width;
    int32_t height;
    bool transparent;
    TRANSLATOR_IMAGE *paste;
    void *target;
} M_LAYER;

// Pastes one copy of the image onto the target.
static RESULT M_PasteLayer(
    void *const user, const char *const source_name, READER *const reader)
{
    const M_LAYER *const layer = user;
    IMAGE source;
    if (!M_Decode(layer->file, reader, &source)) {
        return OK;
    }
    if (source.width != layer->width || source.height != layer->height) {
        LOG_WARNING(
            "%s skipped: it is %dx%d, and the data file %dx%d (%s)",
            layer->file, source.width, source.height, layer->width,
            layer->height, source_name);
    } else {
        if (!layer->transparent && M_HasClear(&source)) {
            LOG_WARNING(
                "%s: #FF00FF pixels keep the data file's, which has no "
                "transparency (%s)",
                layer->file, source_name);
        }
        layer->paste(layer->target, &source);
    }
    Image_Free(&source);
    return OK;
}

void TranslatorImage_Load(
    const char *const path, const int32_t width, const int32_t height,
    const bool transparent, TRANSLATOR_IMAGE *const paste, void *const target)
{
    if (m_Use.files == nullptr) {
        return;
    }
    char *const file = m_Use.folder[0] != '\0'
        ? Str_Format("%s/images/%s.png", m_Use.folder, path)
        : Str_Format("images/%s.png", path);
    M_LAYER layer = {
        .file = file,
        .width = width,
        .height = height,
        .transparent = transparent,
        .paste = paste,
        .target = target,
    };
    // A translation's kept pixels show a copy under it, such as a plate.
    const RESULT result =
        Vfs_OpenEach(m_Use.files, file, VFS_IN_MEMORY, M_PasteLayer, &layer);
    if (!Result_Ignore(result)) {
        LOG_WARNING("%s skipped: the file cannot be read", file);
    }
    Mem_Free(file);
}

TRANSLATOR_PIXEL TranslatorImage_Pixel(const uint8_t *const rgba)
{
    if (rgba[3] < 128) {
        return TRANSLATOR_PIXEL_KEEP;
    }
    const bool magenta = rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 255;
    return magenta ? TRANSLATOR_PIXEL_CLEAR : TRANSLATOR_PIXEL_COLOR;
}

uint8_t TranslatorImage_NearestColor(
    const GFX_COLOR palette[16], const int32_t first, const uint8_t *const rgb)
{
    uint8_t nearest = (uint8_t)first;
    int32_t nearest_distance = INT32_MAX;
    for (int32_t i = first; i < 16; i++) {
        const int32_t red = palette[i].red - rgb[0];
        const int32_t green = palette[i].green - rgb[1];
        const int32_t blue = palette[i].blue - rgb[2];
        const int32_t distance = red * red + green * green + blue * blue;
        if (distance < nearest_distance) {
            nearest = (uint8_t)i;
            nearest_distance = distance;
        }
    }
    return nearest;
}
