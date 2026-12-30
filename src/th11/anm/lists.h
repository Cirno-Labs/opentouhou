#pragma once

#include "th11/anm/vm.h"

#include "core/base/memory.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns the animation VM pool, update lists and drawing layers.
// Tracks parent-child links and propagates moves, interrupts and removal.

#define ANM_POOL_SIZE 0x1000
// The primary list draws in ANM_LAYER_COUNT layers; the secondary list draws
// in two more, ANM_LAYER_SECONDARY and ANM_LAYER_SECONDARY_FRONT.
#define ANM_LAYER_COUNT 29
#define ANM_LAYER_SECONDARY ANM_LAYER_COUNT
#define ANM_LAYER_SECONDARY_FRONT (ANM_LAYER_COUNT + 1)

// Picks a list and an end of it for Anm_Spawn.
typedef enum {
    ANM_SPAWN_PRIMARY_BACK,
    ANM_SPAWN_PRIMARY_FRONT,
    ANM_SPAWN_SECONDARY_BACK,
    ANM_SPAWN_SECONDARY_FRONT,
} ANM_SPAWN;

// Sets up the VM pool, allocated from allocator.
void Anm_Init(const ALLOCATOR *allocator);

// Releases every VM, file and texture.
void Anm_Shutdown(void);

// Takes a VM from the pool, starts script of the file in slot on it at the
// origin, drawn in layer, and puts it on the list that spawn names. The VM
// draws from the effect generator. Returns its id.
ANM_ID Anm_Spawn(ANM_SPAWN spawn, int32_t slot, int32_t script, int32_t layer);

// Like Anm_Spawn, with the VM at pos as its script starts, and drawing from
// the game's generator, as the original's positioned spawns do.
ANM_ID Anm_SpawnAt(
    ANM_SPAWN spawn, int32_t slot, int32_t script, int32_t layer, VEC3 pos);

// Like Anm_Spawn with vm's file and layer, and makes the new VM a child of
// vm that starts at its position and pos_offset.
ANM_ID Anm_SpawnChild(ANM_VM *vm, ANM_SPAWN spawn, int32_t script);

// Inserts child after vm in its related list, keeping both positions.
void Anm_LinkChild(ANM_VM *vm, ANM_VM *child);

// Returns the VM of a list that id names, or nullptr for none.
ANM_VM *Anm_Find(ANM_ID id);

// Moves vm to pos by its pos_offset, and its children too unless it is a
// child itself, as the original's moves from outside a script do.
void Anm_PlaceAt(ANM_VM *vm, VEC3 pos);

// Marks the VM that *id names for removal, with its children unless it is
// a child itself, and sets *id to 0.
void Anm_Remove(ANM_ID *id);

// Sends interrupt to the VM that id names, and to its children unless it
// is a child itself. Does nothing when id names no VM.
void Anm_Interrupt(ANM_ID id, int16_t interrupt);

// Like Anm_Interrupt, and steps each VM it sends interrupt to at once, so
// that the interrupt shows this frame.
void Anm_InterruptNow(ANM_ID id, int16_t interrupt);

// Marks every VM of both lists that runs a script of the file in slot for
// removal.
void Anm_RemoveFile(int32_t slot);

// Steps every VM of the primary list, removes those marked for removal or
// whose script ended, and lists the others in their layers.
void Anm_UpdatePrimary(void);

// The same for the secondary list, which lists its VMs in
// ANM_LAYER_SECONDARY or ANM_LAYER_SECONDARY_FRONT.
void Anm_UpdateSecondary(void);

// Returns the first VM of layer as the last update listed it, or nullptr.
ANM_VM *Anm_GetLayer(int32_t layer);
