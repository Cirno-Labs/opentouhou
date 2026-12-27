#include "othpatch/context.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"

#include <stdarg.h>
#include <string.h>

#define M_BAR_CELLS 20
#define M_MEGABYTE (1024.0 * 1024.0)

PRINTF_FORMAT(2, 3)
char *Console_Format(ARENA *const arena, const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char *const heap = Str_FormatV(fmt, args);
    va_end(args);
    char *const copy = Str_DupWith(Arena_Allocator(arena), heap);
    Mem_Free(heap);
    return copy;
}

PRINTF_FORMAT(3, 4)
void Console_Fail(
    FILE *const out, const RESULT result, const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(out, fmt, args);
    va_end(args);
    fputc('\n', out);
    Result_Ignore(result);
}

PRINTF_FORMAT(2, 3)
void Console_StartSection(APP_CONTEXT *const run, const char *const fmt, ...)
{
    if (run->sections > 0) {
        fputc('\n', run->out);
    }
    va_list args;
    va_start(args, fmt);
    vfprintf(run->out, fmt, args);
    va_end(args);
    fputc('\n', run->out);
    if (run->sections++ == 0) {
        fprintf(run->out, "Patches folder: %s\n", run->dir);
    }
}

int32_t Console_CountCodePoints(const char *const text)
{
    int32_t count = 0;
    for (const char *c = text; *c != '\0'; c++) {
        count += ((unsigned char)*c & 0xC0) != 0x80;
    }
    return count;
}

// Draws the bar on a terminal, filled to fraction, with amount after it.
// Formats a bar line: label padded to width code points, the cells
// filled to fraction, and amount.
static void M_FormatLine(
    char *const line, const size_t size, const char *const label,
    const int32_t width, const double fraction, const char *const amount)
{
    char cells[M_BAR_CELLS + 1];
    const int32_t filled = (int32_t)(CLAMP(fraction, 0.0, 1.0) * M_BAR_CELLS);
    for (int32_t i = 0; i < M_BAR_CELLS; i++) {
        cells[i] = i < filled ? '#' : '.';
    }
    cells[M_BAR_CELLS] = '\0';
    const int32_t padding = MAX(width - Console_CountCodePoints(label), 0);
    snprintf(
        line, size, "%s%*s [%s] %s", label, (int)padding, "", cells, amount);
}

static void M_DrawBar(
    CONSOLE_BAR *const bar, const double fraction, const char *const amount)
{
    if (!bar->run->terminal) {
        return;
    }
    char line[sizeof(bar->line)];
    M_FormatLine(line, sizeof(line), bar->label, bar->width, fraction, amount);
    if (strcmp(line, bar->line) == 0) {
        return;
    }
    snprintf(bar->line, sizeof(bar->line), "%s", line);
    fprintf(bar->run->out, "\r%s", line);
    fflush(bar->run->out);
}

static void M_EndBar(
    CONSOLE_BAR *const bar, const double fraction, const char *const amount,
    const char *const plain)
{
    if (bar->run->terminal) {
        M_DrawBar(bar, fraction, amount);
        fputc('\n', bar->run->out);
    } else {
        fprintf(bar->run->out, "%s: %s\n", bar->label, plain);
    }
}

// Formats the bytes of bar in the unit of the larger of received and
// expected: bytes below 1 KiB, kilobytes, or megabytes from 1 MiB on. Gives
// received alone while expected is 0 or with alone, else received/expected.
static void M_FormatBytes(
    const CONSOLE_BAR *const bar, const bool alone, char amount[64],
    double *const fraction)
{
    const bool known = bar->expected != 0 && !alone;
    *fraction = known ? (double)bar->received / (double)bar->expected : 0.0;
    const size_t largest = MAX(bar->received, bar->expected);
    if (largest < 1024) {
        if (known) {
            snprintf(amount, 64, "%zu/%zu B", bar->received, bar->expected);
        } else {
            snprintf(amount, 64, "%zu B", bar->received);
        }
        return;
    }
    const bool mega = largest >= (size_t)1024 * 1024;
    const double unit = mega ? M_MEGABYTE : 1024.0;
    const char *const name = mega ? "MB" : "KB";
    const char *const format = mega ? "%.1f" : "%.0f";
    char received[24];
    snprintf(received, sizeof(received), format, (double)bar->received / unit);
    if (!known) {
        snprintf(amount, 64, "%s %s", received, name);
        return;
    }
    char expected[24];
    snprintf(expected, sizeof(expected), format, (double)bar->expected / unit);
    snprintf(amount, 64, "%s/%s %s", received, expected, name);
}

void Console_ReceiveBytes(
    void *const context, const PATCH_FETCH *const fetch, const size_t received,
    const size_t expected)
{
    CONSOLE_BAR *const bar = context;
    bar->received = received;
    bar->expected = expected;
    char amount[64];
    double fraction;
    M_FormatBytes(bar, false, amount, &fraction);
    M_DrawBar(bar, fraction, amount);
}

void Console_EndBytes(CONSOLE_BAR *const bar, const bool arrived)
{
    if (arrived) {
        bar->expected = bar->received;
    }
    char amount[64];
    double fraction;
    M_FormatBytes(bar, false, amount, &fraction);
    char plain[64];
    double unused;
    M_FormatBytes(bar, arrived, plain, &unused);
    M_EndBar(bar, fraction, amount, plain);
}
