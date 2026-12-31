#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/laser_pool.h"
#include "th11/random.h"

static void M_Start(BOMB *const bomb, const BOMB_INPUT *const input)
{
    bomb->pos = input->movement->pos;
    bomb->pos.y = (float)(bomb->pos.y - 32.0);
    bomb->vm = Bomb_Spawn(43, bomb->pos);
    VEC3 origin = bomb->pos;
    origin.x = (float)(origin.x - 60.0);
    origin.y = (float)(origin.y + 64.0);
    Mesh_Destroy(&bomb->mesh);
    const int32_t columns = ((int32_t)origin.y + 32) / 32 + 2;
    if (!Result_Ignore(Mesh_Create(&bomb->mesh, 4, columns, true))) {
        Anm_Remove(&bomb->vm);
    }
    Mesh_Reset(&bomb->mesh, origin.x, 0.0f, 120.0f, (float)(origin.y + 32.0));
    const int32_t count = bomb->mesh.columns;
    for (int32_t column = 0; column < count; column++) {
        for (int32_t row = 0; row < 4; row++) {
            bomb->mesh.positions[row * count + column].x +=
                (float)(Random_F32Signed() * 4.0);
        }
        bomb->mesh.vertices[count + column].color =
            column < count - 1 ? 0xffff8080 : 0xffffffff;
        bomb->mesh.vertices[2 * count + column].color =
            column < count - 1 ? 0xffff8080 : 0xffffffff;
    }
    input->lose_capture();
    input->set_invulnerable_frames(120);
    input->count_bomb();
}

// Returns whether a clear drops items: only while no spell card runs.
static bool M_Items(const BOMB_INPUT *const input)
{
    return !*input->spell_active;
}

static void M_ApplyEffects(BOMB *const bomb, const BOMB_INPUT *const input)
{
    Bomb_ClearCircle(input, bomb->pos, 48.0f);
    const bool items = M_Items(input);
    const bool restricted = !items
        && *input->spell_id >= BULLET_RESTRICTED_SPELL_FIRST
        && *input->spell_id <= BULLET_RESTRICTED_SPELL_LAST;
    const float half_width = restricted ? (float)(32.0 / 3.0) : 32.0f;
    BulletPool_ClearBand(bomb->pos, 32.0f, items);
    input->clear_enemies_in_band(bomb->pos, half_width, items);
    // The enemy clear may end the spell card, so the lasers read it again.
    const uint32_t laser_flags = M_Items(input) ? LASER_CLEAR_ITEMS : 0;
    LaserPool_ClearCircle(bomb->pos, 48.0f, laser_flags, true);
    VEC3 center = bomb->pos;
    center.y = (float)(center.y - 224.0);
    const VEC3 size = { 32.0f, 448.0f, 0.0f };
    LaserPool_ClearRect(center, size, M_Items(input), true);
}

static bool M_Update(BOMB *const bomb, const BOMB_INPUT *const input)
{
    if (Anm_Find(bomb->vm) == nullptr) {
        bomb->vm = 0;
        return true;
    }
    if (bomb->timer.current > 90) {
        Anm_Interrupt(bomb->vm, 1);
        Mesh_Destroy(&bomb->mesh);
        return true;
    }
    const int32_t count = bomb->mesh.columns;
    for (int32_t column = 0; column < count - 1; column++) {
        float offset = (float)(Random_F32Signed() * 8.0);
        bomb->mesh.vertices[count + column].pos.x =
            bomb->mesh.positions[count + column].x + offset;
        offset = (float)(Random_F32Signed() * 8.0);
        bomb->mesh.vertices[2 * count + column].pos.x =
            bomb->mesh.positions[2 * count + column].x + offset;
    }
    bomb->strategy->apply_effects(bomb, input);
    return false;
}

static int32_t M_CalcDamage(
    BOMB *const bomb, const VEC3 pos, const VEC3 full_size)
{
    const float dx = pos.x - bomb->pos.x;
    const float dy = pos.y - bomb->pos.y;
    if (dx * dx + dy * dy < 2304.0f) {
        return 50;
    }
    const float min_x = (float)(pos.x - full_size.x * 0.5);
    const float min_y = (float)(pos.y - full_size.y * 0.5);
    const float max_x = (float)(pos.x + full_size.x * 0.5);
    const float max_y = (float)(pos.y + full_size.y * 0.5);
    const float left = (float)(bomb->pos.x - 16.0);
    const float top = (float)((bomb->pos.y - 224.0) - 224.0);
    const float right = (float)(bomb->pos.x + 16.0);
    const float bottom = (float)((bomb->pos.y - 224.0) + 224.0);
    return left > max_x || top > max_y || right < min_x || bottom < min_y //
        ? 0
        : 8;
}

const BOMB_STRATEGY g_BombAlice = {
    .start = M_Start,
    .update = M_Update,
    .apply_effects = M_ApplyEffects,
    .calc_damage = M_CalcDamage,
};
