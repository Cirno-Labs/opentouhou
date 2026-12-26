#include "replay/dosbox/dosbox.h"
#include "replay/th04/harness.h"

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
        "CD \\TOUHOU\\GENSO",
        // A run starts without the image's saves; a case that needs them
        // stages them. The overlay takes the deletions.
        TH04_SAVES(M_HIDE)
        // Then copies the staged saves over them.
        ("IF EXIST C:\\MIKO.CFG COPY /B /Y C:\\MIKO.CFG "
         "D:\\TOUHOU\\GENSO\\MIKO.CFG"),
        ("IF EXIST C:\\GENSOU.SCR COPY /B /Y C:\\GENSOU.SCR "
         "D:\\TOUHOU\\GENSO\\GENSOU.SCR"),
        "ZUN -I",
        "ZUN -S",
        "PMD86 /M8 /V0 /E2 /K",
        "OP.EXE",
    };
    const DOSBOX_PROGRAM program = {
        .files = files,
        .file_count = ARRAY_SIZE(files),
        .commands = commands,
        .command_count = ARRAY_SIZE(commands),
        .library = "th04dosbox.so",
        .font = "th04-font.bmp",
    };
    return Dosbox_Launch(&program, argc, argv);
}
