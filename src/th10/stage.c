#include "th10/stage.h"

#include "th10/anm.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/render.h"
#include "th10/screen_effect.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/sse.h"

#include <stdio.h>
#include <string.h>

#define M_FIRST_SLOT 4
#define M_CALC_PRIORITY 12
#define M_DRAW_BACK_PRIORITY 7
#define M_DRAW_FRONT_PRIORITY 10
#define M_FRONT_LAYER 17 // the ANM layers drawn over objects 0 to 7
#define M_BACK_LAYER 18
#define M_FAR_LAYERS 8 // the object layers drawn before the ANM layers
#define M_NAME_OFFSET 0x10
#define M_NAME_SIZE 0x80
#define M_OBJECTS_OFFSET (M_NAME_OFFSET + M_NAME_SIZE)
#define M_QUADS_OFFSET 0x1c
#define M_QUAD_SIZE 0x1c
#define M_INSTANCE_SIZE 0x10
#define M_INSTR_SIZE 8 // without its arguments
#define M_DRAW_DISTANCE 9610000.0f
#define M_SWAY_PERIOD 512
#define M_SWAY_RATE 0.012271846644580364f // a turn over the period
#define M_SWAY_SCALE -100.0f
#define M_FADE_PRIORITY 15
#define M_FADE_FRAMES 30 // of the fade out, and of the fade in after the wait
#define M_WAIT_FRAMES 60 // of the fade in timer, while the stage waits

// Holds the elements of a stage's background, and whether its ANM file
// holds its slot.
typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw_back;
    CHAIN_ELEM draw_front;
    bool loaded;
} M_ELEMS;

// Holds each stage's background at [stage & 1], as the ANM slots do, so
// that a stage and the one before it can run at once.
static STAGE m_Stages[2];

const STAGE *g_Stage = &m_Stages[0];

static M_ELEMS m_Elems[2];
static STAGE *m_Current; // the loaded stage, nullptr for none
static STAGE *m_Faded; // the stage before it, until its fade ends

static uint8_t M_Byte(const float value)
{
    return (uint8_t)(int64_t)value;
}

// Returns the fog with these channels and its color packed from them, as
// the original's fog constructor that each of its operations goes through.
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
    while (Reader_ReadI16(reader) >= 0) {
        Reader_Skip(reader, M_INSTANCE_SIZE - 2);
        stage->data.instance_count++;
    }
    FAIL_IF(Reader_Failed(reader), "the instances run past the file");
    stage->data.instances = Mem_AllocArrZ(
        (size_t)stage->data.instance_count, sizeof(STAGE_INSTANCE));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < stage->data.instance_count; i++) {
        STAGE_INSTANCE *const instance = &stage->data.instances[i];
        instance->object = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        instance->pos = M_ReadVec3(reader);
        FAIL_IF(
            instance->object >= stage->data.object_count,
            "instance %d places object %d", i, instance->object);
    }
    return OK;
}

// Returns the index of the instruction that starts at byte offset of the
// script, or -1.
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

// Turns the jumps' byte offsets into instruction indices, and checks that
// the script cannot run past its last instruction.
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
    return OK;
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
        if (time == -1) {
            break;
        }
        FAIL_IF(
            size < M_INSTR_SIZE || at + (size_t)size > end,
            "instruction %d (time %d, opcode %d, %d bytes) runs past the file",
            stage->data.script_count, time, opcode, size);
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
    FAIL_IF(Reader_Failed(reader) || object_count < 0, "bad header");
    anm_path[M_NAME_SIZE - 1] = '\0';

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
        stage->data.sprite_count += stage->data.objects[i].quad_count;
    }
    FAIL_IF(
        stage->data.sprite_count > quad_count, "%d quads, %d in the header",
        stage->data.sprite_count, quad_count);
    MUST(M_ReadInstances(stage, reader, instances));
    return M_ReadScript(stage, reader, script);
}

