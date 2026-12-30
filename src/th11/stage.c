#include "th11/stage.h"

#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/d3dx.h"
#include "th11/frame_timer.h"
#include "th11/game_time.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/screen_effect.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "core/vfs.h"
#include "stg/angle.h"

#include <stdio.h>
#include <string.h>

#define M_FIRST_SLOT 3
#define M_CALC_PRIORITY 12
#define M_DRAW_BACK_PRIORITY 2
#define M_DRAW_FRONT_PRIORITY 5
#define M_FRONT_LAYER 25 // the ANM layers drawn over objects 0 to 7
#define M_BACK_LAYER 26
#define M_FAR_LAYERS 8 // the object layers drawn before the ANM layers
#define M_NAME_OFFSET 0x10
#define M_NAME_SIZE 0x80
#define M_OBJECTS_OFFSET (M_NAME_OFFSET + M_NAME_SIZE)
#define M_QUADS_OFFSET 0x1c
#define M_QUAD_SIZE 0x1c
#define M_INSTANCE_SIZE 0x10
#define M_INSTR_SIZE 8 // without its arguments
#define M_DRAW_DISTANCE 9610000.0f
#define M_FADE_PRIORITY 10
#define M_FADE_FRAMES 30 // of the fade out, and of the fade in after the wait
#define M_COLUMN_STEP ((float)((double)MATH_PI * 2.0 / 9.0))
#define M_WAIT_FRAMES 60 // of the fade in timer, while the stage waits

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw_back;
    CHAIN_ELEM draw_front;
    bool loaded;
} M_ELEMS;

static const uint8_t m_ArgCounts[] = {
    0, 2, 3, 5, 3, 5, 3, 1, 3, 5, 11, 11, 1, 1, 2, 0, 1, 1,
};

static STAGE m_Stages[2];

const STAGE *g_Stage = &m_Stages[0];

static M_ELEMS m_Elems[2];
static STAGE *m_Current; // the loaded stage, nullptr for none
static STAGE *m_Faded; // the stage before it, until its fade ends

static uint8_t M_Byte(const float value)
{
    return (uint8_t)(int64_t)value;
}

static STAGE_FOG M_Fog(
    const float near, const float far, const float blue, const float green,
    const float red, const float alpha)
{
    return (STAGE_FOG) {
        .near = near,
        .far = far,
        .blue = blue,
        .green = green,
        .red = red,
        .alpha = alpha,
        .color = (uint32_t)M_Byte(alpha) << 24 | (uint32_t)M_Byte(red) << 16
            | (uint32_t)M_Byte(green) << 8 | M_Byte(blue),
    };
}

static STAGE_FOG M_FogFromColor(
    const uint32_t color, const float near, const float far)
{
    STAGE_FOG fog = M_Fog(
        near, far, (float)(color & 0xff), (float)(color >> 8 & 0xff),
        (float)(color >> 16 & 0xff), (float)(color >> 24));
    fog.color = color;
    return fog;
}

static STAGE_FOG M_FogAdd(const STAGE_FOG a, const STAGE_FOG b)
{
    return M_Fog(
        a.near + b.near, a.far + b.far, a.blue + b.blue, a.green + b.green,
        a.red + b.red, a.alpha + b.alpha);
}

static STAGE_FOG M_FogSub(const STAGE_FOG a, const STAGE_FOG b)
{
    return M_Fog(
        a.near - b.near, a.far - b.far, a.blue - b.blue, a.green - b.green,
        a.red - b.red, a.alpha - b.alpha);
}

static STAGE_FOG M_FogScale(const STAGE_FOG a, const float f)
{
    return M_Fog(
        a.near * f, a.far * f, a.blue * f, a.green * f, a.red * f, a.alpha * f);
}

static VEC3 M_ReadVec3(READER *const reader)
{
    const float x = Reader_ReadF32(reader);
    const float y = Reader_ReadF32(reader);
    const float z = Reader_ReadF32(reader);
    return (VEC3) { x, y, z };
}

static RESULT M_ReadObject(
    READER *const reader, const size_t offset, STAGE_OBJECT *const object)
{
    FAIL_IF(
        offset > Reader_Size(reader)
            || Reader_Size(reader) - offset < M_QUADS_OFFSET,
        "object header runs past the file");
    Reader_Seek(reader, offset + 2);
    object->layer = (int8_t)Reader_ReadU8(reader);
    Reader_Skip(reader, 1);
    object->center = M_ReadVec3(reader);
    object->size = M_ReadVec3(reader);
    FAIL_IF(Reader_Failed(reader), "the object runs past the file");
    FAIL_IF(
        object->layer < 0 || object->layer >= STAGE_LAYER_COUNT,
        "the object is on layer %d", object->layer);
    const size_t quads = offset + M_QUADS_OFFSET;
    Reader_Seek(reader, quads);
    while (true) {
        const int16_t type = Reader_ReadI16(reader);
        const int16_t size = Reader_ReadI16(reader);
        FAIL_IF(Reader_Failed(reader), "a quad list runs past the file");
        if (type < 0) {
            break;
        }
        FAIL_IF(size < M_QUAD_SIZE, "a quad is %d bytes", size);
        FAIL_IF(
            (size_t)size - 4 > Reader_Remaining(reader),
            "quad runs past the file");
        Reader_Skip(reader, (size_t)size - 4);
        object->quad_count++;
    }
    FAIL_IF(Reader_Failed(reader), "a quad list runs past the file");
    object->quads =
        Mem_AllocArrZ((size_t)object->quad_count, sizeof(STAGE_QUAD));
    Reader_Seek(reader, quads);
    for (int32_t i = 0; i < object->quad_count; i++) {
        const size_t start = Reader_Tell(reader);
        STAGE_QUAD *const quad = &object->quads[i];
        quad->type = Reader_ReadI16(reader);
        const int16_t size = Reader_ReadI16(reader);
        quad->script = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        quad->pos = M_ReadVec3(reader);
        quad->width = Reader_ReadF32(reader);
        quad->height = Reader_ReadF32(reader);
        Reader_Seek(reader, start + (size_t)size);
    }
    return OK;
}

