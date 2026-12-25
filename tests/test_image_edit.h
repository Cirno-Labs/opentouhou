#pragma once

// Builds what an image edit test pastes from: a test directory that holds
// translation.txt and one PNG, mounted as the game's files, and the
// translation loaded from it.

#include "core/image.h"
#include "core/text/translation.h"
#include "core/vfs.h"

typedef struct {
    VFS *files;
    TRANSLATION *translation;
} TEST_IMAGE_EDIT;

// Prepares the test directory name, writes translation there as
// translation.txt and image as image.png unless image is nullptr, mounts
// the directory and loads the translation from it. Stops the test when
// any step fails.
TEST_IMAGE_EDIT TestImageEdit_Begin(
    const char *name, const char *translation, const IMAGE *image);

// Frees the files and the translation of edit.
void TestImageEdit_End(TEST_IMAGE_EDIT *edit);
