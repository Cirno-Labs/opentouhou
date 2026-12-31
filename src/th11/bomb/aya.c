#include "th11/bomb.h"
#include "th11/d3dx.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/sound.h"

#include "core/base/color.h"

static int32_t M_UpdateVm(ANM_VM *const vm)
{
    const int32_t segments = vm->int_vars[0] - 1;
    if (vm->strip == nullptr || segments < 1
        || vm->int_vars[0] > vm->strip_capacity) {
        return 0;
    }
    const float increment = (float)vm->int_vars[1] / (float)segments;
    ANM_VERTEX *vertex = vm->strip;
    for (int32_t i = 0; i < segments; i++) {
        vertex->pos.x += (float)(Random_F32Signed() * 8.0);
        vertex->pos.y += (float)(Random_F32Signed() * 8.0);
        vertex++;
        vertex->pos.x += (float)(Random_F32Signed() * 8.0);
        vertex->pos.y += (float)(Random_F32Signed() * 8.0);
        vertex++;
    }
    const float end_v = vertex[-1].v + increment;
    *vertex = vm->strip[0];
    vertex->v = end_v;
    vertex[1] = vm->strip[1];
    vertex[1].v = end_v;
    return 0;
}

static void M_Start(BOMB *const bomb, const BOMB_INPUT *const input)
{
    bomb->pos = input->movement->pos;
    Sound_PlayEffect(SOUND_EFFECT_NEP_00);
    bomb->vm = Bomb_Spawn(37, bomb->pos);
    ANM_VM *const vm = Anm_Find(bomb->vm);
    if (vm != nullptr) {
        vm->on_update = M_UpdateVm;
    }
    Mesh_Destroy(&bomb->mesh);
    if (!Result_Ignore(Mesh_Create(&bomb->mesh, 13, 13, false))) {
        Anm_Remove(&bomb->vm);
    }
    Mesh_Reset(
        &bomb->mesh, (float)(bomb->pos.x - 17.0), (float)(bomb->pos.y - 17.0),
        34.0f, 34.0f);
    input->lose_capture();
    input->count_bomb();
}

static bool M_Update(BOMB *const bomb, const BOMB_INPUT *const input)
{
    ANM_VM *const vm = Anm_Find(bomb->vm);
    if (vm == nullptr) {
        bomb->vm = 0;
    }
    input->set_invulnerable_frames(40);
    if (vm == nullptr) {
        Mesh_Destroy(&bomb->mesh);
        return true;
    }
    bomb->pos = input->movement->pos;
    Anm_PlaceAt(vm, Playfield_ToScreen(bomb->pos));
    bomb->strategy->apply_effects(bomb, input);
    const float vm_radius = vm->scale_y;
    bomb->radius = vm_radius;
    const float radius = (float)((double)vm_radius * 0.5 + vm_radius);
    const VEC3 center = {
        (float)((double)bomb->pos.x + 32.0 + 192.0),
        (float)((double)bomb->pos.y + 16.0),
        bomb->pos.z,
    };
    const float diameter = (float)(2.0 * radius + 40.0);
    const float left = (float)((bomb->pos.x - radius) - 20.0);
    const float top = (float)((bomb->pos.y - radius) - 20.0);
    Mesh_Reset(&bomb->mesh, left, top, diameter, diameter);
    for (int32_t i = 0; i < bomb->mesh.rows * bomb->mesh.columns; i++) {
        ANM_VERTEX *const vertex = &bomb->mesh.vertices[i];
        VEC3 *const position = &bomb->mesh.positions[i];
        const double squared_radius = (double)radius * radius;
        const VEC3 difference = Vec3_Sub(*position, center);
        const float remainder =
            (float)(squared_radius
                    - (float)(difference.x * difference.x
                              + difference.y * difference.y));
        if (remainder >= 0.0f) {
            vertex->color = COLOR_ARGB(0xff, 0xff, 0x40, 0x40);
            const float weight = (float)(remainder / squared_radius);
            const float magnitude = (float)(weight * 64.0);
            const VEC3 displacement =
                Vec3_Scale(D3dx_Vec3Normalize(difference), magnitude);
            vertex->pos.x += displacement.x;
            vertex->pos.y += displacement.y;
            vertex->pos.z = 0.0f;
            position->z = 0.0f;
        } else {
            vertex->color &= 0x00ffffff;
        }
    }
    return false;
}

static int32_t M_CalcDamage(
    BOMB *const bomb, const VEC3 pos, const VEC3 full_size)
{
    const float dx = pos.x - bomb->pos.x;
    const float dy = pos.y - bomb->pos.y;
    const float distance = dx * dx + dy * dy;
    return distance < (double)bomb->radius * bomb->radius ? 17 : 0;
}

const BOMB_STRATEGY g_BombAya = {
    .start = M_Start,
    .update = M_Update,
    .apply_effects = Bomb_ApplyEffects,
    .calc_damage = M_CalcDamage,
};