static RESULT M_ReadInstances(
    STAGE *const stage, READER *const reader, const size_t offset)
{
    Reader_Seek(reader, offset);
    while (true) {
        const int16_t object = Reader_ReadI16(reader);
        FAIL_IF(Reader_Failed(reader), "the instances run past the file");
        if (object < 0) {
            break;
        }
        Reader_Skip(reader, M_INSTANCE_SIZE - 2);
        FAIL_IF(Reader_Failed(reader), "the instances run past the file");
        stage->data.instance_count++;
    }
    FAIL_IF(Reader_Failed(reader), "the instances run past the file");
    stage->data.instances = Mem_AllocArrZ(
        (size_t)stage->data.instance_count, sizeof(STAGE_INSTANCE));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < stage->data.instance_count; i++) {
        STAGE_INSTANCE *const instance = &stage->data.instances[i];
        instance->object = Reader_ReadI16(reader);
        instance->flags = Reader_ReadU16(reader);
        instance->pos = M_ReadVec3(reader);
        FAIL_IF(
            instance->object >= stage->data.object_count,
            "instance %d places object %d", i, instance->object);
    }
    return OK;
}

static int32_t M_FindInstr(
    const STAGE *const stage, const size_t *const offsets, const size_t offset)
{
    for (int32_t i = 0; i < stage->data.script_count; i++) {
        if (offsets[i] == offset) {
            return i;
        }
    }
    return -1;
}

static RESULT M_CheckCycles(const STAGE *const stage)
{
    const int32_t count = stage->data.script_count;
    bool *const visited = Mem_AllocArrZ((size_t)count, sizeof(bool));
    bool cycle = false;
    for (int32_t start = 0; start < count && !cycle; start++) {
        if (stage->data.script[start].opcode != STAGE_OP_JUMP) {
            continue;
        }
        memset(visited, 0, (size_t)count * sizeof(bool));
        int32_t pc = start;
        int32_t time = stage->data.script[start].time;
        while (pc < count) {
            const STAGE_INSTR *const instr = &stage->data.script[pc];
            if (instr->time > time || instr->opcode == STAGE_OP_STOP) {
                break;
            }
            if (instr->opcode == STAGE_OP_JUMP) {
                if (visited[pc]) {
                    cycle = true;
                    break;
                }
                visited[pc] = true;
                time = instr->args[1].i;
                pc = instr->args[0].i;
            } else {
                pc++;
            }
        }
    }
    Mem_Free(visited);
    FAIL_IF(cycle, "script contains an immediate jump cycle");
    return OK;
}

static RESULT M_CheckScript(STAGE *const stage, const size_t *const offsets)
{
    const int32_t count = stage->data.script_count;
    FAIL_IF(count == 0, "the script is empty");
    const int16_t last = stage->data.script[count - 1].opcode;
    FAIL_IF(
        last != STAGE_OP_STOP && last != STAGE_OP_JUMP,
        "the script runs past its end");
    for (int32_t i = 0; i < count; i++) {
        STAGE_INSTR *const instr = &stage->data.script[i];
        if (instr->opcode == STAGE_OP_JUMP) {
            const int32_t target =
                M_FindInstr(stage, offsets, (size_t)instr->args[0].u);
            FAIL_IF(target < 0, "a jump at %d lands outside the script", i);
            instr->args[0].i = target;
        }
        if (instr->opcode == STAGE_OP_BACKDROP) {
            FAIL_IF(
                instr->args[0].u >= STAGE_BACKDROP_COUNT,
                "instruction %d starts backdrop %d", i, instr->args[0].i);
        }
    }
    return M_CheckCycles(stage);
}

static RESULT M_ReadScript(
    STAGE *const stage, READER *const reader, const size_t offset)
{
    const size_t end = Reader_Size(reader);
    FAIL_IF(offset > end, "the script starts past the file");
    size_t at = offset;
    while (at + M_INSTR_SIZE <= end) {
        Reader_Seek(reader, at);
        const int32_t time = Reader_ReadI32(reader);
        const int16_t opcode = Reader_ReadI16(reader);
        const int16_t size = Reader_ReadI16(reader);
        if (time < 0) {
            break;
        }
        FAIL_IF(
            size < M_INSTR_SIZE || at + (size_t)size > end,
            "instruction %d (time %d, opcode %d, %d bytes) runs past the file",
            stage->data.script_count, time, opcode, size);
        FAIL_IF(
            opcode >= 0 && (size_t)opcode < ARRAY_SIZE(m_ArgCounts)
                && (size - M_INSTR_SIZE) / 4 < m_ArgCounts[opcode],
            "instruction %d lacks arguments", stage->data.script_count);
        at += (size_t)size;
        stage->data.script_count++;
    }
    const int32_t count = stage->data.script_count;
    stage->data.script = Mem_AllocArrZ((size_t)count, sizeof(STAGE_INSTR));
    size_t *const offsets = Mem_AllocArrZ((size_t)count, sizeof(size_t));
    at = offset;
    for (int32_t i = 0; i < count; i++) {
        STAGE_INSTR *const instr = &stage->data.script[i];
        Reader_Seek(reader, at);
        offsets[i] = at - offset;
        instr->time = Reader_ReadI32(reader);
        instr->opcode = Reader_ReadI16(reader);
        const int16_t size = Reader_ReadI16(reader);
        int32_t arg_count = (size - M_INSTR_SIZE) / 4;
        if (arg_count > STAGE_ARG_COUNT) {
            arg_count = STAGE_ARG_COUNT;
        }
        for (int32_t j = 0; j < arg_count; j++) {
            instr->args[j].u = (uint32_t)Reader_ReadI32(reader);
        }
        at += (size_t)size;
    }
    const RESULT result = M_CheckScript(stage, offsets);
    Mem_Free(offsets);
    return result;
}