// Frees the strip and the ring that vm's script may have built.
static void M_FreeVm(ANM_VM *const vm)
{
    Mem_Free(vm->strip);
    Mem_Free(vm->ring);
}

static M_ELEMS *M_GetElems(const STAGE *const stage)
{
    return &m_Elems[stage - m_Stages];
}

// Removes the elements of stage and releases its files.
static void M_Release(STAGE *const stage)
{
    M_ELEMS *const elems = M_GetElems(stage);
    Chain_Remove(&elems->calc);
    Chain_Remove(&elems->draw_back);
    Chain_Remove(&elems->draw_front);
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
    if (elems->loaded) {
        Anm_Free(stage->data.slot);
    }
    elems->loaded = false;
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
    MUST(Anm_LoadCached(stage->data.slot, anm_path), "%s", path);
    M_GetElems(stage)->loaded = true;
    stage->data.sprites =
        Mem_AllocArrZ((size_t)stage->data.sprite_count, sizeof(ANM_VM));
    return OK;
}

// Sets the camera up as the original's stage does, keeping the play area
// camera's field of view and fog.
static void M_SetUpCamera(STAGE *const stage)
{
    const RENDER_CAMERA *const play_area =
        Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    stage->camera = (STAGE_CAMERA) {
        .position = { 0.0f, 0.0f, -600.0f },
        .direction = { 0.0f, 300.0f, 600.0f },
        .up = { 0.0f, 1.0f, 0.0f },
        .fov = play_area->fov,
        .cut = true,
    };
    stage->fog = M_FogFromColor(
        play_area->fog_color, play_area->fog_near, play_area->fog_far);
    stage->draw_distance = M_DRAW_DISTANCE;
    FrameTimer_Reset(&stage->script.time);
}

RESULT Stage_Load(const int32_t number)
{
    STAGE *const stage = &m_Stages[number & 1];
    // A stage still loaded stays to fade out; the one before it goes.
    m_Faded = m_Current != stage ? m_Current : nullptr;
    for (int32_t i = 0; i < 2; i++) {
        if (&m_Stages[i] != m_Faded) {
            M_Release(&m_Stages[i]);
        }
    }
    m_Current = nullptr;
    g_Stage = stage;
    FAIL_IF(number < 0 || number >= STAGE_COUNT, "no stage %d", number);
    const RESULT result = M_Load(stage, number);
    if (!IS_OK(result)) {
        M_Release(stage);
        return result;
    }
    M_SetUpCamera(stage);
    m_Current = stage;
    return OK;
}

// Resets vm and starts script of the stage's ANM file on it, at the origin.
static void M_StartSprite(
    STAGE *const stage, ANM_VM *const vm, const int32_t script)
{
    vm->pos_offset = (VEC3) {};
    Anm_StartScript(vm, stage->data.slot, script);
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

// Steps the sprites of each object that still animates, until all of an
// object's have ended.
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

// Advances the timer of a move that runs, and returns whether that ended
// it.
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

// Returns the Hermite weights of the start, the goal and the two tangents
// at the timer's fraction of frames.
static void M_Hermite(
    const FRAME_TIMER *const timer, const int32_t frames, float h[4])
{
    const float t = timer->elapsed / (float)frames;
    h[0] = (1.0f + 2.0f * t) * (t - 1.0f) * (t - 1.0f);
    h[1] = (3.0f - 2.0f * t) * t * t;
    h[2] = (1.0f - t) * (1.0f - t) * t;
    h[3] = (t - 1.0f) * t * t;
}

// Steps move by one update and returns where it is.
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
        return Vec3_Add(move->start, Vec3_Scale(span, rate));
    }
    }
}

// Steps move by one update and returns the fog where it is.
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

