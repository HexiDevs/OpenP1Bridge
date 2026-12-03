#pragma once

#include "cJSON.h"

// Minimal HTTP GET helper shared by the HTTP-based P1 source plugins.
//
// Performs a blocking GET on `url` and parses the response body as JSON.
// `bearer_token` may be NULL/empty for unauthenticated endpoints. Returns a
// freshly allocated cJSON value (caller owns) or NULL on any error (transport,
// non-200 status, or invalid JSON).
cJSON *p1_http_get_json(const char *url, const char *bearer_token);