static RESULT M_Parse(
    STAGE *const stage, READER *const reader, char *const anm_path)
{
    const int32_t object_count = Reader_ReadI16(reader);
    const int32_t quad_count = Reader_ReadI16(reader);
    const size_t instances = (size_t)(uint32_t)Reader_ReadI32(reader);
    const size_t script = (size_t)(uint32_t)Reader_ReadI32(reader);
    Reader_Skip(reader, 4);
    Reader_ReadBytes(reader, anm_path, M_NAME_SIZE);
    FAIL_IF(
        Reader_Failed(reader) || object_count < 0 || quad_count < 0,
        "bad header");
    FAIL_IF(
        memchr(anm_path, 0, M_NAME_SIZE) == nullptr,
        "unterminated animation filename");
    FAIL_IF(
        (size_t)object_count > (Reader_Size(reader) - M_OBJECTS_OFFSET) / 4,
        "object offsets run past the file");

    stage->data.objects =
        Mem_AllocArrZ((size_t)object_count, sizeof(STAGE_OBJECT));
    stage->data.object_count = object_count;
    for (int32_t i = 0; i < object_count; i++) {
        Reader_Seek(reader, M_OBJECTS_OFFSET + 4 * (size_t)i);
        const size_t offset = (size_t)(uint32_t)Reader_ReadI32(reader);
        FAIL_IF(Reader_Failed(reader), "object %d runs past the file", i);
        MUST(
            M_ReadObject(reader, offset, &stage->data.objects[i]), "object %d",
            i);
        FAIL_IF(
            stage->data.objects[i].quad_count
                > quad_count - stage->data.sprite_count,
            "more primitives than declared VMs");
        stage->data.sprite_count += stage->data.objects[i].quad_count;
    }
    FAIL_IF(
        stage->data.sprite_count > quad_count, "%d quads, %d in the header",
        stage->data.sprite_count, quad_count);
    MUST(M_ReadInstances(stage, reader, instances));
    return M_ReadScript(stage, reader, script);
}

static void M_FreeMesh(STAGE *stage);

static void M_FreeVm(ANM_VM *const vm)
{
    Mem_Free(vm->strip);
    Mem_Free(vm->ring);
}

static M_ELEMS *M_GetElems(const STAGE *const stage)
{
    return &m_Elems[stage - m_Stages];
}

static void M_FreeData(STAGE *const stage)
{
    M_FreeMesh(stage);
    if (stage->data.sprites != nullptr) {
        for (int32_t i = 0; i < stage->data.sprite_count; i++) {
            M_FreeVm(&stage->data.sprites[i]);
        }
    }
    for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
        M_FreeVm(&stage->backdrops[i]);
    }
    for (int32_t i = 0; i < stage->data.object_count; i++) {
        Mem_Free(stage->data.objects[i].quads);
    }
    Mem_Free(stage->data.objects);
    Mem_Free(stage->data.instances);
    Mem_Free(stage->data.script);
    Mem_Free(stage->data.sprites);
}

static void M_Release(STAGE *const stage)
{
    M_ELEMS *const elems = M_GetElems(stage);
    Chain_Remove(&elems->calc);
    Chain_Remove(&elems->draw_back);
    Chain_Remove(&elems->draw_front);
    M_FreeData(stage);
    if (elems->loaded) {
        Anm_Free(stage->data.slot);
    }
    memset(elems, 0, sizeof(*elems));
    memset(stage, 0, sizeof(*stage));
}

static RESULT M_Load(STAGE *const stage, const int32_t number)
{
    char path[16];
    snprintf(path, sizeof(path), "stage%02d.std", number);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    char anm_path[M_NAME_SIZE] = {};
    const RESULT result = M_Parse(stage, &reader, anm_path);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    stage->data.slot = M_FIRST_SLOT + (number & 1);
    memcpy(stage->data.anm_path, anm_path, sizeof(stage->data.anm_path));
    stage->data.sprites =
        Mem_AllocArrZ((size_t)stage->data.sprite_count, sizeof(ANM_VM));
    return OK;
}

static void M_SetUpCamera(STAGE *const stage)
{
    const RENDER_CAMERA *const background =
        Render_GetCamera(RENDER_STAGE_BACKGROUND);
    stage->camera = (STAGE_CAMERA) {
        .position = { 0.0f, 0.0f, -600.0f },
        .direction = { 0.0f, 300.0f, 600.0f },
        .up = { 0.0f, 1.0f, 0.0f },
        .fov = background->fov,
        .viewport = background->viewport,
        // Kept from the camera published last, until the first update.
        .scroll_step = Anm_GetStageView()->scroll_step,
        .cut = true,
    };
    stage->fog = M_Fog(
        background->fog_near, background->fog_far, background->fog_channels[0],
        background->fog_channels[1], background->fog_channels[2],
        background->fog_channels[3]);
    stage->fog.color = background->fog_color;
    stage->draw_distance = M_DRAW_DISTANCE;
    FrameTimer_Reset(&stage->script.time);
}

static void M_StartSprite(
    STAGE *const stage, ANM_VM *const vm, const int32_t script)
{
    vm->pos_offset = (VEC3) {};
    Anm_InitVm(vm);
    vm->font_width = 16;
    vm->font_height = 16;
    Anm_ChangeScript(vm, stage->data.slot, script);
}

static void M_StartQuads(STAGE *const stage)
{
    int16_t count = 0;
    for (int32_t i = 0; i < stage->data.object_count; i++) {
        STAGE_OBJECT *const object = &stage->data.objects[i];
        object->animating = true;
        for (int32_t j = 0; j < object->quad_count; j++) {
            STAGE_QUAD *const quad = &object->quads[j];
            M_StartSprite(stage, &stage->data.sprites[count], quad->script);
            quad->sprite = count++;
        }
    }
}

static void M_PublishMesh(STAGE_MESH *const mesh)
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

static void M_DrawMesh(ANM_VM *const vm)
{
    for (int32_t slot = 0; slot < 2; slot++) {
        STAGE_MESH *const mesh = &m_Stages[slot].mesh;
        for (int32_t row = 0; row + 1 < mesh->rows; row++) {
            if (mesh->ids[row] == vm->id) {
                M_PublishMesh(mesh);
                return;
            }
        }
    }
}

static void M_FreeMesh(STAGE *const stage)
{
    STAGE_MESH *const mesh = &stage->mesh;
    for (int32_t row = 0; row + 1 < mesh->rows; row++) {
        ANM_VM *const vm = Anm_Find(mesh->ids[row]);
        if (vm != nullptr) {
            vm->on_draw = nullptr;
        }
        Anm_Remove(&mesh->ids[row]);
    }
    Mem_Free(mesh->ids);
    Mem_Free(mesh->vertices);
    Mem_Free(mesh->positions);
    memset(mesh, 0, sizeof(*mesh));
}

