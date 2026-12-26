#include "replay/dosbox/dosbox.h"
#include "replay/th05/harness.h"

#include "core/base/utils.h"

#define M_HIDE(name) "IF EXIST " name " DEL " name,

int main(int argc, char **argv)
{
    static const DOSBOX_FILE files[] = {
        { nullptr, "203551f70917389ac608836f9e202468ebea1a4f" },
    };
    static const char *const commands[] = {
        "IMGMOUNT D C:\\" DOSBOX_IMAGE_FILE " -t hdd -fs fat -o cow",
        "D:",
        "CD \\TOUHOU\\KAIKI",
        // A run starts without the image's saves; a case that needs them
        // stages them. The overlay takes the deletions.
        TH05_SAVES(M_HIDE)
        // Then copies the staged saves over them.
        ("IF EXIST C:\\MIKO.CFG COPY /B /Y C:\\MIKO.CFG "
         "D:\\TOUHOU\\KAIKI\\MIKO.CFG"),
        ("IF EXIST C:\\GENSOU.SCR COPY /B /Y C:\\GENSOU.SCR "
         "D:\\TOUHOU\\KAIKI\\GENSOU.SCR"),
        "ZUN -G",
        "ZUN -S",
        "ZUN -I",
        "PMD86 /M8 /V0 /E2 /K",
        "OP.EXE",
    };
    const DOSBOX_PROGRAM program = {
        .files = files,
        .file_count = ARRAY_SIZE(files),
        .commands = commands,
        .command_count = ARRAY_SIZE(commands),
        .library = "th05dosbox.so",
        .font = "th05-font.bmp",
    };
    return Dosbox_Launch(&program, argc, argv);
}