// Starts move from start along instr's frames, mode and goal.
static void M_StartMove(
    STAGE_MOVE *const move, const VEC3 start, const STAGE_INSTR *const instr)
{
    move->frames = instr->args[0].i;
    move->mode = instr->args[1].i;
    move->start = start;
    move->goal = M_ArgVec3(instr, 2);
    FrameTimer_Reset(&move->timer);
}

// Starts move from start along instr's Hermite curve.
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
        FrameTimer_Reset(&stage->sway.time);
        break;
    case STAGE_OP_CLEAR_COLOR:
        Render_SetClearColor(instr->args[0].u);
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

// Runs the instructions whose time has come, then ticks the script's
// clock, which a STOP holds.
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
    if (stage->sway.mode != STAGE_SWAY_SINE) {
        return;
    }
    FRAME_TIMER *const time = &stage->sway.time;
    const float angle = time->elapsed * M_SWAY_RATE - MATH_PI;
    stage->camera.eye_offset.x = X87_Sin(angle) * M_SWAY_SCALE;
    FrameTimer_Tick(time, GameTime_GetSpeed());
    if (time->current >= M_SWAY_PERIOD) {
        FrameTimer_Set(time, 0);
    }
}

// Advances the moves that the script started, and the sway.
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

// Copies the camera and the fog into the play area's render stage, which
// the ANM VMs read the stage view and the distance fade from.
static void M_Publish(const STAGE *const stage)
{
    const STAGE_CAMERA *const camera = &stage->camera;
    RENDER_CAMERA *const play_area = Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    play_area->position = camera->position;
    play_area->direction = camera->direction;
    play_area->up = camera->up;
    play_area->eye_offset = camera->eye_offset;
    play_area->fov = camera->fov;
    play_area->fog_near = stage->fog.near;
    play_area->fog_far = stage->fog.far;
    play_area->fog_color = stage->fog.color;
    const ANM_STAGE_VIEW view = {
        .position = camera->position,
        .direction = camera->dir,
        .scroll_step = camera->scroll_step,
    };
    Anm_SetStageView(&view);
    Anm_SetDistanceFade(stage->fog.near, stage->fog.far, stage->fog.color);
}

// Returns whether stage waits to fade in: it neither updates nor sets its
// camera up.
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
    camera->dir = Sse_Vec3Normalize(camera->direction);
    M_StepObjects(stage);
    M_RunScript(stage);
    M_Move(stage);
    for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
        Anm_Step(&stage->backdrops[i]);
    }
    Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin = (VEC2) {};
    M_Publish(stage);
    stage->frames++;
    return CHAIN_CONTINUE;
}

// Returns whether the box of object, moved to pos, lies near enough to
// the eye and projects into the play area.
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
    for (int32_t i = 0; i < 8; i++) {
        const VEC3 corner = {
            (i & 4) != 0 ? lo.x : hi.x,
            (i & 2) != 0 ? lo.y : hi.y,
            (i & 1) != 0 ? lo.z : hi.z,
        };
        const VEC3 p = Sse_Vec3Project(
            corner, &view->viewport, &view->projection, &view->view, &world);
        if (p.z < 0.0f || p.z > 1.0f) {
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

// Draws the quads of the objects on layer that are in view, placing and
// sizing the projected ones. A quad's place goes into its sprite's offset,
// so that the script's own position, such as a sway, moves it from there.
static void M_DrawLayer(STAGE *const stage, const int32_t layer, ANM_DRAW draw)
{
    for (int32_t i = 0; i < stage->data.instance_count; i++) {
        const STAGE_INSTANCE *const instance = &stage->data.instances[i];
        const STAGE_OBJECT *const object =
            &stage->data.objects[instance->object];
        if (object->layer != layer || !M_InView(stage, object, instance->pos)) {
            continue;
        }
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
                    vm->scale_x = quad->width / vm->sprite_data->width;
                    vm->scale_changed = true;
                }
                if (quad->height != 0.0f) {
                    vm->scale_y = quad->height / vm->sprite_data->height;
                    vm->scale_changed = true;
                }
            }
            draw.part = (uint32_t)i << 16 | (uint32_t)j;
            Anm_DrawSprite(vm, &draw);
        }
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

// Selects the play area through the stage camera and returns its draw.
// After a camera cut, the tick's views do not blend with the tick before,
// whose camera stood elsewhere.
static ANM_DRAW M_Select(STAGE *const stage)
{
    if (stage->camera.cut) {
        Gfx_CutViews();
        stage->camera.cut = false;
    }
    M_Publish(stage);
    // The shake moves the sprites of the play area, not its views, as the
    // original's draws (0x00402850, 0x00402ca0) copy it into the camera.
    Render_GetCamera(RENDER_STAGE_PLAY_AREA)->origin = Render_GetShake();
    Render_Select(RENDER_STAGE_PLAY_AREA);
    ANM_DRAW draw = *Render_GetDraw();
    draw.interpolate = true;
    return draw;
}

// Starts the fade in of stage once its timer drops below 30: fades the
// play area in from black and shows the objects. The objects hide until
// then.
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

// Counts the fade timer down by a frame. At 0, the fade ends: a stage that
// faded out is done, and a stage that faded in runs on as any other.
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
}