static void M_CreateMesh(STAGE *const stage, const int32_t mode)
{
    M_FreeMesh(stage);
    STAGE_MESH *const mesh = &stage->mesh;
    mesh->mode = mode;
    mesh->minimum_radius = 112.0f;
    mesh->radius = 192.0f;
    mesh->rows = 17;
    mesh->columns = mode == 1 ? 25 : 17;
    mesh->ids = Mem_AllocArrZ((size_t)mesh->rows - 1, sizeof(ANM_ID));
    const size_t count = (size_t)mesh->rows * (size_t)mesh->columns;
    mesh->vertices = Mem_AllocArrZ(count, sizeof(ANM_VERTEX));
    mesh->positions = Mem_AllocArrZ(count, sizeof(VEC3));
    for (int32_t row = 0; row + 1 < mesh->rows; row++) {
        mesh->ids[row] = Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, 0, 81, 27);
        ANM_VM *const vm = Anm_Find(mesh->ids[row]);
        if (vm == nullptr) {
            M_FreeMesh(stage);
            return;
        }
        Mem_Free(vm->strip);
        vm->strip =
            Mem_AllocArrZ((size_t)mesh->columns * 2, sizeof(ANM_VERTEX));
        vm->strip_capacity = mesh->columns;
        vm->int_vars[0] = mesh->columns;
        vm->draw_mode = ANM_DRAW_MODE_STRIP_ALT;
        vm->on_draw = M_DrawMesh;
        vm->blend_mode = ANM_BLEND_ALPHA;
        for (int32_t column = 0; column < mesh->columns * 2; column++) {
            vm->strip[column].w = 1.0f;
            vm->strip[column].color = COLOR_WHITE;
        }
    }
}

static void M_ResetMesh(
    STAGE_MESH *const mesh, const float x, const float y, const float width,
    const float height)
{
    const float step_x = width / (float)(mesh->rows - 1);
    const float step_y = height / (float)(mesh->columns - 1);
    VEC3 position = { (float)(x + 192.0 + 32.0), (float)(y + 16.0), 0.0f };
    const float origin_y = position.y;
    int32_t index = 0;
    for (int32_t row = 0; row < mesh->rows; row++) {
        for (int32_t column = 0; column < mesh->columns; column++, index++) {
            mesh->positions[index] = position;
            ANM_VERTEX *const vertex = &mesh->vertices[index];
            vertex->pos = position;
            vertex->u = (float)(position.x / 640.0);
            vertex->v = (float)(position.y / 480.0);
            vertex->u = MAX(vertex->u, 0.0f);
            vertex->v = MAX(vertex->v, 0.0f);
            vertex->color = COLOR_WHITE;
            vertex->w = 1.0f;
            position.y += step_y;
        }
        position.y = origin_y;
        position.x += step_x;
    }
    M_PublishMesh(mesh);
}

static void M_StepMesh(STAGE *const stage)
{
    STAGE_MESH *const mesh = &stage->mesh;
    if (mesh->rows == 0 || (mesh->mode != 1 && mesh->mode != 2)) {
        return;
    }
    float phase_x = mesh->phase_x;
    float phase_y = mesh->phase_y;
    const float radius = mesh->radius;
    if (mesh->mode == 1) {
        M_ResetMesh(mesh, -192.0f, 0.0f, 384.0f, 448.0f);
    } else {
        if (mesh->radius > mesh->minimum_radius) {
            mesh->radius = (float)(mesh->radius - 2.0);
        }
        const float diameter = (float)(radius * 2.0);
        M_ResetMesh(mesh, -radius, (float)(224.0 - radius), diameter, diameter);
    }
    VEC3 camera_offset = {};
    int32_t index = 0;
    for (int32_t row = 0; row < mesh->rows; row++) {
        const float offset_y = (float)(X87_Sin(phase_y) * 12.0);
        for (int32_t column = 0; column < mesh->columns; column++, index++) {
            ANM_VERTEX *const vertex = &mesh->vertices[index];
            VEC3 *const position = &mesh->positions[index];
            if (mesh->mode == 1) {
                vertex->color = COLOR_ARGB(0xc0, 0xff, 0xff, 0xff);
                if (row != 0 && column != 0 && row != mesh->rows - 1
                    && column != mesh->columns - 1) {
                    vertex->pos.x += (float)(X87_Sin(phase_x) * 12.0);
                    vertex->pos.y += offset_y;
                    vertex->pos.z = 0.0f;
                    position->z = 0.0f;
                }
                phase_x = Angle_AddNormalizeWide(
                    (float)(phase_x + (double)M_COLUMN_STEP), 0.0f);
            } else {
                const double squared_radius = (float)(radius * radius);
                camera_offset.x = (float)(position->x - 224.0);
                camera_offset.y = (float)(position->y - 240.0);
                camera_offset.z = position->z - camera_offset.z;
                VEC3 displacement = camera_offset;
                float factor = camera_offset.x * camera_offset.x
                    + camera_offset.y * camera_offset.y;
                factor = (float)(squared_radius - factor);
                if (factor >= 0.0f) {
                    factor = (float)(factor / squared_radius);
                    vertex->color = COLOR_ARGB(0x60, 0xff, 0xff, 0xff);
                    const float magnitude = (float)(factor * 32.0);
                    displacement = D3dx_Vec3Normalize(displacement);
                    displacement = Vec3_Scale(displacement, magnitude);
                    displacement.x = (float)(X87_Sin(phase_x) * factor * 8.0
                                             + displacement.x);
                    displacement.y = (float)(X87_Sin(phase_y) * factor * 8.0
                                             + displacement.y);
                    vertex->pos.x += displacement.x;
                    vertex->pos.y += displacement.y;
                    vertex->pos.z = 0.0f;
                    position->z = 0.0f;
                } else {
                    vertex->color &= 0x00ffffff;
                }
                phase_x = Angle_AddNormalizeWide(
                    (float)(phase_x + (double)MATH_HALF_PI), 0.0f);
                phase_y = Angle_AddNormalizeWide(
                    (float)(phase_y - (double)M_COLUMN_STEP), 0.0f);
            }
        }
        if (mesh->mode == 1) {
            phase_y = Angle_AddNormalizeWide(
                (float)(phase_y - (double)MATH_PI_RATIO(2, 5)), 0.0f);
        }
    }
    mesh->phase_x = Angle_AddNormalizeWide(
        (float)(mesh->phase_x + (double)MATH_PI_RATIO(1, 64)), 0.0f);
    double step = (double)MATH_PI_RATIO(1, 80);
    if (mesh->mode == 2) {
        const float random = Random_EffectF32();
        step = (float)(random * (double)MATH_PI / 40.0 + step);
    }
    mesh->phase_y = Angle_AddNormalizeWide((float)(step + mesh->phase_y), 0.0f);
}

