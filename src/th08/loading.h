#pragma once

// Shows the loading screen's sprites, scripts 0 to 2 of nowloading.anm,
// as the original does while a scene loads. Interrupt 1 fades them out.

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Loads nowloading.anm and adds the draw element at priority 2.
RESULT Loading_Register(void);

// Starts the sprites at pos, unless they show already.
void Loading_Start(VEC3 pos);

// Sends the sprites interrupt 1 on their next step, if they show.
void Loading_Stop(void);

// Steps the sprites once, as the original does at the start of each calc,
// after the calc that a load left waiting.
void Loading_Step(void);

// Steps the sprites as the calcs that the original's load of a scene
// takes, calcs of them counting the one that switched the scene, and
// then as the calc that sees the scene loaded, which takes a stop that
// came during the load. The first of the calcs stepped the sprites before
// the switch started them, in its Loading_Step. While the sprites show,
// that last calc waits for a Loading_Stop later in this calc, as the
// title's after its info screens, or for the next Loading_Step.
void Loading_RunLoadCalcs(int32_t calcs);

// Steps the sprites as the calc that sees a scene loaded, if a stop came
// in this calc: the original stops them as its load ends, before that
// calc steps them. For a switch that no counted load calcs precede.
void Loading_FinishLoad(void);

// Draws the sprites again, for a scene that has just copied a surface to
// the back buffer. The original batches the sprites' quads at priority 2
// and sends the batch only at the next element's first change of state,
// after such a copy, so the copy goes under them.
void Loading_DrawOverCopy(void);
