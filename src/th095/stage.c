#include "th095/stage.h"

#include "th095/anm.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"
#include "th095/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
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

#define M_CALC_PRIORITY 10
#define M_DRAW_PRIORITY 4
#define M_NAME_OFFSET 0x10
#define M_NAME_SIZE 0x80
#define M_OBJECTS_OFFSET (M_NAME_OFFSET + M_NAME_SIZE)
#define M_QUADS_OFFSET 0x1c
#define M_QUAD_SIZE 0x1c
#define M_INSTANCE_SIZE 0x10
#define M_INSTR_SIZE 8 // without its arguments
// Set in the ease of the hermite opcodes; any bit of the second byte runs
// a move along its tangents and holds the fog.
#define M_HERMITE_FLAG 0x800
// Objects hide past this distance from the eye, nearer than the near
// depth along the view, or past the far depth plus half their size.
#define M_DRAW_DISTANCE 2100.0f
#define M_NEAR_DEPTH 80.0f
#define M_FAR_DEPTH 1280.0f
// The draws until a spell card's background covers the play area.
#define M_SPELL_FADE_FRAMES 60
// A spell card's background: its base and its overlay.
#define M_SPELL_BACKGROUND_COUNT 2
#define M_PHOTO_TRANSITION_ON 2
#define M_PHOTO_TRANSITION_OFF 3
#define M_PHOTO_DRAW_PRIORITY 6
// The dark plate and the two grains that dim the play area around the
// photo area.
#define M_PHOTO_MASK_COUNT 3
#define M_PHOTO_MASK_SCRIPT 0x25 // then the other masks
// The ANM layer 0 draws at a quarter of its colors around the photo area.
#define M_PHOTO_AREA_COLOR COLOR_ARGB(0xff, 0x40, 0x40, 0x40)
// The play area on the screen.
#define M_PLAY_LEFT 128
#define M_PLAY_TOP 16
#define M_PLAY_RIGHT 512
#define M_PLAY_BOTTOM 464
#define M_PLAY_HALF_WIDTH 192
#define M_SWAY_PERIOD 480
#define M_SWAY_DISTANCE 40.0f
#define M_SWAY_TILT_DISTANCE 70.0f
#define M_TILT 0.1f
#define M_ROLL_PERIOD 4800
#define M_ORBIT_PERIOD 2048
#define M_ORBIT_RADIUS 30.0f

// The state that no other module reads.
typedef struct {
    // Counts the draws from 1 since a spell card's background started, up
    // to 60, from which the backdrops and the objects no longer draw; 0
    // while no background runs.
    int32_t spell_frames;
    ANM_ID spell_backgrounds[M_SPELL_BACKGROUND_COUNT];
    // The viewfinder's rectangle while Aya aims, set for one update and
    // the draw after it, in the play area from its top middle; the masks
    // dim the play area around it.
    struct {
        bool active;
        VEC3 pos;
        VEC3 size;
        ANM_VM masks[M_PHOTO_MASK_COUNT];
    } photo_area;
    // Scales the colors of the backdrops and the objects, 0x80 for 1, in
    // the draw after the update that set it; no scaling while its alpha is
    // 0.
    uint32_t photo_color;
} M_STAGE;

static STAGE m_Stage;
static M_STAGE m_Private;

const STAGE *g_Stage;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_PhotoDrawElem;
static bool m_AnmLoaded;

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
    object->corner = M_ReadVec3(reader);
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

static RESULT M_ReadInstances(READER *const reader, const size_t offset)
{
    Reader_Seek(reader, offset);
    while (Reader_ReadI16(reader) >= 0) {
        Reader_Skip(reader, M_INSTANCE_SIZE - 2);
        m_Stage.data.instance_count++;
    }
    FAIL_IF(Reader_Failed(reader), "the instances run past the file");
    m_Stage.data.instances = Mem_AllocArrZ(
        (size_t)m_Stage.data.instance_count, sizeof(STAGE_INSTANCE));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < m_Stage.data.instance_count; i++) {
        STAGE_INSTANCE *const instance = &m_Stage.data.instances[i];
        instance->object = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        instance->pos = M_ReadVec3(reader);
        FAIL_IF(
            instance->object >= m_Stage.data.object_count,
            "instance %d places object %d", i, instance->object);
    }
    return OK;
}

