#pragma once

#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stddef.h>
#include <stdint.h>

// Runs the extra attacks that one side sends to the other, from a combo or
// from the script of an enemy. Most fly across the screen, then land and
// act on the target's play area. The characters own the types.

#define EX_ATTACK_COUNT 0x100
#define EX_ATTACK_TYPE_COUNT 27
// The etama.anm script of an attack while it flies across.
#define EX_ATTACK_FLIGHT_SCRIPT (EFFECT_FIRST_SCRIPT + 0x25)
// The rim points of an EX_ATTACK_DISC.
#define EX_ATTACK_DISC_POINTS 0x20

typedef struct EX_ATTACK EX_ATTACK;

// What an enemy's send passes beyond pos: types 11 and 12 head at
// heading; type 22 lands at landing, in the target's play area, then falls
// at heading. The other types take neither.
typedef struct {
    VEC3 landing;
    float heading;
} EX_ATTACK_AIM;

// What a type does: init starts the attack and returns whether it runs;
// update runs each frame and returns false once the attack ends; draw, or
// nullptr, draws on top of the attack's sprites.
typedef struct EX_ATTACK_TYPE {
    bool (*init)(EX_ATTACK *attack);
    bool (*update)(EX_ATTACK *attack);
    void (*draw)(EX_ATTACK *attack, const ANM_DRAW *draw);
} EX_ATTACK_TYPE;

struct EX_ATTACK {
    const EX_ATTACK_TYPE *type;
    bool active;
    SIDE_ID side; // that sent it
    SIDE_ID target_side;
    // The view that it is drawn in and that pos is in: a play area, or
    // SIDE_SHARED for the screen.
    SIDE_ID layer;
    VEC3 pos;
    // The play area that the starting pos is in: the sender's for a
    // combo, the target's for an enemy, SIDE_SHARED for the screen.
    SIDE_ID origin;
    EX_ATTACK_AIM aim; // an enemy's send's
    EX_ATTACK *parent; // the attack that sent it, for the types that follow
    float angle; // the sprites that turn by themselves turn to it
    TIMER timer;
    // The sprites, stepped and drawn at pos and their offsets, and the
    // type's own data; ExAttack_Alloc allocates both.
    ANM_VM *vms;
    int32_t vm_count;
    void *data;
};

// The curve that an attack flies across the screen on, from start to end
// with two tangents, in screen pixels, and where it lands in the target's
// play area.
typedef struct {
    VEC3 start;
    VEC3 end;
    VEC3 start_tangent;
    VEC3 end_tangent;
    VEC3 landing;
} EX_ATTACK_FLIGHT;

// A textured disc of rim points about a center, which types 19 and 21
// draw where they land: the rim points sit at their radii about the
// center, and the radii grow each frame by their speeds.
typedef struct {
    VEC3 center;
    VEC3 points[EX_ATTACK_DISC_POINTS];
    float radii[EX_ATTACK_DISC_POINTS];
    float radius_speeds[EX_ATTACK_DISC_POINTS];
    VEC2 uvs[EX_ATTACK_DISC_POINTS + 1]; // the center's, then the rim's
} EX_ATTACK_DISC;

// One state for both sides, where the other pools keep one per side: an
// attack starts on its sender's side and lands on its target's, and a
// side's limit counts the attacks it sent wherever they are.
typedef struct {
    int32_t counts[SIDE_SHARED]; // of each side, at the last update
    int32_t limits[SIDE_SHARED];
    EX_ATTACK attacks[EX_ATTACK_COUNT];
    // The attacks of each layer that the last update kept, in slot order;
    // only drawing reads them.
    EX_ATTACK *drawn[SIDE_COUNT][EX_ATTACK_COUNT];
    int32_t drawn_counts[SIDE_COUNT];
} EX_ATTACK_STATE;

extern const EX_ATTACK_STATE *const g_ExAttacks;

// Adds the update element (priority 0xe) and the draw elements (0x10 for
// the play areas, 0x1d for the screen). Adding sets each side's limit by
// its character and the difficulty, and clears the attacks.
RESULT ExAttack_Register(void);

// Removes the three elements and frees the attacks.
void ExAttack_Remove(void);

// Ends every attack, for a new round.
void ExAttack_Reset(void);

// Sends an attack of type from pos in side's play area to the other side,
// as a combo does, with sound 45. Nothing starts while side runs its
// limit or no slot is free.
void ExAttack_Send(int32_t type, SIDE_ID side, VEC3 pos);

// Starts an attack of type at pos in side's play area, as sent by the
// other side, as the scripts of the enemies that the other side sent do.
void ExAttack_SendFromEnemy(
    int32_t type, SIDE_ID side, VEC3 pos, EX_ATTACK_AIM aim);

// Starts an attack of type from parent's side at pos on the screen, to
// follow parent.
void ExAttack_SendFollower(int32_t type, EX_ATTACK *parent, VEC3 pos);

// Gives attack vm_count zeroed sprites and data_size zeroed bytes of data,
// which it frees as it ends. Returns the data.
void *ExAttack_Alloc(EX_ATTACK *attack, int32_t vm_count, size_t data_size);

// Draws a heading below pi and returns it, with speed along it in
// *velocity.
float ExAttack_DrawVelocity(VEC3 *velocity, float speed);

// Draws flight's two tangents, each up to 192 long at any angle.
void ExAttack_DrawTangents(EX_ATTACK_FLIGHT *flight);

// Sets flight's start from attack's pos and its end from its landing on
// the target's play area.
void ExAttack_AimFlight(const EX_ATTACK *attack, EX_ATTACK_FLIGHT *flight);

// Moves attack along flight for frames frames. Past them, lands it at
// flight's landing on the target's play area with its timer at 0, and
// returns true.
bool ExAttack_Fly(
    EX_ATTACK *attack, const EX_ATTACK_FLIGHT *flight, float frames);

// Sends interrupt 1 to attack's sprites and restarts its timer, as most
// types do once their attack is struck or spent.
void ExAttack_Break(EX_ATTACK *attack);

// Sets disc's center, its rim's texture and its radii, about 80, with
// speeds that change little from one rim point to the next.
void ExAttack_InitDisc(EX_ATTACK_DISC *disc, VEC3 center);

// Grows the radii of disc by their speeds and moves the rim points.
void ExAttack_GrowDisc(EX_ATTACK_DISC *disc);

// Draws disc with the texture of vm, its center at vm's alpha and its rim
// clear.
void ExAttack_DrawDisc(
    const EX_ATTACK *attack, const EX_ATTACK_DISC *disc, const ANM_DRAW *draw);
