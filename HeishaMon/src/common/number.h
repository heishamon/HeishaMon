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

// a plain decimal number as a rules value: VINTEGER in *i when it is whole and
// fits an int, else VFLOAT in *f; 0 when str is no number (also "", "-" and
// "-.")
uint8_t parse_number(const char *str, int *i, float *f);

#endif