static void M_StepObjects(STAGE *const stage)
{
    for (int32_t i = 0; i < stage->data.object_count; i++) {
        STAGE_OBJECT *const object = &stage->data.objects[i];
        if (!object->animating) {
            continue;
        }
        int32_t running = 0;
        for (int32_t j = 0; j < object->quad_count; j++) {
            if (!Anm_Step(&stage->data.sprites[object->quads[j].sprite])) {
                running++;
            }
        }
        if (running == 0) {
            object->animating = false;
        }
    }
}

static bool M_MoveEnded(FRAME_TIMER *const timer, int32_t *const frames)
{
    if (*frames <= 0) {
        return false;
    }
    FrameTimer_Tick(timer, GameTime_GetSpeed());
    if (timer->current < *frames) {
        return false;
    }
    FrameTimer_Set(timer, *frames);
    *frames = 0;
    return true;
}

static void M_Hermite(
    const FRAME_TIMER *const timer, const int32_t frames, float h[4])
{
    const float t = timer->elapsed / (float)frames;
    h[0] = (float)((2.0 * t + 1.0) * ((t - 1.0) * (t - 1.0)));
    h[1] = (float)((3.0 - 2.0 * t) * (t * t));
    h[2] = (float)((1.0 - t) * (1.0 - t) * t);
    h[3] = (float)((t - 1.0) * t * t);
}

static VEC3 M_StepMove(STAGE_MOVE *const move)
{
    if (M_MoveEnded(&move->timer, &move->frames)) {
        return move->mode != ANM_EASE_ADD ? move->goal : move->start;
    }
    switch (move->mode) {
    case ANM_EASE_ADD:
        move->start = Vec3_Add(move->start, move->goal);
        return move->start;
    case ANM_EASE_ACCELERATE:
        move->start = Vec3_Add(move->start, move->velocity);
        move->velocity = Vec3_Add(move->velocity, move->goal);
        return move->start;
    case ANM_EASE_HERMITE: {
        float h[4];
        M_Hermite(&move->timer, move->frames, h);
        VEC3 result = Vec3_Scale(move->start, h[0]);
        result = Vec3_Add(result, Vec3_Scale(move->goal, h[1]));
        result = Vec3_Add(result, Vec3_Scale(move->control, h[2]));
        return Vec3_Add(result, Vec3_Scale(move->velocity, h[3]));
    }
    default: {
        const float rate =
            Anm_Ease(move->mode, move->timer.elapsed, (float)move->frames);
        const VEC3 span = Vec3_Sub(move->goal, move->start);
        return Vec3_Add(Vec3_Scale(span, rate), move->start);
    }
    }
}

static STAGE_FOG M_StepFogMove(STAGE_FOG_MOVE *const move)
{
    if (M_MoveEnded(&move->timer, &move->frames)) {
        return move->mode != ANM_EASE_ADD ? move->goal : move->start;
    }
    switch (move->mode) {
    case ANM_EASE_ADD:
        move->start = M_FogAdd(move->start, move->goal);
        return move->start;
    case ANM_EASE_ACCELERATE:
        move->start = M_FogAdd(move->start, move->velocity);
        move->velocity = M_FogAdd(move->velocity, move->goal);
        return move->start;
    case ANM_EASE_HERMITE: {
        float h[4];
        M_Hermite(&move->timer, move->frames, h);
        STAGE_FOG result = M_FogScale(move->start, h[0]);
        result = M_FogAdd(result, M_FogScale(move->goal, h[1]));
        result = M_FogAdd(result, M_FogScale(move->control, h[2]));
        return M_FogAdd(result, M_FogScale(move->velocity, h[3]));
    }
    default: {
        const float rate =
            Anm_Ease(move->mode, move->timer.elapsed, (float)move->frames);
        const STAGE_FOG span = M_FogSub(move->goal, move->start);
        return M_FogAdd(M_FogScale(span, rate), move->start);
    }
    }
}

static VEC3 M_ArgVec3(const STAGE_INSTR *const instr, const int32_t first)
{
    return (VEC3) {
        instr->args[first].f,
        instr->args[first + 1].f,
        instr->args[first + 2].f,
    };
}

static void M_StartMove(
    STAGE_MOVE *const move, const VEC3 start, const STAGE_INSTR *const instr)
{
    move->frames = instr->args[0].i;
    move->mode = instr->args[1].i;
    move->start = start;
    move->goal = M_ArgVec3(instr, 2);
    FrameTimer_Reset(&move->timer);
}

static void M_StartHermite(
    STAGE_MOVE *const move, const VEC3 start, const STAGE_INSTR *const instr)
{
    move->frames = instr->args[0].i;
    move->start = start;
    move->control = M_ArgVec3(instr, 2);
    move->goal = M_ArgVec3(instr, 5);
    move->mode = ANM_EASE_HERMITE;
    move->velocity = M_ArgVec3(instr, 8);
    FrameTimer_Reset(&move->timer);
}

