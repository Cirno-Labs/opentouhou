#include "replay/dosbox/dosbox.h"
#include "replay/th03/harness.h"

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
        "CD \\TOUHOU\\YUMEZIKU",
        // A run starts without the image's saves; a case that needs them
        // stages them. The overlay takes the deletions.
        TH03_SAVES(M_HIDE)
        // Then copies the staged saves over them.
        ("IF EXIST C:\\YUME.REF COPY /B /Y C:\\YUME.REF "
         "D:\\TOUHOU\\YUMEZIKU\\YUME.NEM"),
        "ZUN -2",
        "ZUN -4 -z",
        "ZUN -5",
        "PMD /M8 /V0 /E2 /K",
        "C:\\LAUNCH.COM",
    };
    const DOSBOX_PROGRAM program = {
        .files = files,
        .file_count = ARRAY_SIZE(files),
        .commands = commands,
        .command_count = ARRAY_SIZE(commands),
        .library = "th03dosbox.so",
        .font = "th03-font.bmp",
    };
    return Dosbox_Launch(&program, argc, argv);
}
