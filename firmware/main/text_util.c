#include "text_util.h"

#include <ctype.h>
#include <string.h>

bool text_parse_bool(const char *s, size_t len, bool *out) {
  if (!s || !out || len == 0 || len >= 16) {
    return false;
  }
  char buf[16];
  size_t n = 0;
  for (size_t i = 0; i < len && n < sizeof(buf) - 1; i++) {
    char c = s[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      continue;
    }
    buf[n++] = (char)tolower((unsigned char)c);
  }
  buf[n] = '\0';

  if (strcmp(buf, "true") == 0 || strcmp(buf, "1") == 0 ||
      strcmp(buf, "on") == 0) {
    *out = true;
    return true;
  }
  if (strcmp(buf, "false") == 0 || strcmp(buf, "0") == 0 ||
      strcmp(buf, "off") == 0) {
    *out = false;
    return true;
  }
  return false;
}