static void M_RunInstr(STAGE *const stage, const STAGE_INSTR *const instr)
{
    STAGE_CAMERA *const camera = &stage->camera;
    switch (instr->opcode) {
    case STAGE_OP_POS: {
        const VEC3 from = camera->position;
        camera->position = M_ArgVec3(instr, 0);
        camera->scroll_step = Vec3_Sub(camera->position, from);
        const VEC3 step = camera->scroll_step;
        camera->cut |= step.x != 0.0f || step.y != 0.0f || step.z != 0.0f;
        break;
    }
    case STAGE_OP_POS_EASE:
        M_StartMove(&stage->moves.pos, camera->position, instr);
        break;
    case STAGE_OP_DIR:
        camera->direction = M_ArgVec3(instr, 0);
        break;
    case STAGE_OP_DIR_EASE:
        M_StartMove(&stage->moves.dir, camera->direction, instr);
        break;
    case STAGE_OP_UP:
        camera->up = M_ArgVec3(instr, 0);
        break;
    case STAGE_OP_FOV:
        camera->fov = instr->args[0].f;
        break;
    case STAGE_OP_FOG:
        stage->fog = M_FogFromColor(
            instr->args[0].u, instr->args[1].f, instr->args[2].f);
        break;
    case STAGE_OP_FOG_EASE: {
        STAGE_FOG_MOVE *const move = &stage->moves.fog;
        const uint32_t color = instr->args[2].u;
        move->frames = instr->args[0].i;
        move->mode = instr->args[1].i;
        move->start = stage->fog;
        move->goal = M_Fog(
            instr->args[3].f, instr->args[4].f, (float)(color & 0xff),
            (float)(color >> 8 & 0xff), (float)(color >> 16 & 0xff),
            (float)(color >> 24));
        FrameTimer_Reset(&move->timer);
        break;
    }
    case STAGE_OP_POS_HERMITE:
        M_StartHermite(&stage->moves.pos, camera->position, instr);
        break;
    case STAGE_OP_DIR_HERMITE:
        M_StartHermite(&stage->moves.dir, camera->direction, instr);
        break;
    case STAGE_OP_SWAY:
        stage->sway.mode = (uint8_t)instr->args[0].u;
        if (stage->sway.mode == STAGE_SWAY_NONE) {
            camera->eye_offset = (VEC3) {};
            camera->up = (VEC3) { 0.0f, 1.0f, 0.0f };
        }
        FrameTimer_Reset(&stage->sway.time);
        break;
    case STAGE_OP_CLEAR_COLOR:
        Render_SetClearColor(instr->args[0].u);
        break;
    case STAGE_OP_MESH:
        M_CreateMesh(stage, instr->args[0].i);
        break;
    case STAGE_OP_BACKDROP: {
        ANM_VM *const backdrop = &stage->backdrops[instr->args[0].i];
        if (instr->args[1].i >= 0) {
            M_StartSprite(stage, backdrop, instr->args[1].i);
        } else {
            backdrop->visible = false;
        }
        break;
    }
    default:
        break;
    }
}

static void M_RunScript(STAGE *const stage)
{
    while (true) {
        const STAGE_INSTR *const instr =
            &stage->data.script[stage->script.index];
        if (instr->time > stage->script.time.current) {
            break;
        }
        if (instr->opcode == STAGE_OP_STOP) {
            return;
        }
        if (instr->opcode == STAGE_OP_JUMP) {
            FrameTimer_Set(&stage->script.time, instr->args[1].i);
            stage->script.index = instr->args[0].i;
            continue;
        }
        M_RunInstr(stage, instr);
        stage->script.index++;
    }
    FrameTimer_Tick(&stage->script.time, GameTime_GetSpeed());
}

static void M_Sway(STAGE *const stage)
{
    FRAME_TIMER *const time = &stage->sway.time;
    int32_t period;
    float amplitude = -50.0f;
    float roll = 0.1f;
    switch (stage->sway.mode) {
    case STAGE_SWAY_SINE:
        period = 512;
        break;
    case STAGE_SWAY_FIGURE_EIGHT:
        period = 2048;
        amplitude = 70.0f;
        break;
    case STAGE_SWAY_SLOW:
        period = 1024;
        break;
    case STAGE_SWAY_SMALL:
        period = 512;
        amplitude = -15.0f;
        roll = 0.01f;
        break;
    default:
        return;
    }
    const double angle = time->elapsed * (double)MATH_PI;
    const float phase =
        (float)((angle * 2.0) * (1.0 / period) - (double)MATH_PI);
    const float sine = X87_Sin(phase);
    stage->camera.eye_offset.x = (float)((double)amplitude * sine);
    stage->camera.up.x = (float)(-sine * (double)roll);
    if (stage->sway.mode == STAGE_SWAY_FIGURE_EIGHT) {
        const float twice =
            Angle_AddNormalizeWide((float)(phase + phase), 0.0f);
        stage->camera.eye_offset.z = (float)(X87_Sin(twice) * 200.0);
    }
    FrameTimer_Tick(time, GameTime_GetSpeed());
    if (time->current >= period) {
        FrameTimer_Set(time, 0);
    }
}

static void M_Move(STAGE *const stage)
{
    STAGE_CAMERA *const camera = &stage->camera;
    if (stage->moves.dir.frames != 0) {
        camera->direction = M_StepMove(&stage->moves.dir);
    }
    if (stage->moves.pos.frames != 0) {
        camera->position = M_StepMove(&stage->moves.pos);
    }
    if (stage->moves.fog.frames != 0) {
        stage->fog = M_StepFogMove(&stage->moves.fog);
    }
    M_Sway(stage);
}

static void M_Publish(const STAGE *const stage)
{
    const STAGE_CAMERA *const camera = &stage->camera;
    RENDER_CAMERA background = *Render_GetCamera(RENDER_STAGE_BACKGROUND);
    background.position = camera->position;
    background.direction = camera->direction;
    background.up = camera->up;
    background.eye_offset = camera->eye_offset;
    background.fov = camera->fov;
    background.viewport = camera->viewport;
    background.origin = (VEC2) {};
    background.fog_near = stage->fog.near;
    background.fog_far = stage->fog.far;
    background.fog_color = stage->fog.color;
    background.fog_channels[0] = stage->fog.blue;
    background.fog_channels[1] = stage->fog.green;
    background.fog_channels[2] = stage->fog.red;
    background.fog_channels[3] = stage->fog.alpha;
    Render_SetCamera(RENDER_STAGE_BACKGROUND, &background);
    const ANM_STAGE_VIEW view = {
        .position = camera->position,
        .direction = camera->dir,
        .scroll_step = camera->scroll_step,
    };
    Anm_SetStageView(&view);
}

static bool M_IsWaiting(const STAGE *const stage)
{
    return stage->fade.state == STAGE_FADE_IN
        && stage->fade.timer.current >= M_WAIT_FRAMES;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    STAGE *const stage = arg;
    if (stage->fade.state == STAGE_FADE_DONE || M_IsWaiting(stage)) {
        return CHAIN_CONTINUE;
    }
    STAGE_CAMERA *const camera = &stage->camera;
    camera->scroll_step = (VEC3) {};
    camera->dir = D3dx_Vec3Normalize(camera->direction);
    stage->tint = COLOR_ARGB(0, 0x80, 0x80, 0x80);
    if (stage->fade.state != STAGE_FADE_IN
        || stage->fade.timer.current < M_FADE_FRAMES) {
        M_StepObjects(stage);
        M_RunScript(stage);
        M_Move(stage);
        for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
            Anm_Step(&stage->backdrops[i]);
        }
    }
    M_Publish(stage);
    M_StepMesh(stage);
    stage->frames++;
    return CHAIN_CONTINUE;
}

