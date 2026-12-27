/*
  Copyright (C) CurlyMo

  This Source Code Form is subject to the terms of the Mozilla Public
  License, v. 2.0. If a copy of the MPL was not distributed with this
  file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef __UINT322FLOAT_H_
#define __UINT322FLOAT_H_

#include <stdint.h>

void uint322float(uint32_t in, float *out);
void float2uint32(float in, uint32_t *out);
// a float as the rules hold it (27 bits: 18 bits of mantissa)
float float32to27(float f);

#endif