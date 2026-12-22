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
