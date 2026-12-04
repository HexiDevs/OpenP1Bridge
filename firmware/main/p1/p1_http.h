#pragma once

#include "cJSON.h"

// Minimal HTTP GET helper shared by the HTTP-based P1 source plugins.
//
// Performs a blocking GET on `url` and parses the response body as JSON.
// `bearer_token` may be NULL/empty for unauthenticated endpoints. Returns a
// freshly allocated cJSON value (caller owns) or NULL on any error (transport,
// non-200 status, or invalid JSON).
cJSON *p1_http_get_json(const char *url, const char *bearer_token);

// Like p1_http_get_json, but `auth_header` is sent verbatim as the
// Authorization header (callers include any scheme prefix themselves). Pass
// NULL/empty for no auth. Used by sources whose API does not use "Bearer".
cJSON *p1_http_get_json_auth(const char *url, const char *auth_header);

// Minimal HTTP POST helper. Sends `body` (may be NULL) with Content-Type
// application/json and parses the response body as JSON. `auth_header`, when
// non-empty, is sent verbatim as the Authorization header (callers decide
// whether to include a "Bearer " prefix). Returns a freshly allocated cJSON
// value (caller owns) or NULL on any error.
cJSON *p1_http_post_json(const char *url, const char *body,
                         const char *auth_header);
