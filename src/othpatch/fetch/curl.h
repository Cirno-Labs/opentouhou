#pragma once

#include "thcrap/patch/fetch.h"

#include "core/base/result.h"
#include "core/base/types.h"

// Fetches the contents of http:// and https:// URLs into memory, several
// at a time, for thcrap/patch and for the release checks, through curl.

// Sets how many transfers run at the same time.
#define FETCH_MAX_TRANSFERS 8

// Sets the largest contents that a fetch accepts.
#define FETCH_MAX_SIZE ((size_t)64 * 1024 * 1024)

// Prepares curl and finds the CA certificates: those that $SSL_CERT_FILE
// names, or else the system's, against which HTTPS checks the server.
// Fetch_Shutdown releases both.
RESULT Fetch_Init(void);
void Fetch_Shutdown(void);

// Fetches every URL of fetches, at most FETCH_MAX_TRANSFERS at a time, as
// a PATCH_FETCH_FN. A transfer follows redirects to http and https only,
// and fails when it cannot connect within 30 seconds, receives less than
// one byte per second for 60 seconds, ends with an HTTP status of 400 or
// more, or grows past FETCH_MAX_SIZE.
void Fetch_Run(
    PATCH_FETCH *fetches, int32_t count, const PATCH_FETCH_PROGRESS *progress);
