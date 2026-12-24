#include "th01/assets/translator/apply.h"

#include "core/base/utils.h"
#include "core/image.h"
#include "pc98/zun/pi_paste.h"

typedef struct {
    const char *path;
    PI_IMAGE *picture;
} M_PICTURE;

static void M_Paste(
    const TRANSLATION_EDIT *const edit, VFS *const files,
    const ALLOCATOR *const allocator, PI_IMAGE *const picture)
{
    if (!Vfs_Exists(files, edit->image.path)) {
        TranslationEdit_Warn(edit, "no such image file");
        return;
    }
    READER reader;
    if (!Result_Ignore(
            Vfs_Open(files, edit->image.path, VFS_IN_MEMORY, &reader))) {
        TranslationEdit_Warn(edit, "the image file cannot be read");
        return;
    }
    IMAGE image;
    const RESULT decoded = Image_Decode(&reader, allocator, &image);
    Reader_Close(&reader);
    if (!Result_Ignore(decoded)) {
        TranslationEdit_Warn(edit, "the image file cannot be decoded");
        return;
    }
    PiPaste_Image(picture, &image, edit->image.x, edit->image.y);
    Image_Free(&image);
}

static void M_Apply(
    const TRANSLATION *const translation, const char *const path,
    VFS *const files, const ALLOCATOR *const allocator, PI_IMAGE *const picture)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(translation, path);
    for (int32_t i = 0; file != nullptr && i < file->edits.count; i++) {
        const TRANSLATION_EDIT *const edit = &file->edits.items[i];
        if (edit->kind == TRANSLATION_EDIT_IMAGE) {
            M_Paste(edit, files, allocator, picture);
        } else {
            TranslationEdit_Warn(edit, "this file takes only images");
        }
    }
}

RESULT Translator_Apply(
    const TRANSLATION *const translation, VFS *const files,
    const ALLOCATOR *const allocator, PROGRAM_ASSETS *const assets)
{
    if (translation == nullptr) {
        return OK;
    }
    // The pictures that keep the path of their loader. The stage
    // backgrounds take the paths that the stage groups name.
    PI_IMAGE *const sheets = assets->ending.sheets;
    const M_PICTURE pictures[] = {
        { "REIIDEN2.grp", &assets->title.title },
        { "REIIDEN3.grp", &assets->title.revealed },
        { "op_win.grp", &assets->title.window },
        { "GAME_O.GRP", &assets->name_entry.gameover },
        { "ED1A.GRP", &sheets[0] },
        { "ED1B.GRP", &sheets[1] },
        { "ED1C.GRP", &sheets[2] },
        { "ED1D.GRP", &sheets[3] },
        { "ED1E.GRP", &sheets[4] },
        { "ED2A.GRP", &sheets[5] },
        { "ED3A.GRP", &sheets[6] },
        { "ED3B.GRP", &sheets[7] },
        { "ED4A.GRP", &sheets[8] },
        { "ED5A.GRP", &sheets[9] },
        { "ED5B.GRP", &sheets[10] },
        { "ED5C.GRP", &sheets[11] },
        { "ENDB_A.GRP", &sheets[12] },
        { "ENDB_B.GRP", &sheets[13] },
        { "ENDM_A.GRP", &sheets[14] },
    };
    for (size_t i = 0; i < ARRAY_SIZE(pictures); i++) {
        const M_PICTURE *const entry = &pictures[i];
        M_Apply(translation, entry->path, files, allocator, entry->picture);
    }
    GAMEPLAY_ASSETS *const gameplay = &assets->gameplay;
    for (int32_t i = 0; i < STAGE_GROUP_COUNT; i++) {
        const char *const path = gameplay->groups[i].background;
        M_Apply(translation, path, files, allocator, &gameplay->backgrounds[i]);
    }
    return OK;
}
