// Host tests for the exposed (!) rules globals helpers: parsing MQTT payloads,
// change detection, payload formatting and the MQTT packet size used for the
// send buffer check.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../../HeishaMon/src/common/exposed.h"
#include "../../HeishaMon/src/common/number.h"

static int failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static void test_check_is_number() {
  CHECK(check_is_number("0") == 0);
  CHECK(check_is_number("-12") == 0);
  CHECK(check_is_number("21.5") == 0);
  CHECK(check_is_number("") == -1);
  // as in 4.4.1: a lone minus passes, exposed_parse refuses it
  CHECK(check_is_number("-") == 0);
  CHECK(check_is_number("1.2.3") == -1);
  CHECK(check_is_number("1e3") == -1);
  CHECK(check_is_number(" 1") == -1);
  CHECK(check_is_number("abc") == -1);
}

static void test_parse_number() {
  int i = 0;
  float f = 0;
  CHECK(parse_number("42", &i, &f) == VINTEGER && i == 42);
  CHECK(parse_number("-3", &i, &f) == VINTEGER && i == -3);
  CHECK(parse_number("2.0", &i, &f) == VINTEGER && i == 2);
  CHECK(parse_number("-0.5", &i, &f) == VFLOAT && f == -0.5f);
  // a whole number beyond the rules' 24-bit integers is refused, not rounded
  CHECK(parse_number("3000000000", &i, &f) == 0);
  // no number; what empty means is up to the caller
  CHECK(parse_number("", &i, &f) == 0);
  CHECK(parse_number("-", &i, &f) == 0);
  CHECK(parse_number("-.", &i, &f) == 0);
  CHECK(parse_number("on", &i, &f) == 0);
  CHECK(parse_number(NULL, &i, &f) == 0);
  CHECK(parse_number("1.2.3", &i, &f) == 0);
  // an exponent, as %g publishes it: e or E, an optional sign, digits
  CHECK(parse_number("1e3", &i, &f) == VINTEGER && i == 1000);
  CHECK(parse_number("2e+06", &i, &f) == VINTEGER && i == 2000000);
  CHECK(parse_number("-2E3", &i, &f) == VINTEGER && i == -2000);
  CHECK(parse_number("2.5e-1", &i, &f) == VFLOAT && f == 0.25f);
  CHECK(parse_number("8.388607e6", &i, &f) == VINTEGER && i == 8388607);
  CHECK(parse_number("1.e2", &i, &f) == VINTEGER && i == 100);
  // the range is that of the value, also with an exponent
  CHECK(parse_number("9e+06", &i, &f) == 0);
  CHECK(parse_number("1e99999", &i, &f) == 0);
  CHECK(parse_number("9e", &i, &f) == 0);
  CHECK(parse_number("9e+", &i, &f) == 0);
  CHECK(parse_number("e6", &i, &f) == 0);
  CHECK(parse_number(".e2", &i, &f) == 0);
  CHECK(parse_number("1e3.5", &i, &f) == 0);
  CHECK(parse_number("1e3e4", &i, &f) == 0);
  CHECK(parse_number("1e 3", &i, &f) == 0);
  CHECK(parse_number(" 1", &i, &f) == 0);
  CHECK(parse_number("1-", &i, &f) == 0);
  CHECK(parse_number("--1", &i, &f) == 0);
  CHECK(parse_number(".5", &i, &f) == VFLOAT && f == 0.5f);
  CHECK(parse_number("-.5", &i, &f) == VFLOAT && f == -0.5f);
  CHECK(parse_number("5.", &i, &f) == VINTEGER && i == 5);
  CHECK(parse_number("-0", &i, &f) == VINTEGER && i == 0);
  CHECK(parse_number("8388607", &i, &f) == VINTEGER && i == 8388607);
  CHECK(parse_number("-8388608", &i, &f) == VINTEGER && i == -8388608);
  CHECK(parse_number("8388607.0", &i, &f) == VINTEGER && i == 8388607);
  CHECK(parse_number("8388608", &i, &f) == 0);
  CHECK(parse_number("-8388609", &i, &f) == 0);
  CHECK(parse_number("8388608.0", &i, &f) == 0);
  CHECK(parse_number("2147483648", &i, &f) == 0);
  // a fraction stays a float
  CHECK(parse_number("8388607.5", &i, &f) == VFLOAT);
  // a float as the rules hold it: 18 bits of mantissa, rounded to nearest
  CHECK(parse_number("8.19999", &i, &f) == VFLOAT && f == 268697.0f / 32768);
  CHECK(parse_number("-8.19999", &i, &f) == VFLOAT && f == -268697.0f / 32768);
  CHECK(parse_number("27.25", &i, &f) == VFLOAT && f == 27.25f);
}

