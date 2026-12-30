#include "th11/anm/lists.h"

#include "th11/anm/file.h"
#include "th11/anm/texture.h"

#include "core/base/memory.h"

#include <string.h>

#define M_FONT_SIZE 16

typedef struct {
    ANM_VM pool[ANM_POOL_SIZE];
    bool pool_used[ANM_POOL_SIZE];
    int32_t next_free;
    ANM_ID next_id;
    ANM_VM *primary_head;
    ANM_VM *primary_tail;
    ANM_VM *secondary_head;
    ANM_VM *secondary_tail;
    ANM_VM *layers[ANM_LAYER_SECONDARY_FRONT + 1];
} M_STATE;

static M_STATE *m_State;
static const ALLOCATOR *m_Allocator;

static bool M_InPool(const ANM_VM *const vm)
{
    return (uintptr_t)vm >= (uintptr_t)&m_State->pool[0]
        && (uintptr_t)vm < (uintptr_t)&m_State->pool[ANM_POOL_SIZE];
}

static ANM_VM *M_Allocate(void)
{
    int32_t slot = m_State->next_free;
    ANM_VM *vm = &m_State->pool[slot];
    if (m_State->pool_used[slot]) {
        slot = (slot + 1) % ANM_POOL_SIZE;
        m_State->next_free = slot;
        vm = &m_State->pool[slot];
        if (m_State->pool_used[slot]) {
            vm = Mem_AllocZ(sizeof(ANM_VM));
            Anm_InitVm(vm);
        } else {
            m_State->pool_used[slot] = true;
        }
    } else {
        m_State->pool_used[slot] = true;
    }
    m_State->next_free = (m_State->next_free + 1) % ANM_POOL_SIZE;
    return vm;
}

static ANM_ID M_NextId(void)
{
    m_State->next_id++;
    if (m_State->next_id == 0) {
        m_State->next_id++;
    }
    return m_State->next_id;
}

static void M_Register(ANM_VM *const vm, const ANM_SPAWN spawn)
{
    const bool primary =
        spawn == ANM_SPAWN_PRIMARY_BACK || spawn == ANM_SPAWN_PRIMARY_FRONT;
    const bool front =
        spawn == ANM_SPAWN_PRIMARY_FRONT || spawn == ANM_SPAWN_SECONDARY_FRONT;
    ANM_VM **const head =
        primary ? &m_State->primary_head : &m_State->secondary_head;
    ANM_VM **const tail =
        primary ? &m_State->primary_tail : &m_State->secondary_tail;
    vm->next = nullptr;
    vm->prev = nullptr;
    if (*head == nullptr) {
        *head = vm;
        *tail = vm;
    } else if (front) {
        vm->next = *head;
        (*head)->prev = vm;
        *head = vm;
    } else {
        vm->prev = *tail;
        (*tail)->next = vm;
        *tail = vm;
    }
    vm->id = M_NextId();
}

static ANM_ID M_Spawn(
    const ANM_SPAWN spawn, const int32_t slot, const int32_t script,
    const int32_t layer, const VEC3 pos, const bool game_random)
{
    ANM_VM *const vm = M_Allocate();
    vm->layer = layer;
    vm->game_random = game_random;
    // The original places a spawned VM by its offset.
    vm->pos = (VEC3) {};
    vm->origin = (VEC3) {};
    vm->script_index = (int16_t)script;
    vm->pos_offset = pos;
    vm->font_width = M_FONT_SIZE;
    vm->font_height = M_FONT_SIZE;
    const ANM_FILE *const file = Anm_GetFile(slot);
    if (file == nullptr || script < 0 || script >= file->script_count) {
        Anm_StartScript(vm, slot, script);
    } else {
        Anm_ChangeScript(vm, slot, script);
    }
    M_Register(vm, spawn);
    return vm->id;
}