static bool M_InView(
    const STAGE *const stage, const STAGE_OBJECT *const object, const VEC3 pos)
{
    const STAGE_CAMERA *const camera = &stage->camera;
    const VEC3 eye = Vec3_Add(camera->eye_offset, camera->position);
    const VEC3 to = Vec3_Sub(Vec3_Add(object->center, pos), eye);
    if (Vec3_Dot(to, to) > stage->draw_distance) {
        return false;
    }
    const GFX_VIEW *const view = Render_GetWorldView();
    MAT4 world = Mat4_Identity();
    world.m[3][0] = pos.x;
    world.m[3][1] = pos.y;
    world.m[3][2] = pos.z;
    const VEC3 half = Vec3_Scale(object->size, 0.5f);
    float min_x = 424.0f;
    float max_x = 24.0f;
    float min_y = 472.0f;
    float max_y = 8.0f;
    const VEC3 lo = Vec3_Sub(object->center, half);
    const VEC3 hi = Vec3_Add(half, object->center);
    for (int32_t i = 0; i < 12; i++) {
        VEC3 corner;
        if (i < 8) {
            corner = (VEC3) {
                (i & 4) != 0 ? lo.x : hi.x,
                (i & 2) != 0 ? lo.y : hi.y,
                (i & 1) != 0 ? lo.z : hi.z,
            };
        } else {
            corner = (VEC3) {
                object->center.x,
                (i & 1) != 0 ? hi.y : lo.y,
                (i & 2) != 0 ? hi.z : lo.z,
            };
        }
        const VEC3 p = D3dx_Vec3Project(corner, view, &world);
        if (!(p.z >= 0.0f && p.z <= 1.0f)) {
            continue;
        }
        if (p.x < min_x) {
            min_x = p.x;
        } else if (p.x > max_x) {
            max_x = p.x;
        }
        if (p.y < min_y) {
            min_y = p.y;
        } else if (p.y > max_y) {
            max_y = p.y;
        }
    }
    return max_x >= 32.0f && min_x <= 416.0f && max_y >= 16.0f
        && min_y <= 464.0f;
}

static void M_DrawLayer(STAGE *const stage, const int32_t layer, ANM_DRAW draw)
{
    for (int32_t i = 0; i < stage->data.instance_count; i++) {
        STAGE_INSTANCE *const instance = &stage->data.instances[i];
        STAGE_OBJECT *const object = &stage->data.objects[instance->object];
        if (object->layer != layer) {
            continue;
        }
        if (!M_InView(stage, object, instance->pos)) {
            stage->draws.rejected_objects++;
            instance->flags &= (uint16_t)~1u;
            continue;
        }
        object->in_view = true;
        for (int32_t j = 0; j < object->quad_count; j++) {
            const STAGE_QUAD *const quad = &object->quads[j];
            ANM_VM *const vm = &stage->data.sprites[quad->sprite];
            if (quad->type != 0) {
                continue;
            }
            if (vm->draw_mode >= ANM_DRAW_MODE_PROJECTED
                && vm->sprite_data != nullptr) {
                vm->pos_offset = Vec3_Add(quad->pos, instance->pos);
                if (quad->width != 0.0f) {
                    vm->scale_x =
                        (float)((double)quad->width / vm->sprite_data->width);
                    vm->scale_changed = true;
                }
                if (quad->height != 0.0f) {
                    vm->scale_y =
                        (float)((double)quad->height / vm->sprite_data->height);
                    vm->scale_changed = true;
                }
            }
            Render_SetFog(vm->draw_mode == ANM_DRAW_MODE_WORLD);
            draw.depth_write = !vm->disable_depth_write;
            draw.part = (uint32_t)i << 16 | (uint32_t)j;
            Anm_DrawSprite(vm, &draw);
            stage->draws.primitives++;
        }
        instance->flags |= 1;
        stage->draws.accepted_objects++;
    }
}

static GFX_COLOR M_Rgb(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        0xff,
    };
}

static ANM_DRAW M_Select(STAGE *const stage)
{
    if (stage->camera.cut) {
        Gfx_CutViews();
        stage->camera.cut = false;
    }
    M_Publish(stage);
    Render_SelectPerspective(RENDER_STAGE_BACKGROUND);
    Render_SetFogParameters(stage->fog.near, stage->fog.far, stage->fog.color);
    ANM_DRAW draw = *Render_GetDraw();
    draw.interpolate = true;
    return draw;
}

static void M_StartFadeIn(STAGE *const stage)
{
    if (stage->fade.state != STAGE_FADE_IN) {
        return;
    }
    if (stage->fade.timer.current >= M_FADE_FRAMES) {
        stage->objects_hidden = true;
        return;
    }
    ScreenEffect_FadeInPlayArea(M_FADE_PRIORITY, M_FADE_FRAMES, 0);
    stage->objects_hidden = false;
    FrameTimer_Set(&stage->fade.timer, 1);
}

static void M_StepFade(STAGE *const stage)
{
    FRAME_TIMER *const timer = &stage->fade.timer;
    if (timer->current <= 0) {
        return;
    }
    FrameTimer_Advance(timer, -1.0f, GameTime_GetSpeed());
    if (timer->current > 0) {
        return;
    }
    const bool out = stage->fade.state == STAGE_FADE_OUT;
    stage->fade.state = out ? STAGE_FADE_DONE : STAGE_FADE_NONE;
    stage->tint = COLOR_ARGB(0, 0xff, 0xff, 0xff);
}

