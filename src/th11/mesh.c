#include "th11/mesh.h"

#include "core/base/color.h"
#include "core/base/memory.h"

#include <string.h>

static void M_Publish(MESH *const mesh)
{
    for (int32_t row = 0; row + 1 < mesh->rows; row++) {
        ANM_VM *const vm = Anm_Find(mesh->ids[row]);
        if (vm == nullptr || vm->strip == nullptr) {
            continue;
        }
        const ANM_VERTEX *const source = &mesh->vertices[row * mesh->columns];
        for (int32_t column = 0; column < mesh->columns; column++) {
            vm->strip[column * 2] = source[column];
            vm->strip[column * 2 + 1] = source[column + mesh->columns];
        }
    }
}

static void M_Draw(ANM_VM *const vm)
{
    M_Publish(vm->draw_arg);
}

static void M_Refresh(MESH *const mesh)
{
    for (int32_t i = 0; i < mesh->rows * mesh->columns; i++) {
        ANM_VERTEX *const vertex = &mesh->vertices[i];
        vertex->pos = mesh->positions[i];
        vertex->u = (float)(vertex->pos.x / 640.0);
        vertex->v = (float)(vertex->pos.y / 480.0);
        if (vertex->u < 0.0f) {
            vertex->u = 0.0f;
        }
        if (vertex->v < 0.0f) {
            vertex->v = 0.0f;
        }
    }
}

RESULT Mesh_Create(
    MESH *const mesh, const int32_t rows, const int32_t columns,
    const bool alternate)
{
    memset(mesh, 0, sizeof(*mesh));
    FAIL_IF(rows < 2 || columns < 2, "Mesh dimensions must be at least two");
    const ANM_FILE *const file = Anm_GetFile(0);
    const int32_t script = alternate ? 82 : 81;
    FAIL_IF(
        file == nullptr || file->script_count <= script,
        "Mesh requires text animation scripts");
    mesh->rows = rows;
    mesh->columns = columns;
    mesh->ids = Mem_AllocArrZ((size_t)rows - 1, sizeof(ANM_ID));
    const size_t count = (size_t)rows * (size_t)columns;
    mesh->vertices = Mem_AllocArrZ(count, sizeof(ANM_VERTEX));
    mesh->positions = Mem_AllocArrZ(count, sizeof(VEC3));
    for (int32_t row = 0; row + 1 < rows; row++) {
        mesh->ids[row] =
            Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, 0, script, alternate ? 28 : 27);
        ANM_VM *const vm = Anm_Find(mesh->ids[row]);
        if (vm == nullptr) {
            Mesh_Destroy(mesh);
            return FAIL("Cannot create mesh row animation");
        }
        Mem_Free(vm->strip);
        vm->strip = Mem_AllocArrZ((size_t)columns * 2, sizeof(ANM_VERTEX));
        vm->strip_capacity = columns;
        if (columns > 2 || alternate) {
            vm->int_vars[0] = columns;
        }
        vm->draw_mode =
            columns > 2 ? ANM_DRAW_MODE_STRIP_ALT : ANM_DRAW_MODE_UNROTATED;
        vm->on_draw = M_Draw;
        vm->draw_arg = mesh;
        vm->blend_mode = ANM_BLEND_ALPHA;
        for (int32_t column = 0; column < columns * 2; column++) {
            vm->strip[column].w = 1.0f;
            vm->strip[column].color = COLOR_WHITE;
        }
    }
    return OK;
}

void Mesh_Destroy(MESH *const mesh)
{
    for (int32_t row = 0; row + 1 < mesh->rows; row++) {
        ANM_VM *const vm = Anm_Find(mesh->ids[row]);
        if (vm != nullptr) {
            vm->on_draw = nullptr;
            vm->draw_arg = nullptr;
        }
        Anm_Remove(&mesh->ids[row]);
    }
    Mem_Free(mesh->ids);
    Mem_Free(mesh->vertices);
    Mem_Free(mesh->positions);
    memset(mesh, 0, sizeof(*mesh));
}

void Mesh_Reset(
    MESH *const mesh, const float x, const float y, const float width,
    const float height)
{
    if (mesh->rows == 0) {
        return;
    }
    const float step_x = width / (float)(mesh->rows - 1);
    const float step_y = height / (float)(mesh->columns - 1);
    VEC3 position = { (float)(x + 192.0 + 32.0), (float)(y + 16.0), 0.0f };
    const float origin_y = position.y;
    int32_t index = 0;
    for (int32_t row = 0; row < mesh->rows; row++) {
        for (int32_t column = 0; column < mesh->columns; column++, index++) {
            mesh->positions[index] = position;
            mesh->vertices[index].color = COLOR_WHITE;
            mesh->vertices[index].w = 1.0f;
            position.y += step_y;
        }
        position.y = origin_y;
        position.x += step_x;
    }
    M_Refresh(mesh);
    M_Publish(mesh);
}
