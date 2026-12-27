#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Fetches file:// URLs from the disk, so that the tests of othpatch need
// no server.

// Reads the file that a file:// URL names, or a listing of the folder as
// HTML for a URL that ends with '/'. The host must be empty or "localhost",
// percent escapes are decoded, and a query or fragment after '?' or '#' is
// ignored. Mem_Free releases *data. On failure, *data is
// nullptr and *size is 0.
RESULT FetchFile_Read(const char *url, uint8_t **data, size_t *size);
