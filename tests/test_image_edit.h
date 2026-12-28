#pragma once

// Builds what an image test pastes from: a test directory that holds one
// PNG, mounted as the images folder of the game's files.

#include "core/image.h"
#include "core/vfs.h"

// Prepares the test directory name, writes image there as the image of the
// data file path unless image is nullptr, and mounts the directory as the
// folder images of the files that it returns. path names no folder. Stops
// the test when any step fails.
VFS *TestImageEdit_Begin(
    const char *name, const char *path, const IMAGE *image);

// Destroys files.
void TestImageEdit_End(VFS *files);
