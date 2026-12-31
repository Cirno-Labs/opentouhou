#pragma once

#include "th11/enemy/pool.h"

// Runs the enemy opcodes that the script VM leaves to its host. The opcodes
// of bullets, lasers and other modules that the host does not reach yet are
// fatal; unknown opcodes are skipped.

// Runs an enemy's opcodes and serves its variables (ecl/vars.h). Each enemy
// copies it and sets context to itself.
extern const ECL_HOST g_EclEnemyHost;