static int32_t M_FindInstr(const size_t *const offsets, const size_t offset)
{
    for (int32_t i = 0; i < m_Stage.data.script_count; i++) {
        if (offsets[i] == offset) {
            return i;
        }
    }
    return -1;
}

static RESULT M_CheckScript(const size_t *const offsets)
{
    const int32_t count = m_Stage.data.script_count;
    FAIL_IF(count == 0, "the script is empty");
    const int16_t last = m_Stage.data.script[count - 1].opcode;
    FAIL_IF(
        last != STAGE_OP_STOP && last != STAGE_OP_JUMP,
        "the script runs past its end");
    for (int32_t i = 0; i < count; i++) {
        STAGE_INSTR *const instr = &m_Stage.data.script[i];
        if (instr->opcode == STAGE_OP_JUMP) {
            const int32_t target =
                M_FindInstr(offsets, (size_t)instr->args[0].u);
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

static RESULT M_ReadScript(READER *const reader, const size_t offset)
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
            m_Stage.data.script_count, time, opcode, size);
        at += (size_t)size;
        m_Stage.data.script_count++;
    }
    const int32_t count = m_Stage.data.script_count;
    m_Stage.data.script = Mem_AllocArrZ((size_t)count, sizeof(STAGE_INSTR));
    size_t *const offsets = Mem_AllocArrZ((size_t)count, sizeof(size_t));
    at = offset;
    for (int32_t i = 0; i < count; i++) {
        STAGE_INSTR *const instr = &m_Stage.data.script[i];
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
    const RESULT result = M_CheckScript(offsets);
    Mem_Free(offsets);
    return result;
}

static RESULT M_Parse(READER *const reader, char *const anm_path)
{
    const int32_t object_count = Reader_ReadI16(reader);
    const int32_t quad_count = Reader_ReadI16(reader);
    const size_t instances = (size_t)(uint32_t)Reader_ReadI32(reader);
    const size_t script = (size_t)(uint32_t)Reader_ReadI32(reader);
    Reader_Skip(reader, 4);
    Reader_ReadBytes(reader, anm_path, M_NAME_SIZE);
    FAIL_IF(Reader_Failed(reader) || object_count < 0, "bad header");
    anm_path[M_NAME_SIZE - 1] = '\0';

    m_Stage.data.objects =
        Mem_AllocArrZ((size_t)object_count, sizeof(STAGE_OBJECT));
    m_Stage.data.object_count = object_count;
    for (int32_t i = 0; i < object_count; i++) {
        Reader_Seek(reader, M_OBJECTS_OFFSET + 4 * (size_t)i);
        const size_t offset = (size_t)(uint32_t)Reader_ReadI32(reader);
        FAIL_IF(Reader_Failed(reader), "object %d runs past the file", i);
        MUST(
            M_ReadObject(reader, offset, &m_Stage.data.objects[i]), "object %d",
            i);
        m_Stage.data.sprite_count += m_Stage.data.objects[i].quad_count;
    }
    FAIL_IF(
        m_Stage.data.sprite_count > quad_count, "%d quads, %d in the header",
        m_Stage.data.sprite_count, quad_count);
    MUST(M_ReadInstances(reader, instances));
    return M_ReadScript(reader, script);
}

static void M_FreeVm(ANM_VM *const vm)
{
    Mem_Free(vm->strip);
    Mem_Free(vm->ring);
}

static void M_Release(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Chain_Remove(&m_PhotoDrawElem);
    if (m_Stage.data.sprites != nullptr) {
        for (int32_t i = 0; i < m_Stage.data.sprite_count; i++) {
            M_FreeVm(&m_Stage.data.sprites[i]);
        }
    }
    for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
        M_FreeVm(&m_Stage.backdrops[i]);
    }
    for (int32_t i = 0; i < M_PHOTO_MASK_COUNT; i++) {
        M_FreeVm(&m_Private.photo_area.masks[i]);
    }
    for (int32_t i = 0; i < m_Stage.data.object_count; i++) {
        Mem_Free(m_Stage.data.objects[i].quads);
    }
    Mem_Free(m_Stage.data.objects);
    Mem_Free(m_Stage.data.instances);
    Mem_Free(m_Stage.data.script);
    Mem_Free(m_Stage.data.sprites);
    if (m_AnmLoaded) {
        Anm_Free(STAGE_ANM_SLOT);
    }
    m_AnmLoaded = false;
    memset(&m_Stage, 0, sizeof(m_Stage));
    memset(&m_Private, 0, sizeof(m_Private));
    Anm_SetPhotoTransition(false);
    g_Stage = nullptr;
}