ANM_ID Anm_Spawn(
    const ANM_SPAWN spawn, const int32_t slot, const int32_t script,
    const int32_t layer)
{
    return M_Spawn(spawn, slot, script, layer, (VEC3) {}, false);
}

ANM_ID Anm_SpawnAt(
    const ANM_SPAWN spawn, const int32_t slot, const int32_t script,
    const int32_t layer, const VEC3 pos)
{
    return M_Spawn(spawn, slot, script, layer, pos, true);
}

ANM_ID Anm_SpawnChild(
    ANM_VM *const vm, const ANM_SPAWN spawn, const int32_t script)
{
    const ANM_ID id = Anm_Spawn(spawn, vm->file, script, vm->layer);
    ANM_VM *const child = Anm_Find(id);
    Anm_LinkChild(vm, child);
    child->origin = vm->pos;
    child->pos_offset = vm->pos_offset;
    return id;
}

void Anm_LinkChild(ANM_VM *const vm, ANM_VM *const child)
{
    child->next_child = vm->next_child;
    if (vm->next_child != nullptr) {
        vm->next_child->prev_child = child;
    }
    vm->next_child = child;
    child->prev_child = vm;
}

ANM_VM *Anm_Find(const ANM_ID id)
{
    if (id == 0) {
        return nullptr;
    }
    for (ANM_VM *vm = m_State->primary_head; vm != nullptr; vm = vm->next) {
        if (vm->id == id) {
            return vm;
        }
    }
    for (ANM_VM *vm = m_State->secondary_head; vm != nullptr; vm = vm->next) {
        if (vm->id == id) {
            return vm;
        }
    }
    return nullptr;
}

void Anm_PlaceAt(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos_offset = pos;
    if (vm->prev_child != nullptr) {
        return;
    }
    for (ANM_VM *child = vm->next_child; child != nullptr;
         child = child->next_child) {
        child->pos_offset = pos;
    }
}

void Anm_Remove(ANM_ID *const id)
{
    ANM_VM *const vm = Anm_Find(*id);
    *id = 0;
    if (vm == nullptr) {
        return;
    }
    vm->removing = true;
    if (vm->prev_child == nullptr) {
        for (ANM_VM *child = vm->next_child; child != nullptr;
             child = child->next_child) {
            child->removing = true;
        }
    }
}

static void M_Interrupt(
    const ANM_ID id, const int16_t interrupt, const bool step)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm == nullptr) {
        return;
    }
    vm->pending_interrupt = interrupt;
    if (step) {
        Anm_Step(vm);
    }
    if (vm->prev_child != nullptr) {
        return;
    }
    for (ANM_VM *child = vm->next_child; child != nullptr;
         child = child->next_child) {
        child->pending_interrupt = interrupt;
        if (step) {
            Anm_Step(child);
        }
    }
}

void Anm_Interrupt(const ANM_ID id, const int16_t interrupt)
{
    M_Interrupt(id, interrupt, false);
}

void Anm_InterruptNow(const ANM_ID id, const int16_t interrupt)
{
    M_Interrupt(id, interrupt, true);
}

void Anm_RemoveFile(const int32_t slot)
{
    if (m_State == nullptr) {
        return;
    }
    for (ANM_VM *vm = m_State->primary_head; vm != nullptr; vm = vm->next) {
        if (vm->file == slot || vm->script_file == slot) {
            vm->removing = true;
        }
    }
    for (ANM_VM *vm = m_State->secondary_head; vm != nullptr; vm = vm->next) {
        if (vm->file == slot || vm->script_file == slot) {
            vm->removing = true;
        }
    }
}

