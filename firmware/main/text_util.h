#pragma once

#include <stdbool.h>
#include <stddef.h>

// Parse a boolean from a short, human-written string. Accepts (case-insensitive,
// ignoring surrounding whitespace): true/false, 1/0, on/off.
bool text_parse_bool(const char *s, size_t len, bool *out);
