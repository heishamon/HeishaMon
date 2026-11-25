/*
  Exposed rules globals (!name): the pure parts, compiled on the host by tests/exposed.
*/

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exposed.h"

int8_t check_is_number(const char *str) {
  uint16_t pos = 0, nrdot = 0;
  size_t len = strlen(str);

  if (len == 0) {
    return -1;  // Empty string is not a number.
  }

  // Check the first character (optional '-' or a digit).
  if (str[0] != '-' && !isdigit((unsigned char)str[0])) {
    return -1;
  }

  // Traverse the rest of the string.
  for (pos = 1; pos < len; pos++) {
    char current = str[pos];

    if (current == '.') {
      nrdot++;
      if (nrdot > 1) {
        return -1;  // More than one dot.
      }
    } else if (!isdigit((unsigned char)current)) {
      return -1;  // Non-digit, non-dot character.
    }
  }

  // Valid number if all checks pass.
  return 0;
}

uint8_t exposed_parse(const char *str, int *i, float *f) {
  if (str == NULL || check_is_number(str) != 0) {
    return 0;
  }
  const char *p = str;
  while (*p != '\0' && !isdigit((unsigned char)*p)) {
    p++;
  }
  if (*p == '\0') {
    return 0;  // no digit at all ("-", "-.")
  }
  double d = atof(str), whole = 0;
  if (modf(d, &whole) == 0 && d >= INT_MIN && d <= INT_MAX) {
    *i = (int)d;
    return VINTEGER;
  }
  *f = (float)d;
  return VFLOAT;
}

uint8_t exposed_changed(uint8_t oldtype, int oldi, float oldf, const char *olds,
                        uint8_t newtype, int newi, float newf, const char *news) {
  if (oldtype != newtype) {
    return 1;
  }
  switch (newtype) {
    case VINTEGER:
      return oldi != newi;
    case VFLOAT:
      return memcmp(&oldf, &newf, sizeof(float)) != 0;  // bitwise: NaN stays NaN
    case VCHAR:
      if (olds == NULL || news == NULL) {
        return olds != news;
      }
      return strcmp(olds, news) != 0;
    default:
      return 0;
  }
}

int exposed_format(uint8_t type, int i, float f, const char *s, char *buf, size_t size) {
  int n = -1;
  switch (type) {
    case VINTEGER:
      n = snprintf(buf, size, "%d", i);
      break;
    case VFLOAT:
      n = snprintf(buf, size, "%g", (double)f);
      break;
    case VCHAR:
      if (s != NULL) {
        n = snprintf(buf, size, "%s", s);
      }
      break;
    default:
      break;
  }
  if (n < 0 || (size_t)n >= size) {
    return -1;
  }
  return n;
}

size_t mqtt_publish_size(size_t topiclen, size_t payloadlen) {
  size_t remaining = 2 + topiclen + payloadlen;
  size_t lenbytes = 1;
  for (size_t r = remaining; r >= 128; r /= 128) {
    lenbytes++;
  }
  return 1 + lenbytes + remaining;
}