// Clears the depth and the play area to the fog's color, or to black while
// the stage fades in, then, unless the objects are hidden, draws the
// backdrops flat and object layers 0 to 7 through the camera. A stage that
// waits to fade in clears nothing.
static CHAIN_STATUS M_DrawBack(void *const arg)
{
    STAGE *const stage = arg;
    if (stage->fade.state == STAGE_FADE_DONE) {
        return CHAIN_CONTINUE;
    }
    ANM_DRAW draw = {};
    if (!M_IsWaiting(stage)) {
        draw = M_Select(stage);
        GFX_VIEW screen = GfxView_GetScreen();
        Gfx_SetView(&screen);
        Gfx_Clear(GFX_CLEAR_DEPTH, (GFX_COLOR) {});
        Gfx_SetView(&draw.view);
        const bool black = stage->fade.state == STAGE_FADE_IN;
        const uint32_t color = black ? 0 : stage->fog.color;
        Gfx_Clear(GFX_CLEAR_COLOR, M_Rgb(color));
    }
    M_StartFadeIn(stage);
    if (stage->objects_hidden) {
        Anm_ResetColorModulation();
        return CHAIN_CONTINUE;
    }
    if (stage->backdrops[0].sprite_data != nullptr) {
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
    Render_SetFog(true);
    draw.depth_test = GFX_DEPTH_LESS_EQUAL;
    draw.depth_write = true;
    for (int32_t layer = 0; layer < M_FAR_LAYERS; layer++) {
        M_DrawLayer(stage, layer, draw);
    }
    Anm_ResetColorModulation();
    return CHAIN_CONTINUE;
}

// Draws ANM layer 17 in fog over everything, layer 18 without fog, then
// object layers 8 to 11 unless the objects are hidden, and counts the fade
// timer down. A stage that waits to fade in draws no ANM layers.
static CHAIN_STATUS M_DrawFront(void *const arg)
{
    STAGE *const stage = arg;
    if (stage->fade.state == STAGE_FADE_DONE) {
        return CHAIN_CONTINUE;
    }
    ANM_DRAW draw = {};
    if (!M_IsWaiting(stage)) {
        draw = M_Select(stage);
        Render_SetFog(true);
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
    M_StepFade(stage);
    return CHAIN_CONTINUE;
}

RESULT Stage_Register(void)
{
    FAIL_IF(m_Current == nullptr, "no stage is loaded");
    STAGE *const stage = m_Current;
    M_ELEMS *const elems = M_GetElems(stage);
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
}

void Stage_HideObjects(const bool hidden)
{
    if (m_Current != nullptr) {
        m_Current->objects_hidden = hidden;
    }
}