static RESULT M_Load(const int32_t world)
{
    char path[16];
    snprintf(path, sizeof(path), "world%02d.std", world);
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    char anm_path[M_NAME_SIZE] = {};
    const RESULT result = M_Parse(&reader, anm_path);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    MUST(Anm_Load(STAGE_ANM_SLOT, anm_path), "%s", path);
    m_AnmLoaded = true;
    m_Stage.data.sprites =
        Mem_AllocArrZ((size_t)m_Stage.data.sprite_count, sizeof(ANM_VM));
    return OK;
}

RESULT Stage_Load(const int32_t world)
{
    M_Release();
    FAIL_IF(world < 1 || world > STAGE_WORLD_COUNT, "no world %d", world);
    const RESULT result = M_Load(world);
    if (!IS_OK(result)) {
        M_Release();
        return result;
    }
    m_Stage.camera = (STAGE_CAMERA) {
        .position = { 0.0f, 0.0f, -600.0f },
        .direction = { 0.0f, 300.0f, 600.0f },
        .up = { 0.0f, 1.0f, 0.0f },
        .eye_offset = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->eye_offset,
        .fov = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->fov,
    };
    FrameTimer_Reset(&m_Stage.script.time);
    FrameTimer_Reset(&m_Stage.motion.time);
    g_Stage = &m_Stage;
    return OK;
}

static void M_StartQuads(void)
{
    int16_t count = 0;
    for (int32_t i = 0; i < m_Stage.data.object_count; i++) {
        STAGE_OBJECT *const object = &m_Stage.data.objects[i];
        object->animating = true;
        for (int32_t j = 0; j < object->quad_count; j++) {
            STAGE_QUAD *const quad = &object->quads[j];
            Anm_StartScript(
                &m_Stage.data.sprites[count], STAGE_ANM_SLOT, quad->script);
            quad->sprite = count++;
        }
    }
}

