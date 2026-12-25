#include "pc98/translator/image.h"

static struct {
    const TRANSLATION *translation;
    VFS *files;
} m_Use;

static bool M_LoadSource(
    const TRANSLATION_EDIT *const edit, VFS *const files, IMAGE *const out)
{
    if (!Vfs_Exists(files, edit->image.path)) {
        TranslationEdit_Warn(edit, "no such image file");
        return false;
    }
    READER reader;
    if (!Result_Ignore(
            Vfs_Open(files, edit->image.path, VFS_IN_MEMORY, &reader))) {
        TranslationEdit_Warn(edit, "the image file cannot be read");
        return false;
    }
    const RESULT decoded = Image_Decode(&reader, &g_HeapAllocator, out);
    Reader_Close(&reader);
    if (!Result_Ignore(decoded)) {
        TranslationEdit_Warn(edit, "the image file cannot be decoded");
        return false;
    }
    return true;
}

void TranslatorImage_Use(const TRANSLATION *const translation, VFS *const files)
{
    m_Use.translation = translation;
    m_Use.files = files;
}

void TranslatorImage_Load(
    const char *const path, TRANSLATOR_IMAGE *const paste, void *const target)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(m_Use.translation, path);
    for (int32_t i = 0; file != nullptr && i < file->edits.count; i++) {
        const TRANSLATION_EDIT *const edit = &file->edits.items[i];
        if (edit->kind != TRANSLATION_EDIT_IMAGE) {
            TranslationEdit_Warn(edit, "this file takes only images");
            continue;
        }
        IMAGE source;
        if (M_LoadSource(edit, m_Use.files, &source)) {
            paste(target, &source, edit->image.x, edit->image.y);
            Image_Free(&source);
        }
    }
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
