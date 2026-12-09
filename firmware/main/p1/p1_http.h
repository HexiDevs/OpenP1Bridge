#pragma once

#include <stdbool.h>

#include "cJSON.h"

// Minimal HTTP GET helper shared by the HTTP-based P1 source plugins.
//
// Performs a blocking GET on `url` and parses the response body as JSON.
// `bearer_token` may be NULL/empty for unauthenticated endpoints. Returns a
// freshly allocated cJSON value (caller owns) or NULL on any error (transport,
// non-200 status, or invalid JSON).
cJSON *p1_http_get_json(const char *url, const char *bearer_token);

// Streaming GET callback. Invoked for each chunk of the response body with the
// bytes read so far (`data` is borrowed and only valid during the call). Return
// false to stop reading early; the connection is still cleaned up.
typedef bool (*p1_http_chunk_fn)(const char *data, int len, void *user);

// Streaming GET. Like p1_http_get_json but hands the body to `on_chunk` instead
// of buffering/parsing it, so callers can scan a large response (e.g. Home
// Assistant's /api/states) without allocating it all at once. Resolves ".local"
// hosts via mDNS. Returns true when the request completed with HTTP 200.
bool p1_http_get_stream(const char *url, const char *bearer_token,
                        p1_http_chunk_fn on_chunk, void *user);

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