static void M_StepObjects(void)
{
    for (int32_t i = 0; i < m_Stage.data.object_count; i++) {
        STAGE_OBJECT *const object = &m_Stage.data.objects[i];
        if (!object->animating) {
            continue;
        }
        int32_t running = 0;
        for (int32_t j = 0; j < object->quad_count; j++) {
            if (!Anm_Step(&m_Stage.data.sprites[object->quads[j].sprite])) {
                running++;
            }
        }
        if (running == 0) {
            object->animating = false;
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
    FrameTimer_Reset(&move->timer);
    move->frames = instr->args[0].i;
    move->ease = instr->args[1].i;
    move->start = start;
    move->goal = M_ArgVec3(instr, 2);
}

static void M_StartHermite(
    STAGE_MOVE *const move, const VEC3 start, const STAGE_INSTR *const instr)
{
    FrameTimer_Reset(&move->timer);
    move->frames = instr->args[0].i;
    move->ease = instr->args[1].i | M_HERMITE_FLAG;
    move->start = start;
    move->start_tangent = M_ArgVec3(instr, 2);
    move->goal = M_ArgVec3(instr, 5);
    move->goal_tangent = M_ArgVec3(instr, 8);
}

static void M_RunInstr(const STAGE_INSTR *const instr)
{
    STAGE_CAMERA *const camera = &m_Stage.camera;
    switch (instr->opcode) {
    case STAGE_OP_POS:
        camera->position = M_ArgVec3(instr, 0);
        break;
    case STAGE_OP_POS_EASE:
        M_StartMove(&m_Stage.moves.pos, camera->position, instr);
        break;
    case STAGE_OP_DIR:
        camera->direction = M_ArgVec3(instr, 0);
        break;
    case STAGE_OP_DIR_EASE:
        M_StartMove(&m_Stage.moves.dir, camera->direction, instr);
        break;
    case STAGE_OP_UP:
        camera->up = M_ArgVec3(instr, 0);
        break;
    case STAGE_OP_FOV:
        camera->fov = instr->args[0].f;
        break;
    case STAGE_OP_FOG:
        m_Stage.fog = (STAGE_FOG) {
            .near = instr->args[1].f,
            .far = instr->args[2].f,
            .color = instr->args[0].u,
        };
        m_Stage.moves.fog.goal = m_Stage.fog;
        Render_SetClearColor(m_Stage.fog.color);
        break;
    case STAGE_OP_FOG_EASE: {
        STAGE_FOG_MOVE *const move = &m_Stage.moves.fog;
        FrameTimer_Reset(&move->timer);
        move->frames = instr->args[0].i;
        move->ease = instr->args[1].i;
        move->start = m_Stage.fog;
        move->goal = (STAGE_FOG) {
            .near = instr->args[3].f,
            .far = instr->args[4].f,
            .color = instr->args[2].u,
        };
        break;
    }
    case STAGE_OP_POS_HERMITE:
        M_StartHermite(&m_Stage.moves.pos, camera->position, instr);
        break;
    case STAGE_OP_DIR_HERMITE:
        M_StartHermite(&m_Stage.moves.dir, camera->direction, instr);
        break;
    case STAGE_OP_MOTION:
        m_Stage.motion.mode = (uint8_t)instr->args[0].u;
        break;
    case STAGE_OP_CLEAR_COLOR:
        Render_SetClearColor(instr->args[0].u);
        break;
    case STAGE_OP_BACKDROP: {
        ANM_VM *const backdrop = &m_Stage.backdrops[instr->args[0].i];
        if (instr->args[1].i >= 0) {
            Anm_StartScript(backdrop, STAGE_ANM_SLOT, instr->args[1].i);
        } else {
            backdrop->visible = false;
        }
        break;
    }
    default:
        break;
    }
}

// Runs the instructions whose time has come; returns false once the script
// holds at its stop, which also holds its time.
static bool M_RunScript(void)
{
    while (true) {
        const STAGE_INSTR *const instr =
            &m_Stage.data.script[m_Stage.script.index];
        if (instr->time > m_Stage.script.time.current) {
            return true;
        }
        if (instr->opcode == STAGE_OP_STOP) {
            return false;
        }
        if (instr->opcode == STAGE_OP_JUMP) {
            FrameTimer_Set(&m_Stage.script.time, instr->args[1].i);
            m_Stage.script.index = instr->args[0].i;
            continue;
        }
        M_RunInstr(instr);
        m_Stage.script.index++;
    }
}

// Advances a move's timer and returns its eased time, or a negative time
// while it does not run. Its last frame ends it at 1.
static float M_StepTime(FRAME_TIMER *const timer, int32_t *const frames)
{
    if (*frames <= 0) {
        return -1.0f;
    }
    FrameTimer_Tick(timer, GameTime_GetSpeed());
    if (timer->current >= *frames) {
        *frames = 0;
        return 1.0f;
    }
    return timer->elapsed / (float)*frames;
}

static float M_Lerp(const float start, const float goal, const float t)
{
    return (goal - start) * t + start;
}

static float M_Hermite(
    const float start, const float goal, const float start_tangent,
    const float goal_tangent, const float t)
{
    const float start_weight = (t - 1.0f) * (t - 1.0f) * (2.0f * t + 1.0f);
    const float goal_weight = t * t * (3.0f - 2.0f * t);
    const float start_tangent_weight = (1.0f - t) * (1.0f - t) * t;
    const float goal_tangent_weight = (t - 1.0f) * t * t;
    return start_weight * start + goal_weight * goal
        + start_tangent_weight * start_tangent
        + goal_tangent_weight * goal_tangent;
}

static bool M_IsHermite(const int32_t ease)
{
    return (ease >> 8 & 0xff) != 0;
}

static void M_StepMove(STAGE_MOVE *const move, VEC3 *const out)
{
    float t = M_StepTime(&move->timer, &move->frames);
    if (t < 0.0f) {
        return;
    }
    t = Anm_Ease(move->ease & 0xff, t);
    if (!M_IsHermite(move->ease)) {
        out->x = M_Lerp(move->start.x, move->goal.x, t);
        out->y = M_Lerp(move->start.y, move->goal.y, t);
        out->z = M_Lerp(move->start.z, move->goal.z, t);
        return;
    }
    out->x = M_Hermite(
        move->start.x, move->goal.x, move->start_tangent.x,
        move->goal_tangent.x, t);
    out->y = M_Hermite(
        move->start.y, move->goal.y, move->start_tangent.y,
        move->goal_tangent.y, t);
    out->z = M_Hermite(
        move->start.z, move->goal.z, move->start_tangent.z,
        move->goal_tangent.z, t);
}

static void M_StepFogMove(STAGE_FOG_MOVE *const move)
{
    float t = M_StepTime(&move->timer, &move->frames);
    if (t < 0.0f || M_IsHermite(move->ease)) {
        return;
    }
    t = Anm_Ease(move->ease & 0xff, t);
    uint32_t color = 0;
    for (int32_t shift = 0; shift < 32; shift += 8) {
        const float start = (float)(move->start.color >> shift & 0xff);
        const float goal = (float)(move->goal.color >> shift & 0xff);
        const uint8_t channel = (uint8_t)(int32_t)M_Lerp(start, goal, t);
        color |= (uint32_t)channel << shift;
    }
    m_Stage.fog.color = color;
    m_Stage.fog.near = M_Lerp(move->start.near, move->goal.near, t);
    m_Stage.fog.far = M_Lerp(move->start.far, move->goal.far, t);
    Render_SetClearColor(color);
}

// Advances the motion's timer and wraps it at period; returns the angle
// that the motion takes this update, from -pi.
static float M_MotionAngle(const int32_t period)
{
    FRAME_TIMER *const time = &m_Stage.motion.time;
    const float angle =
        time->elapsed * MATH_PI * 2.0f / (float)period - MATH_PI;
    FrameTimer_Tick(time, GameTime_GetSpeed());
    if (time->current >= period) {
        FrameTimer_Reset(time);
    }
    return angle;
}

static void M_Motion(void)
{
    STAGE_CAMERA *const camera = &m_Stage.camera;
    switch (m_Stage.motion.mode) {
    case STAGE_MOTION_SWAY: {
        const float angle = M_MotionAngle(M_SWAY_PERIOD);
        camera->eye_offset.x = X87_Sin(angle) * M_SWAY_DISTANCE;
        break;
    }
    case STAGE_MOTION_SWAY_TILT: {
        const float angle = M_MotionAngle(M_SWAY_PERIOD);
        camera->eye_offset.x = X87_Sin(angle) * M_SWAY_TILT_DISTANCE;
        camera->up.x = -X87_Sin(angle) * M_TILT;
        break;
    }
    case STAGE_MOTION_ROLL: {
        const float angle = M_MotionAngle(M_ROLL_PERIOD);
        camera->up.x = X87_Sin(angle);
        camera->up.z = X87_Cos(angle);
        break;
    }
    case STAGE_MOTION_ORBIT: {
        const float angle = M_MotionAngle(M_ORBIT_PERIOD);
        camera->eye_offset.x = X87_Sin(angle) * M_ORBIT_RADIUS;
        camera->eye_offset.z = X87_Cos(angle) * M_ORBIT_RADIUS;
        camera->up.x = -X87_Sin(angle) * M_TILT;
        break;
    }
    default:
        break;
    }
}

static void M_Publish(void)
{
    const STAGE_CAMERA *const camera = &m_Stage.camera;
    RENDER_CAMERA *const play_area = Render_GetCamera(RENDER_STAGE_PLAY_AREA);
    play_area->position = camera->position;
    play_area->direction = camera->direction;
    play_area->up = camera->up;
    play_area->eye_offset = camera->eye_offset;
    play_area->fov = camera->fov;
    play_area->fog_near = m_Stage.fog.near;
    play_area->fog_far = m_Stage.fog.far;
    play_area->fog_color = m_Stage.fog.color;
    Anm_SetDistanceFade(m_Stage.fog.near, m_Stage.fog.far, m_Stage.fog.color);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (Anm_IsPhotoHeld() || Anm_IsPhotoTransition()) {
        return CHAIN_CONTINUE;
    }
    STAGE_CAMERA *const camera = &m_Stage.camera;
    camera->dir = Sse_Vec3Normalize(camera->direction);
    m_Private.photo_color = 0;
    M_StepObjects();
    if (M_RunScript()) {
        FrameTimer_Tick(&m_Stage.script.time, GameTime_GetSpeed());
    }
    M_StepMove(&m_Stage.moves.pos, &camera->position);
    M_StepMove(&m_Stage.moves.dir, &camera->direction);
    M_StepFogMove(&m_Stage.moves.fog);
    M_Motion();
    for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
        Anm_Step(&m_Stage.backdrops[i]);
    }
    if (m_Private.photo_area.active) {
        for (int32_t i = 0; i < M_PHOTO_MASK_COUNT; i++) {
            Anm_Step(&m_Private.photo_area.masks[i]);
        }
    }
    m_Private.photo_area.active = false;
    M_Publish();
    return CHAIN_CONTINUE;
}

static bool M_InView(const STAGE_OBJECT *const object, const VEC3 pos)
{
    const STAGE_CAMERA *const camera = &m_Stage.camera;
    const VEC3 half = Vec3_Scale(object->size, 0.5f);
    const VEC3 center = Vec3_Add(Vec3_Add(object->corner, pos), half);
    const VEC3 eye = Vec3_Add(camera->position, camera->eye_offset);
    const VEC3 to = Vec3_Sub(center, eye);
    if (Vec3_Dot(to, to) > M_DRAW_DISTANCE * M_DRAW_DISTANCE) {
        return false;
    }
    const float depth = Vec3_Dot(to, camera->dir);
    const float far = Vec3_Length(object->size) / 2.0f + M_FAR_DEPTH;
    return depth <= far && depth >= M_NEAR_DEPTH;
}

static void M_DrawLayer(const int32_t layer)
{
    Render_Select(RENDER_STAGE_PLAY_AREA);
    ANM_DRAW draw = *Render_GetDraw();
    draw.depth_test = GFX_DEPTH_LESS_EQUAL;
    draw.depth_write = true;
    for (int32_t i = 0; i < m_Stage.data.instance_count; i++) {
        const STAGE_INSTANCE *const instance = &m_Stage.data.instances[i];
        const STAGE_OBJECT *const object =
            &m_Stage.data.objects[instance->object];
        if (object->layer != layer || !M_InView(object, instance->pos)) {
            continue;
        }
        for (int32_t j = 0; j < object->quad_count; j++) {
            const STAGE_QUAD *const quad = &object->quads[j];
            ANM_VM *const vm = &m_Stage.data.sprites[quad->sprite];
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
            Render_SetFog(vm->draw_mode == ANM_DRAW_MODE_WORLD);
            Anm_DrawSprite(vm, &draw);
        }
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_Publish();
    GFX_VIEW screen = GfxView_GetScreen();
    Gfx_SetView(&screen);
    Gfx_Clear(GFX_CLEAR_DEPTH, (GFX_COLOR) {});
    if ((m_Private.photo_color >> 24) != 0) {
        Anm_SetColorModulation(m_Private.photo_color);
    }
    if (m_Private.spell_frames < M_SPELL_FADE_FRAMES) {
        if (m_Stage.backdrops[0].sprite_data != nullptr) {
            Render_SelectFlat(RENDER_STAGE_PLAY_AREA);
            Render_SetFog(false);
            ANM_DRAW draw = *Render_GetDraw();
            draw.depth_test = GFX_DEPTH_LESS_EQUAL;
            draw.depth_write = false;
            for (int32_t i = 0; i < STAGE_BACKDROP_COUNT; i++) {
                ANM_VM *const backdrop = &m_Stage.backdrops[i];
                if (backdrop->sprite_data != nullptr) {
                    Anm_DrawSprite(backdrop, &draw);
                }
            }
        }
        Render_SetFog(true);
        for (int32_t layer = 0; layer < STAGE_LAYER_COUNT; layer++) {
            M_DrawLayer(layer);
        }
        if (m_Private.spell_frames != 0) {
            m_Private.spell_frames++;
        }
    }
    Render_SelectFlat(RENDER_STAGE_PLAY_AREA);
    Anm_ResetColorModulation();
    Render_SetFog(false);
    if (m_Private.photo_area.active) {
        Anm_SetColorModulation(M_PHOTO_AREA_COLOR);
    }
    return CHAIN_CONTINUE;
}

// Draws the masks over the play area outside the photo area, in the bands
// above, below, left and right of it.
static CHAIN_STATUS M_DrawPhotoArea(void *const arg)
{
    if (!m_Private.photo_area.active) {
        return CHAIN_CONTINUE;
    }
    Anm_ResetColorModulation();
    const VEC3 pos = m_Private.photo_area.pos;
    const VEC3 size = m_Private.photo_area.size;
    // Each sum rounds to a float, so an edge a hair left of a pixel can
    // round onto it before the cut to an integer.
    const float left_x = pos.x - size.x / 2.0f + (float)M_PLAY_LEFT;
    const float right_x = size.x / 2.0f + pos.x + (float)M_PLAY_LEFT;
    int32_t left = (int32_t)(left_x + (float)M_PLAY_HALF_WIDTH);
    int32_t top = (int32_t)(pos.y - size.y / 2.0f + (float)M_PLAY_TOP);
    int32_t right = (int32_t)(right_x + (float)M_PLAY_HALF_WIDTH);
    int32_t bottom = (int32_t)(size.y / 2.0f + pos.y + (float)M_PLAY_TOP);
    left = left < M_PLAY_LEFT ? M_PLAY_LEFT : left;
    right = right > M_PLAY_RIGHT ? M_PLAY_RIGHT : right;
    top = top < M_PLAY_TOP ? M_PLAY_TOP : top;
    bottom = bottom > M_PLAY_BOTTOM ? M_PLAY_BOTTOM : bottom;
    const float l = (float)left;
    const float t = (float)top;
    const float r = (float)right;
    const float b = (float)bottom;
    const float play_l = (float)M_PLAY_LEFT;
    const float play_t = (float)M_PLAY_TOP;
    const float play_r = (float)M_PLAY_RIGHT;
    const float play_b = (float)M_PLAY_BOTTOM;
    const VIEWPORT bands[] = {
        { play_l, play_t, play_r - play_l, t - play_t, 0.0f, 1.0f },
        { play_l, b, play_r - play_l, play_b - b, 0.0f, 1.0f },
        { play_l, t, l - play_l, b - t, 0.0f, 1.0f },
        { r, t, play_r - r, b - t, 0.0f, 1.0f },
    };
    for (size_t i = 0; i < ARRAY_SIZE(bands); i++) {
        if (bands[i].width <= 0.0f || bands[i].height <= 0.0f) {
            continue;
        }
        ANM_DRAW draw = Anm_GetScreenDraw();
        draw.view = Anm_GetScreenView(bands[i], ANM_VIEW_SCREEN);
        for (int32_t j = 0; j < M_PHOTO_MASK_COUNT; j++) {
            Anm_DrawSprite(&m_Private.photo_area.masks[j], &draw);
        }
    }
    return CHAIN_CONTINUE;
}

RESULT Stage_Register(void)
{
    FAIL_IF(g_Stage == nullptr, "no stage is loaded");
    M_StartQuads();
    m_Stage.script.index = 0;
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_PhotoDrawElem, M_DrawPhotoArea, nullptr);
    return Chain_AddDraw(&m_PhotoDrawElem, M_PHOTO_DRAW_PRIORITY);
}

void Stage_Remove(void)
{
    M_Release();
}

void Stage_StartSpellBackground(const int32_t slot, const VEC3 at)
{
    m_Private.spell_frames = 1;
    for (int32_t i = 0; i < M_SPELL_BACKGROUND_COUNT; i++) {
        m_Private.spell_backgrounds[i] = Anm_SpawnAt(slot, i, at);
    }
}

void Stage_StopSpellBackground(void)
{
    m_Private.spell_frames = 0;
    for (int32_t i = 0; i < M_SPELL_BACKGROUND_COUNT; i++) {
        Anm_Remove(&m_Private.spell_backgrounds[i]);
    }
}

void Stage_InterruptSpellBackground(const int16_t interrupt)
{
    for (int32_t i = 0; i < M_SPELL_BACKGROUND_COUNT; i++) {
        Anm_Interrupt(m_Private.spell_backgrounds[i], interrupt);
    }
}

void Stage_SetPhotoTransition(const bool active)
{
    Anm_SetPhotoTransition(active);
    const int16_t interrupt =
        active ? M_PHOTO_TRANSITION_ON : M_PHOTO_TRANSITION_OFF;
    for (int32_t i = 0; i < M_SPELL_BACKGROUND_COUNT; i++) {
        ANM_VM *const vm = Anm_Find(m_Private.spell_backgrounds[i]);
        if (vm == nullptr) {
            continue;
        }
        vm->pending_interrupt = interrupt;
        Anm_Step(vm);
    }
}

void Stage_SetPhotoArea(const int32_t slot, const VEC3 pos, const VEC3 size)
{
    m_Private.photo_area.active = true;
    m_Private.photo_area.pos = pos;
    m_Private.photo_area.size = size;
    if (!m_Private.photo_area.masks[0].visible) {
        for (int32_t i = 0; i < M_PHOTO_MASK_COUNT; i++) {
            ANM_VM *const mask = &m_Private.photo_area.masks[i];
            Anm_StartScript(mask, slot, M_PHOTO_MASK_SCRIPT + i);
            // The masks run at full speed while aiming slows the game.
            mask->full_speed = true;
        }
    }
}

void Stage_SetPhotoColor(const uint32_t color)
{
    m_Private.photo_color = color;
}
