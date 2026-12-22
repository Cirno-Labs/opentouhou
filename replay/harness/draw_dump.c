#include "replay/harness/draw_dump.h"

#include <string.h>

static void M_Float(FILE *const file, const float value)
{
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    fprintf(file, " %08x", (unsigned)bits);
}

static void M_Matrix(
    FILE *const file, const char *const name, const float *const matrix)
{
    fputs(name, file);
    if (matrix == nullptr) {
        fputs(" none\n", file);
        return;
    }
    for (int32_t i = 0; i < 16; i++) {
        M_Float(file, matrix[i]);
    }
    fputc('\n', file);
}

void DrawDump_Draw(
    FILE *const file, const int32_t index, const bool pretransformed,
    const float *const world, const float *const view,
    const float *const projection)
{
    fprintf(
        file, "draw %d pretransformed %d\n", (int)index,
        pretransformed ? 1 : 0);
    M_Matrix(file, "world", world);
    M_Matrix(file, "view", view);
    M_Matrix(file, "projection", projection);
}

void DrawDump_Stage(
    FILE *const file, const uint32_t factor, const uint32_t color_op,
    const uint32_t color_arg1, const uint32_t color_arg2,
    const uint32_t alpha_op, const uint32_t alpha_arg1,
    const uint32_t alpha_arg2)
{
    fprintf(
        file, "stage factor %08x color %x %x %x alpha %x %x %x\n",
        (unsigned)factor, (unsigned)color_op, (unsigned)color_arg1,
        (unsigned)color_arg2, (unsigned)alpha_op, (unsigned)alpha_arg1,
        (unsigned)alpha_arg2);
}

void DrawDump_Vertex(
    FILE *const file, const float x, const float y, const float z,
    const float u, const float v, const uint32_t color)
{
    fputs("vertex", file);
    M_Float(file, x);
    M_Float(file, y);
    M_Float(file, z);
    M_Float(file, u);
    M_Float(file, v);
    fprintf(file, " %08x\n", (unsigned)color);
}
