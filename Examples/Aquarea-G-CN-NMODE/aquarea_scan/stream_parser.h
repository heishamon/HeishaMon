// Parser for the Aquarea CN-NMODE text stream (9600 8E1, ANSI terminal).
// No Arduino dependencies, so it can be tested on a PC.
//
// A frame starts with ESC[0;0H and consists of tables. Each table is a name line followed
// by a value line, with the hex values printed under the names:
//
//   R_MODE MODE WATER_TMP_AD ...
//     13    01     25FE   5D   ...
//
// Each value token is assigned to the name whose centre column is closest to the token's centre.
// A name can get several values (e.g. WATER_TMP_AD = "25FE 5D", ER_CODE = "00 00").
// The frame ends with two raw hex rows without names (16 words, 16 bytes).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

#define SP_MAX_FIELDS 64
#define SP_MAX_VALS 4
#define SP_MAX_TOKENS 24
#define SP_TEXT_MAX 2048

struct SpField {
  char name[20];
  uint8_t n;                 // number of values
  uint16_t v[SP_MAX_VALS];
  uint8_t digits[SP_MAX_VALS]; // number of hex digits (2 = byte, 4 = word)
};

struct SpFrame {
  SpField f[SP_MAX_FIELDS];
  uint8_t nf;
  uint16_t rawA[16];
  uint8_t rawB[16];
  uint8_t nA, nB;
};

struct SpToken { uint8_t start, len; };

static inline bool sp_isHexChar(char c) {
  return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

// Strip ESC sequences and CR, NUL -> space. Returns the length of the clean text.
static inline size_t sp_clean(const uint8_t *in, size_t n, char *out, size_t outMax) {
  size_t o = 0;
  for (size_t i = 0; i < n && o + 1 < outMax; i++) {
    uint8_t c = in[i];
    if (c == 0x1B) {                       // ESC [ ... <final byte>
      i++;
      if (i < n && in[i] == '[') {
        i++;
        while (i < n && !(in[i] >= 0x40 && in[i] <= 0x7E)) i++;
      }
      continue;
    }
    if (c == '\r') continue;
    if (c == 0) c = ' ';
    out[o++] = (char)c;
  }
  out[o] = 0;
  return o;
}

static inline uint8_t sp_tokenize(const char *line, size_t len, SpToken *t) {
  uint8_t nt = 0;
  size_t i = 0;
  while (i < len && nt < SP_MAX_TOKENS) {
    while (i < len && line[i] == ' ') i++;
    if (i >= len) break;
    size_t s = i;
    while (i < len && line[i] != ' ') i++;
    if (s > 255 || i - s > 255) break;
    t[nt].start = (uint8_t)s;
    t[nt].len = (uint8_t)(i - s);
    nt++;
  }
  return nt;
}

static inline bool sp_isNameLine(const char *line, const SpToken *t, uint8_t nt) {
  for (uint8_t k = 0; k < nt; k++)
    for (uint8_t j = 0; j < t[k].len; j++)
      if (!sp_isHexChar(line[t[k].start + j])) return true;
  return false;
}

static inline uint16_t sp_hex(const char *s, uint8_t len) {
  uint16_t v = 0;
  for (uint8_t i = 0; i < len; i++) {
    char c = s[i];
    v = (v << 4) | (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
  }
  return v;
}

// Parse one frame (the bytes between two ESC[0;0H). Returns true if it is complete
// (starts with R_MODE, has TPOWER and both raw rows with 16 values).
static inline bool sp_parse(const uint8_t *in, size_t n, SpFrame *out) {
  static char text[SP_TEXT_MAX];
  size_t len = sp_clean(in, n, text, sizeof text);
  memset(out, 0, sizeof *out);

  SpToken names[SP_MAX_TOKENS];
  uint8_t nNames = 0;
  int firstFieldOfPending = 0;
  bool havePending = false;
  int rawRows = 0;

  size_t pos = 0;
  while (pos <= len) {
    size_t e = pos;
    while (e < len && text[e] != '\n') e++;
    const char *line = text + pos;
    size_t ll = e - pos;
    pos = e + 1;

    SpToken t[SP_MAX_TOKENS];
    uint8_t nt = sp_tokenize(line, ll, t);
    if (!nt) { if (e >= len) break; continue; }

    if (sp_isNameLine(line, t, nt)) {
      memcpy(names, t, sizeof(SpToken) * nt);
      nNames = nt;
      havePending = true;
      firstFieldOfPending = out->nf;
      for (uint8_t k = 0; k < nt && out->nf < SP_MAX_FIELDS; k++) {
        SpField *f = &out->f[out->nf++];
        size_t l = t[k].len < sizeof f->name - 1 ? t[k].len : sizeof f->name - 1;
        memcpy(f->name, line + t[k].start, l);
        f->name[l] = 0;
      }
    } else if (havePending) {
      for (uint8_t k = 0; k < nt; k++) {
        int c2 = 2 * t[k].start + t[k].len - 1;     // 2 x centre
        int best = -1, bestD = 1 << 30;
        for (uint8_t m = 0; m < nNames; m++) {
          int d = c2 - (2 * names[m].start + names[m].len - 1);
          if (d < 0) d = -d;
          if (d < bestD) { bestD = d; best = m; }
        }
        int fi = firstFieldOfPending + best;
        if (best >= 0 && fi < out->nf) {
          SpField *f = &out->f[fi];
          if (f->n < SP_MAX_VALS) {
            f->v[f->n] = sp_hex(line + t[k].start, t[k].len);
            f->digits[f->n] = t[k].len;
            f->n++;
          }
        }
      }
      havePending = false;
    } else {
      // raw row without names
      if (rawRows == 0) {
        for (uint8_t k = 0; k < nt && out->nA < 16; k++) out->rawA[out->nA++] = sp_hex(line + t[k].start, t[k].len);
      } else if (rawRows == 1) {
        for (uint8_t k = 0; k < nt && out->nB < 16; k++) out->rawB[out->nB++] = (uint8_t)sp_hex(line + t[k].start, t[k].len);
      }
      rawRows++;
    }
    if (e >= len) break;
  }

  if (out->nf == 0 || strcmp(out->f[0].name, "R_MODE") != 0) return false;
  bool hasT = false;
  for (uint8_t i = 0; i < out->nf; i++) if (!strcmp(out->f[i].name, "TPOWER") && out->f[i].n) hasT = true;
  return hasT && out->nA == 16 && out->nB == 16;
}

// Collects bytes and calls the parser when a new frame begins (ESC[0;0H).
struct SpAssembler {
  uint8_t buf[SP_TEXT_MAX];
  size_t n;
  uint32_t bytes, framesOk, framesBad;
  bool haveFrame;
  SpFrame frame;       // latest complete frame

  void reset() { n = 0; }

  // returns true when a new complete frame has been parsed
  bool feed(uint8_t b) {
    bytes++;
    if (n >= sizeof buf) { n = 0; framesBad++; }
    buf[n++] = b;
    static const uint8_t M[] = {0x1B, '[', '0', ';', '0', 'H'};
    if (n >= sizeof M && b == 'H' && memcmp(buf + n - sizeof M, M, sizeof M) == 0) {
      size_t len = n - sizeof M;
      n = 0;
      static SpFrame tmp;
      if (len > 0 && sp_parse(buf, len, &tmp)) {
        memcpy(&frame, &tmp, sizeof tmp);
        haveFrame = true;
        framesOk++;
        return true;
      }
      if (len > 0) framesBad++;
    }
    return false;
  }
};
