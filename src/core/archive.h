#pragma once

// Reads archives through one interface: core/archive/formats/zip.h,
// stg/archive/pbg3.h and each other format provide an ARCHIVE_FORMAT, and every
// archive behaves the same whatever its format.

#include "core/archive/format.h"
#include "core/archive/formats/hdi.h"
#include "core/archive/formats/zip.h"
#include "core/archive/read.h"
