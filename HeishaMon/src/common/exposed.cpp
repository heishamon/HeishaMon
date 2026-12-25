/*
  Exposed rules globals (!name): the pure parts, compiled on the host by
  tests/exposed.
*/

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "exposed.h"
#include "number.h"

uint8_t exposed_parse(const char *str, int *i, float *f) {
  if (str == NULL) {
    return 0;
  }
  if (str[0] == '\0') {
    // an empty message: no value, as an empty retained payload means
    return VNULL;
  }
  return parse_number(str, i, f);
}

uint8_t exposed_changed(uint8_t oldtype, int oldi, float oldf, const char *olds,
                        uint8_t newtype, int newi, float newf,
                        const char *news) {
  if (oldtype != newtype) {
    return 1;
  }
  switch (newtype) {
  case VINTEGER:
    return oldi != newi;
  case VFLOAT:
    // bitwise: NaN stays NaN
    return memcmp(&oldf, &newf, sizeof(float)) != 0;
  case VCHAR:
    if (olds == NULL || news == NULL) {
      return olds != news;
    }
    return strcmp(olds, news) != 0;
  default:
    return 0;
  }
}

int exposed_format(uint8_t type, int i, float f, const char *s, char *buf,
                   size_t size) {
  int n = -1;
  if (size == 0) {
    return -1;
  }
  buf[0] = '\0';
  switch (type) {
  case VINTEGER:
    n = snprintf(buf, size, "%d", i);
    break;
  case VFLOAT:
    // NaN and inf are no value
    n = isfinite(f) ? snprintf(buf, size, "%g", (double)f) : 0;
    break;
  case VCHAR:
    n = s != NULL ? snprintf(buf, size, "%s", s) : 0;
    break;
  case VNULL:
    n = 0;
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