static void test_parse() {
  int i = 0;
  float f = 0;
  CHECK(exposed_parse("42", &i, &f) == VINTEGER && i == 42);
  CHECK(exposed_parse("-3", &i, &f) == VINTEGER && i == -3);
  // integral, as rules read "2.0"
  CHECK(exposed_parse("2.0", &i, &f) == VINTEGER && i == 2);
  CHECK(exposed_parse("-0.5", &i, &f) == VFLOAT && f == -0.5f);
  CHECK(exposed_parse("27.25", &i, &f) == VFLOAT && f == 27.25f);
  // a whole number beyond the rules' 24-bit integers is refused
  CHECK(exposed_parse("8388608", &i, &f) == 0);
  // an empty message sets NULL
  CHECK(exposed_parse("", &i, &f) == VNULL);
  CHECK(exposed_parse("-", &i, &f) == 0);
  CHECK(exposed_parse("on", &i, &f) == 0);
  CHECK(exposed_parse("1,5", &i, &f) == 0);
  CHECK(exposed_parse(NULL, &i, &f) == 0);
}

static void test_changed() {
  // same type and value: unchanged
  CHECK(exposed_changed(VINTEGER, 3, 0, NULL, VINTEGER, 3, 0, NULL) == 0);
  CHECK(exposed_changed(VFLOAT, 0, 1.5f, NULL, VFLOAT, 0, 1.5f, NULL) == 0);
  CHECK(exposed_changed(VCHAR, 0, 0, "on", VCHAR, 0, 0, "on") == 0);
  CHECK(exposed_changed(VNULL, 0, 0, NULL, VNULL, 0, 0, NULL) == 0);
  CHECK(exposed_changed(VFLOAT, 0, NAN, NULL, VFLOAT, 0, NAN, NULL) == 0);
  // different value
  CHECK(exposed_changed(VINTEGER, 3, 0, NULL, VINTEGER, 4, 0, NULL) == 1);
  CHECK(exposed_changed(VFLOAT, 0, 1.5f, NULL, VFLOAT, 0, 1.25f, NULL) == 1);
  CHECK(exposed_changed(VCHAR, 0, 0, "on", VCHAR, 0, 0, "off") == 1);
  // different type, even when the number is the same
  CHECK(exposed_changed(VINTEGER, 2, 0, NULL, VFLOAT, 0, 2.0f, NULL) == 1);
  CHECK(exposed_changed(VNULL, 0, 0, NULL, VINTEGER, 0, 0, NULL) == 1);
  // a new entry has no type yet (0): always changed
  CHECK(exposed_changed(0, 0, 0, NULL, VINTEGER, 0, 0, NULL) == 1);
}

static void test_format() {
  char buf[32];
  CHECK(exposed_format(VINTEGER, -7, 0, NULL, buf, sizeof(buf)) == 2 &&
        strcmp(buf, "-7") == 0);
  CHECK(exposed_format(VFLOAT, 0, 27.25f, NULL, buf, sizeof(buf)) == 5 &&
        strcmp(buf, "27.25") == 0);
  CHECK(exposed_format(VFLOAT, 0, 0.1f, NULL, buf, sizeof(buf)) == 3 &&
        strcmp(buf, "0.1") == 0);
  CHECK(exposed_format(VCHAR, 0, 0, "heat", buf, sizeof(buf)) == 4 &&
        strcmp(buf, "heat") == 0);
  // NULL, empty text and NaN/inf publish an empty payload, which clears the
  // retained message
  CHECK(exposed_format(VNULL, 0, 0, NULL, buf, sizeof(buf)) == 0 &&
        buf[0] == '\0');
  CHECK(exposed_format(VCHAR, 0, 0, "", buf, sizeof(buf)) == 0 &&
        buf[0] == '\0');
  CHECK(exposed_format(VCHAR, 0, 0, NULL, buf, sizeof(buf)) == 0 &&
        buf[0] == '\0');
  CHECK(exposed_format(VFLOAT, 0, NAN, NULL, buf, sizeof(buf)) == 0 &&
        buf[0] == '\0');
  CHECK(exposed_format(VFLOAT, 0, -INFINITY, NULL, buf, sizeof(buf)) == 0 &&
        buf[0] == '\0');
  // a value that does not fit is not published truncated
  CHECK(exposed_format(VCHAR, 0, 0, "0123456789", buf, 8) == -1);
}

static void test_publish_size() {
  // QoS 0: 1 byte header, remaining length (1 byte below 128), 2 byte topic
  // length, topic, payload
  CHECK(mqtt_publish_size(10, 5) == 1 + 1 + 2 + 10 + 5);
  // remaining 125: still 1 byte
  CHECK(mqtt_publish_size(100, 23) == 1 + 1 + 2 + 100 + 23);
  // remaining 132: 2 bytes
  CHECK(mqtt_publish_size(100, 30) == 1 + 2 + 2 + 100 + 30);
}

int main() {
  test_check_is_number();
  test_parse_number();
  test_parse();
  test_changed();
  test_format();
  test_publish_size();
  if (failures > 0) {
    printf("%d FAILED\n", failures);
    return 1;
  }
  printf("PASS: exposed globals helpers\n");
  return 0;
}
