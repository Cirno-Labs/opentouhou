#include "th03/assets/loaders/winner.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/session.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/text/text_overlay.h"

#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 32

static RESULT M_Sprites(
    VFS *const files, const char *const path, const uint16_t count,
    const ALLOCATOR *const allocator, SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = SpriteAssets_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != 256 || out->height != 72 || out->count != count,
        "Invalid winner logo geometry: %s", path);
    return OK;
}

// Loads line of message from its 60 text bytes, or from the overlay text
// keyed "<message>.<line>", both from 0.
static RESULT M_Line(
    const TEXT_FONT *const font, const TEXT_OVERLAY *const overlay,
    const size_t message, const size_t line, const char bytes[60],
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    char key[M_KEY_SIZE];
    snprintf(key, sizeof(key), "%zu.%zu", message, line);
    const char *const override = TextOverlay_Find(overlay, key);
    if (override != nullptr) {
        return FontAssets_LoadText(font, override, allocator, out);
    }
    size_t length = 0;
    while (length < 60 && bytes[length] != '\0') {
        length++;
    }
    while (length != 0
           && (bytes[length - 1] == '\r' || bytes[length - 1] == '\n')) {
        length--;
    }
    char *text;
    MUST(Cp932_Decode(bytes, length, &text));
    const RESULT result = FontAssets_LoadText(font, text, allocator, out);
    Mem_Free(text);
    return result;
}

static RESULT M_Messages(
    READER *const reader, const TEXT_FONT *const font,
    const TEXT_OVERLAY *const overlay, const ALLOCATOR *const allocator,
    FONTS_TEXT out[11][3])
{
    FAIL_IF(
        Reader_Remaining(reader) != 11 * 3 * 60,
        "Invalid winner message extent");
    for (size_t message = 0; message < 11; message++) {
        for (size_t line = 0; line < 3; line++) {
            char bytes[60];
            Reader_ReadBytes(reader, bytes, sizeof(bytes));
            MUST(Reader_Result(reader));
            FONTS_TEXT *const text = &out[message][line];
            MUST(M_Line(font, overlay, message, line, bytes, allocator, text));
        }
    }
    return OK;
}

RESULT WinnerAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, WINNER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Sprites(files, "LOGO.CD2", 5, allocator, &out->logo));
    MUST(M_Sprites(files, "LOGO5.CDG", 1, allocator, &out->final_logo));
    MUST(Pictures_LoadPalette(files, "LOGO0.RGB", out->palette[0]));
    MUST(Pictures_LoadPalette(files, "LOGO1.RGB", out->palette[1]));
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        char path[16];
        snprintf(path, sizeof(path), "@%02zuTX.TXT", character);
        TEXT_OVERLAY *overlay = nullptr;
        MUST(TextOverlay_Load(files, path, &g_HeapAllocator, &overlay));
        READER reader;
        RESULT result = Vfs_Open(files, path, VFS_STREAM, &reader);
        if (IS_OK(result)) {
            FONTS_TEXT(*const messages)[3] = out->messages[character];
            result = M_Messages(&reader, font, overlay, allocator, messages);
            Reader_Close(&reader);
        }
        TextOverlay_Free(overlay);
        MUST(result, "%s", path);
    }
    return OK;
}
