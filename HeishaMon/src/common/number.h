/*
  Number parsing shared by the rules glue and the exposed rules globals.
*/

#ifndef _NUMBER_H_
#define _NUMBER_H_

#include <stdint.h>

#include "../rules/rules.h"

// 0 when str is a plain decimal number (optional '-', digits, at most one '.'),
// else -1; a lone '-' passes. Only for the @topic lookups in rules.cpp, which
// convert the value themselves: remove it once they use parse_number.
int8_t check_is_number(const char *str);

// the rules engine holds an integer in 24 bits
#define RULES_INT_MIN (-8388608)
#define RULES_INT_MAX 8388607

// a decimal number, optionally with an exponent (2.5e-3), as a rules value:
// VINTEGER in *i when it is whole, else VFLOAT in *f, rounded to the rules' 18
// bits of mantissa; 0 when str is no number (also "", "-" and "-.") or a whole
// number outside RULES_INT_MIN..RULES_INT_MAX
uint8_t parse_number(const char *str, int *i, float *f);

#endif