static void M_Unlink(ANM_VM *const vm)
{
    if (vm == m_State->primary_tail) {
        m_State->primary_tail = vm->prev;
    }
    if (vm == m_State->primary_head) {
        m_State->primary_head = vm->next;
    }
    if (vm == m_State->secondary_tail) {
        m_State->secondary_tail = vm->prev;
    }
    if (vm == m_State->secondary_head) {
        m_State->secondary_head = vm->next;
    }
    if (vm->next != nullptr) {
        vm->next->prev = vm->prev;
    }
    if (vm->prev != nullptr) {
        vm->prev->next = vm->next;
    }
    vm->next = nullptr;
    vm->prev = nullptr;
    if (vm->next_child != nullptr) {
        vm->next_child->prev_child = vm->prev_child;
    }
    if (vm->prev_child != nullptr) {
        vm->prev_child->next_child = vm->next_child;
    }
    vm->next_child = nullptr;
    vm->prev_child = nullptr;
}

static void M_RemoveVm(ANM_VM *const vm)
{
    M_Unlink(vm);
    Mem_Free(vm->strip);
    vm->strip = nullptr;
    Mem_Free(vm->ring);
    vm->ring = nullptr;
    if (M_InPool(vm)) {
        m_State->pool_used[vm - m_State->pool] = false;
        Anm_InitVm(vm);
        return;
    }
    Mem_Free(vm);
}

static void M_ListInLayer(
    ANM_VM *const vm, ANM_VM **const tails, const int32_t first,
    const int32_t last)
{
    if (first == ANM_LAYER_SECONDARY && vm->layer != ANM_LAYER_SECONDARY
        && vm->layer != ANM_LAYER_SECONDARY_FRONT) {
        vm->layer = ANM_LAYER_SECONDARY;
    }
    const int32_t layer = vm->layer;
    if (layer < first || layer > last) {
        return;
    }
    vm->next_in_layer = nullptr;
    if (tails[layer] == nullptr) {
        m_State->layers[layer] = vm;
    } else {
        tails[layer]->next_in_layer = vm;
    }
    tails[layer] = vm;
}

static void M_UpdateList(
    ANM_VM *const head, const int32_t first, const int32_t last)
{
    ANM_VM *tails[ANM_LAYER_SECONDARY_FRONT + 1] = {};
    for (int32_t layer = first; layer <= last; layer++) {
        m_State->layers[layer] = nullptr;
    }
    ANM_VM *vm = head;
    while (vm != nullptr) {
        ANM_VM *const next = vm->next;
        if (vm->removing) {
            M_RemoveVm(vm);
        } else {
            if (vm->on_tick != nullptr) {
                vm->on_tick(vm);
            }
            if (Anm_Step(vm)) {
                M_RemoveVm(vm);
            } else {
                M_ListInLayer(vm, tails, first, last);
            }
        }
        vm = next;
    }
}

void Anm_UpdatePrimary(void)
{
    M_UpdateList(m_State->primary_head, 0, ANM_LAYER_COUNT - 1);
}

void Anm_UpdateSecondary(void)
{
    M_UpdateList(
        m_State->secondary_head, ANM_LAYER_SECONDARY,
        ANM_LAYER_SECONDARY_FRONT);
}

ANM_VM *Anm_GetLayer(const int32_t layer)
{
    if (layer < 0 || layer > ANM_LAYER_SECONDARY_FRONT) {
        return nullptr;
    }
    return m_State->layers[layer];
}

void Anm_Init(const ALLOCATOR *const allocator)
{
    m_Allocator = allocator;
    m_State = Allocator_AllocZ(allocator, sizeof(M_STATE));
    for (int32_t i = 0; i < ANM_POOL_SIZE; i++) {
        Anm_InitVm(&m_State->pool[i]);
    }
}

void Anm_Shutdown(void)
{
    while (m_State->primary_head != nullptr) {
        M_RemoveVm(m_State->primary_head);
    }
    while (m_State->secondary_head != nullptr) {
        M_RemoveVm(m_State->secondary_head);
    }
    for (int32_t i = 0; i < ANM_FILE_COUNT; i++) {
        Anm_Free(i);
    }
    Allocator_Free(m_Allocator, m_State, sizeof(M_STATE));
    m_State = nullptr;
}
