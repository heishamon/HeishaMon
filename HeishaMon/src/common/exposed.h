/*
  Exposed rules globals (!name): the pure parts, compiled on the host by tests/exposed.
*/

#ifndef _EXPOSED_H_
#define _EXPOSED_H_

#include <stddef.h>
#include <stdint.h>

#include "../rules/rules.h"

// 0 when str is a plain decimal number (optional '-', digits, at most one '.'), else -1
int8_t check_is_number(const char *str);

// an MQTT payload as a rules value: VINTEGER (integral and within int), VFLOAT, VNULL for an empty
// payload, or 0 when it is no number
uint8_t exposed_parse(const char *str, int *i, float *f);

// 1 when the new value differs from the old one in type or value; old type 0 (a new entry) is a change
uint8_t exposed_changed(uint8_t oldtype, int oldi, float oldf, const char *olds,
                        uint8_t newtype, int newi, float newf, const char *news);

// the value as MQTT payload text in buf and its length; NULL, empty text and NaN/inf give an empty
// payload (length 0), which clears the retained message; -1 when it does not fit
int exposed_format(uint8_t type, int i, float f, const char *s, char *buf, size_t size);

// bytes a QoS 0 MQTT publish of this topic and payload length puts on the wire
size_t mqtt_publish_size(size_t topiclen, size_t payloadlen);

#endif