static CHAIN_STATUS M_DrawBack(void *const arg)
{
    STAGE *const stage = arg;
    if (stage->fade.state == STAGE_FADE_DONE) {
        return CHAIN_CONTINUE;
    }
    ANM_DRAW draw = {};
    if (!M_IsWaiting(stage)) {
        draw = M_Select(stage);
        Anm_SetDepthWrite(true);
        Gfx_SetView(&draw.view);
        const bool black =
            stage->fade.state == STAGE_FADE_IN && stage->frames < 34;
        const uint32_t color = black ? 0 : stage->fog.color;
        Gfx_Clear(GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH, M_Rgb(color));
    }
    M_StartFadeIn(stage);
    if (stage->tint >> 24 != 0) {
        Anm_SetColorModulation(stage->tint);
    }
    memset(&stage->draws, 0, sizeof(stage->draws));
    if (!stage->objects_hidden) {
        if (stage->backdrops[0].sprite_data != nullptr) {
            Render_Select(RENDER_STAGE_BACKGROUND);
            Render_SetFog(false);
            draw.depth_test = GFX_DEPTH_LESS_EQUAL;
            draw.depth_write = false;
            for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
                ANM_VM *const backdrop = &stage->backdrops[i];
                if (backdrop->sprite_data != nullptr) {
                    Anm_DrawSprite(backdrop, &draw);
                }
            }
        }
        Render_SelectPerspective(RENDER_STAGE_BACKGROUND);
        Render_SetFog(true);
        draw.depth_test = GFX_DEPTH_LESS_EQUAL;
        draw.depth_write = true;
        for (int32_t layer = 0; layer < M_FAR_LAYERS; layer++) {
            M_DrawLayer(stage, layer, draw);
        }
    }
    Anm_ResetColorModulation();
    Anm_SetDepthWrite(false);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawFront(void *const arg)
{
    STAGE *const stage = arg;
    if (stage->fade.state == STAGE_FADE_DONE) {
        return CHAIN_CONTINUE;
    }
    ANM_DRAW draw = {};
    if (!M_IsWaiting(stage)) {
        draw = M_Select(stage);
        Render_SetFog(false);
        draw.depth_test = GFX_DEPTH_ALWAYS;
        draw.depth_write = false;
        Anm_DrawLayer(M_FRONT_LAYER, &draw);
        Render_SetFog(false);
        draw.depth_test = GFX_DEPTH_LESS_EQUAL;
        Anm_DrawLayer(M_BACK_LAYER, &draw);
    }
    if (!stage->objects_hidden) {
        Render_SetFog(true);
        for (int32_t layer = M_FAR_LAYERS; layer < STAGE_LAYER_COUNT; layer++) {
            M_DrawLayer(stage, layer, draw);
        }
    }
    Render_SetFog(false);
    Anm_ResetColorModulation();
    Anm_SetDepthWrite(false);
    M_StepFade(stage);
    return CHAIN_CONTINUE;
}

RESULT Stage_Load(const int32_t number)
{
    FAIL_IF(number < 0 || number >= STAGE_COUNT, "no stage %d", number);
    STAGE *const candidate = Mem_AllocZ(sizeof(STAGE));
    RESULT result = M_Load(candidate, number);
    if (!IS_OK(result)) {
        M_FreeData(candidate);
        Mem_Free(candidate);
        return result;
    }
    STAGE *const stage = &m_Stages[number & 1];
    if (m_Current == stage) {
        m_Current = nullptr;
    }
    if (m_Faded == stage) {
        m_Faded = nullptr;
    }
    M_Release(stage);
    *stage = *candidate;
    Mem_Free(candidate);
    result = Anm_Load(stage->data.slot, stage->data.anm_path);
    if (!IS_OK(result)) {
        M_Release(stage);
        g_Stage = m_Current != nullptr ? m_Current : stage;
        return result;
    }
    M_GetElems(stage)->loaded = true;
    if (m_Faded != nullptr && m_Faded != m_Current) {
        M_Release(m_Faded);
    }
    m_Faded = m_Current;
    M_SetUpCamera(stage);
    m_Current = stage;
    g_Stage = stage;
    return OK;
}

RESULT Stage_Register(void)
{
    FAIL_IF(m_Current == nullptr, "no stage is loaded");
    STAGE *const stage = m_Current;
    M_ELEMS *const elems = M_GetElems(stage);
    for (int32_t i = 0; i < stage->data.script_count; i++) {
        if (stage->data.script[i].opcode == STAGE_OP_MESH) {
            const ANM_FILE *const text = Anm_GetFile(0);
            FAIL_IF(
                text == nullptr || text->script_count <= 81,
                "stage mesh requires text.anm script 81");
        }
    }
    Chain_Remove(&elems->calc);
    Chain_Remove(&elems->draw_back);
    Chain_Remove(&elems->draw_front);
    M_StartQuads(stage);
    stage->script.index = 0;
    Chain_InitElem(&elems->calc, M_Update, stage);
    MUST(Chain_AddCalc(&elems->calc, M_CALC_PRIORITY));
    Chain_InitElem(&elems->draw_back, M_DrawBack, stage);
    MUST(Chain_AddDraw(&elems->draw_back, M_DRAW_BACK_PRIORITY));
    Chain_InitElem(&elems->draw_front, M_DrawFront, stage);
    return Chain_AddDraw(&elems->draw_front, M_DRAW_FRONT_PRIORITY);
}

void Stage_BeginFade(void)
{
    if (m_Faded == nullptr || m_Current == nullptr) {
        return;
    }
    ScreenEffect_FadeOutPlayArea(M_FADE_PRIORITY, M_FADE_FRAMES, 0);
    FrameTimer_Set(&m_Faded->fade.timer, M_FADE_FRAMES);
    m_Faded->fade.state = STAGE_FADE_OUT;
    FrameTimer_Set(&m_Current->fade.timer, M_WAIT_FRAMES);
    m_Current->fade.state = STAGE_FADE_IN;
}

void Stage_Step(void)
{
    if (m_Current != nullptr) {
        M_Update(m_Current);
    }
}

void Stage_FreeFaded(void)
{
    if (m_Faded != nullptr && m_Faded->fade.state == STAGE_FADE_DONE) {
        M_Release(m_Faded);
        m_Faded = nullptr;
    }
}

void Stage_Remove(void)
{
    for (int32_t i = 0; i < 2; i++) {
        M_Release(&m_Stages[i]);
    }
    m_Current = nullptr;
    m_Faded = nullptr;
    g_Stage = &m_Stages[0];
}

void Stage_HideObjects(const bool hidden)
{
    if (m_Current != nullptr) {
        m_Current->objects_hidden = hidden;
    }
}

void Stage_SeekScript(const int32_t marker)
{
    if (m_Current == nullptr) {
        return;
    }
    for (int32_t i = 0; i + 1 < m_Current->data.script_count; i++) {
        const STAGE_INSTR *const instr = &m_Current->data.script[i];
        if (instr->opcode == STAGE_OP_MARKER && instr->args[0].i == marker) {
            m_Current->script.index = i + 1;
            FrameTimer_Set(
                &m_Current->script.time, m_Current->data.script[i + 1].time);
            return;
        }
    }
}

void Stage_SetTint(const uint32_t color)
{
    if (m_Current != nullptr) {
        m_Current->tint = color;
    }
}
