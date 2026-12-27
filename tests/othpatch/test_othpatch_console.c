#include "othpatch/context.h"
#include "tests/test.h"

#include "core/base/memory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Returns what was written to out, and closes it. Mem_Free releases the
// text.
static char *M_Read(FILE *const out)
{
    const long size = ftell(out);
    rewind(out);
    char *const text = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(text, 1, (size_t)size, out) == (size_t)size);
    fclose(out);
    return text;
}

TEST(terminal_bar_redraws_one_line)
{
    APP_CONTEXT run = { .out = tmpfile(), .terminal = true };
    CONSOLE_BAR bar = { .run = &run, .label = "Patch", .width = 6 };
    Console_ReceiveBytes(&bar, nullptr, 0, 0);
    Console_ReceiveBytes(&bar, nullptr, 1024 * 1024, 2 * 1024 * 1024);
    Console_ReceiveBytes(&bar, nullptr, 1024 * 1024, 2 * 1024 * 1024);
    Console_ReceiveBytes(&bar, nullptr, 2 * 1024 * 1024, 2 * 1024 * 1024);
    Console_EndBytes(&bar, true);
    char *const text = M_Read(run.out);
    CHECK_EQ_STR(
        text,
        "\rPatch  [....................] 0 B"
        "\rPatch  [##########..........] 1.0/2.0 MB"
        "\rPatch  [####################] 2.0/2.0 MB\n");
    Mem_Free(text);
}

TEST(file_prints_the_size_that_arrived)
{
    APP_CONTEXT run = { .out = tmpfile() };
    CONSOLE_BAR bar = { .run = &run, .label = "Patch", .width = 6 };
    Console_ReceiveBytes(&bar, nullptr, 1024 * 1024, 2 * 1024 * 1024);
    Console_ReceiveBytes(&bar, nullptr, 2 * 1024 * 1024, 2 * 1024 * 1024);
    Console_EndBytes(&bar, true);
    char *const text = M_Read(run.out);
    CHECK_EQ_STR(text, "Patch: 2.0 MB\n");
    Mem_Free(text);
}

TEST(file_prints_how_far_a_failed_download_got)
{
    APP_CONTEXT run = { .out = tmpfile() };
    CONSOLE_BAR bar = { .run = &run, .label = "Patch", .width = 6 };
    Console_ReceiveBytes(&bar, nullptr, 1024 * 1024, 2 * 1024 * 1024);
    Console_EndBytes(&bar, false);
    char *const text = M_Read(run.out);
    CHECK_EQ_STR(text, "Patch: 1.0/2.0 MB\n");
    Mem_Free(text);
}

TEST(small_sizes_print_in_bytes_or_kilobytes)
{
    APP_CONTEXT run = { .out = tmpfile() };
    CONSOLE_BAR bytes = { .run = &run, .label = "A", .width = 1 };
    Console_ReceiveBytes(&bytes, nullptr, 512, 512);
    Console_EndBytes(&bytes, true);
    CONSOLE_BAR kilobytes = { .run = &run, .label = "B", .width = 1 };
    Console_ReceiveBytes(&kilobytes, nullptr, 3 * 1024, 12 * 1024);
    Console_EndBytes(&kilobytes, false);
    char *const text = M_Read(run.out);
    CHECK_EQ_STR(text, "A: 512 B\nB: 3/12 KB\n");
    Mem_Free(text);
}
