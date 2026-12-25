/*
  Number parsing shared by the rules glue and the exposed rules globals.
*/

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "number.h"
#include "uint32float.h"

int8_t check_is_number(const char *str) {
  uint16_t pos = 0, nrdot = 0;
  size_t len = strlen(str);

  if (len == 0) {
    return -1; // Empty string is not a number.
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
        return -1; // More than one dot.
      }
    } else if (!isdigit((unsigned char)current)) {
      return -1; // Non-digit, non-dot character.
    }
  }

  // Valid number if all checks pass.
  return 0;
}

uint8_t parse_number(const char *str, int *i, float *f) {
  // optional '-', then digits with at most one '.', at least one digit, then
  // an optional exponent
  const char *p = str;
  uint8_t digits = 0, dots = 0;
  if (p == NULL) {
    return 0;
  }
  if (*p == '-') {
    p++;
  }
  for (; *p != '\0'; p++) {
    if (isdigit((unsigned char)*p)) {
      digits++;
    } else if (*p == '.' && dots == 0) {
      dots++;
    } else {
      break;
    }
  }
  if (digits == 0) {
    return 0;
  }
  if (*p == 'e' || *p == 'E') {
    // as %g publishes a float: e, an optional sign, at least one digit
    p++;
    if (*p == '-' || *p == '+') {
      p++;
    }
    if (!isdigit((unsigned char)*p)) {
      return 0;
    }
    while (isdigit((unsigned char)*p)) {
      p++;
    }
  }
  if (*p != '\0') {
    return 0;
  }
  double d = atof(str), whole = 0;
  if (modf(d, &whole) == 0) {
    if (d < RULES_INT_MIN || d > RULES_INT_MAX) {
      return 0; // the rules would see another number
    }
    *i = (int)d;
    return VINTEGER;
  }
  *f = float32to27((float)d);
  return VFLOAT;
}
