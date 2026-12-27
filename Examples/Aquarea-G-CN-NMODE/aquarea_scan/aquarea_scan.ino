// Aquarea serial scanner for the HeishaMon OT PCB (ESP-12 / ESP8266)
//
// Purpose: find out which serial setting (baud / parity) and which bytes a Panasonic
// Aquarea (e.g. WH-ADC0916G9E8) sends on CN-NMODE/CN-CNT, and decode the G-series text stream.
//
//  - Serial to the pump: UART0 swapped to GPIO13 (RX) / GPIO15 (TX), as HeishaMon does.
//  - GPIO5 = enable for the TX level shifter/MOSFET. LOW during passive listening (TX floats),
//    HIGH only while the query is being sent.
//  - Scan mode, for each combination of baud (2400..115200) and parity (E/N/O), 8 data bits, 1 stop bit:
//      1) passive listening for PASSIVE_MS
//      2) send HeishaMon's standard READ query (71 6C 01 10 00.. + checksum, 111 bytes)
//      3) listen for ACTIVE_MS
//    Everything is logged as hex to the web log.
//  - Stream mode (the default after boot): 9600 8E1, TX disabled, parser active. Nothing is sent.
//  - NO write commands are ever sent to the pump. Scan mode sends only the one read query (can be switched off).
//  - Wi-Fi: uses the Wi-Fi credentials saved by HeishaMon (stored in SDK flash). If that
//    fails, an AP "AquareaScan" is started (password: aquarea-scan).
//  - Web: http://aquarea-scan.local/ (or the IP). /update = upload new firmware (e.g. HeishaMon again).

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266mDNS.h>
#include <stdarg.h>
#include <EEPROM.h>
#include "stream_parser.h"

#define ENABLEPIN 5            // HIGH = TX level shifter to the pump enabled
#define HOSTNAME  "aquarea-scan"
#define FW_VERSION "aquarea-scan 1.7"
static const char FW_BUILD[] = __DATE__ " " __TIME__;

// ---------------- Settings ----------------
static const uint32_t PASSIVE_MS = 3000;   // passive listening per combination
static const uint32_t ACTIVE_MS  = 2500;   // listening after the query (2400 baud: 111 out + 203 in ~ 2.2 s)
static const uint8_t  MAX_LOG_LINES_PER_COMBO = 40;

static const uint32_t BAUDS[] = {9600, 19200, 4800, 2400, 38400, 57600, 115200};
struct ParDef { SerialConfig cfg; char c; };
static const ParDef PARS[] = {{SERIAL_8E1, 'E'}, {SERIAL_8N1, 'N'}, {SERIAL_8O1, 'O'}};
static const int NB = sizeof(BAUDS) / sizeof(BAUDS[0]);
static const int NP = sizeof(PARS) / sizeof(PARS[0]);
static const int NCOMBO = NB * NP;

// ---------------- Log (ring buffer) ----------------
#define LOG_SIZE 10000
static char logbuf[LOG_SIZE];
static uint32_t logPos = 0;

static void appendLog(const char *s) {
  while (*s) logbuf[logPos++ % LOG_SIZE] = *s++;
}

static void logf(const char *fmt, ...) {
  char body[220];
  char line[260];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof body, fmt, ap);
  va_end(ap);
  uint32_t t = millis();
  snprintf(line, sizeof line, "[%6lu.%03lu] %s\n", (unsigned long)(t / 1000), (unsigned long)(t % 1000), body);
  appendLog(line);
}

// ---------------- State ----------------
enum Phase { PH_PASSIVE, PH_ACTIVE, PH_DONE, PH_STREAM };
static Phase phase = PH_DONE;
static int comboIdx = 0;
static int holdIdx = -1;          // >=0: stay on this combination
static bool sendQuery = true;
static uint32_t phaseStart = 0;
static bool inActive = false;

static uint32_t passiveCnt = 0, activeCnt = 0;
static uint8_t cap[400];
static uint16_t capN = 0;
static uint8_t capPassive[64];
static uint16_t capPN = 0;

static uint8_t lineBuf[32];
static uint8_t lineN = 0;
static uint32_t lineT0 = 0, lastRxMs = 0;
static uint8_t linesLogged = 0;
static uint8_t byteHist[256];     // how many times each byte value was seen (this combination only)

struct Result { uint32_t passive, active; uint8_t flag; };
// flag: 0 nothing, 1 bytes seen, 2 echo of own query, 3 checksum ok (sum==0), 4 valid HeishaMon answer
static Result results[NCOMBO];

static uint8_t query[111];
static SpAssembler asmb;          // parser for the text stream
static uint32_t lastFrameMs = 0;
ESP8266WebServer server(80);
ESP8266HTTPUpdateServer httpUpdater;

// ---------------- Helpers ----------------
static void buildQuery() {
  memset(query, 0, sizeof query);
  query[0] = 0x71; query[1] = 0x6C; query[2] = 0x01; query[3] = 0x10;
  uint8_t chk = 0;
  for (int i = 0; i < 110; i++) chk += query[i];
  query[110] = (chk ^ 0xFF) + 1;
}

static void hexLine(char *out, size_t outSz, const uint8_t *b, size_t n) {
  size_t p = 0;
  for (size_t i = 0; i < n && p + 4 < outSz; i++) p += snprintf(out + p, outSz - p, "%02X ", b[i]);
  if (p) out[p - 1] = 0; else out[0] = 0;
}

static void flushLine() {
  if (!lineN) return;
  if (linesLogged < MAX_LOG_LINES_PER_COMBO) {
    char h[120];
    hexLine(h, sizeof h, lineBuf, lineN);
    logf("RX-%c +%lums (%u B): %s", inActive ? 'A' : 'P', (unsigned long)(lineT0 - phaseStart), lineN, h);
    linesLogged++;
    if (linesLogged == MAX_LOG_LINES_PER_COMBO) logf("(more RX lines suppressed for this combination, still counted)");
  }
  lineN = 0;
}

// ---- event log: changes in all fields that are not measurements ----
#define EV_RING 160
#define EV_SLOTS 96            // up to 64 fields + 16 raw words + 16 raw bytes
#define EV_FIELD_CAP 20        // max logged changes per field (the rest is only counted)
struct Ev { uint32_t t; uint16_t o, n; uint8_t slot; };
static Ev evs[EV_RING];
static uint8_t evHead = 0, evCount = 0;
static bool evHave = false;
static uint16_t evPrev[EV_SLOTS], evBase[EV_SLOTS], evMask[EV_SLOTS];
static uint8_t evChg[EV_SLOTS];
static bool evSkip[EV_SLOTS], evBool[EV_SLOTS];
// measurements that change all the time are not logged
static const char *const EV_SKIP[] = {"WATER_TMP_AD", "WATER2_TMP_AD", "IN_TMP_AD", "R1_TMP_AD", "TANK_TMP_AD",
                                      "OUT_TEMP", "DIFF", "COMPHZ", "O_CUR", "O_PIPE", "O_DISC", "O_VAL", "PM_RPM"};
// power: only transitions between zero and non-zero
static const char *const EV_BOOL[] = {"HPOWER", "CPOWER", "TPOWER"};

static bool evIn(const char *name, const char *const *list, size_t n) {
  for (size_t i = 0; i < n; i++) if (!strcmp(name, list[i])) return true;
  return false;
}

static void evInit(const SpFrame &f) {
  memset(evSkip, 0, sizeof evSkip); memset(evBool, 0, sizeof evBool); memset(evChg, 0, sizeof evChg);
  for (int i = 0; i < EV_SLOTS; i++) evMask[i] = 0xFFFF;
  for (int i = 0; i < f.nf; i++) {
    evSkip[i] = evIn(f.f[i].name, EV_SKIP, sizeof EV_SKIP / sizeof EV_SKIP[0]);
    evBool[i] = evIn(f.f[i].name, EV_BOOL, sizeof EV_BOOL / sizeof EV_BOOL[0]);
    if (!strcmp(f.f[i].name, "INPUT")) evMask[i] = 0x00FF;   // the two top bits toggle all the time
  }
}

static uint16_t evKey(const SpFrame &f, int i) {
  const SpField &x = f.f[i];
  uint16_t k = x.n >= 2 ? (uint16_t)(((x.v[0] & 0xFF) << 8) | (x.v[1] & 0xFF)) : (x.n ? x.v[0] : 0);
  if (evBool[i]) k = k ? 1 : 0;
  return k & evMask[i];
}

static void evName(int slot, char *out, size_t sz) {
  const SpFrame &f = asmb.frame;
  if (slot < f.nf) snprintf(out, sz, "%s%s", f.f[slot].name, evBool[slot] ? ">0" : "");
  else if (slot < f.nf + 16) snprintf(out, sz, "RAWA[%d]", slot - f.nf);
  else snprintf(out, sz, "RAWB[%d]", slot - f.nf - 16);
}

static int evDigits(int slot) {
  const SpFrame &f = asmb.frame;
  if (slot < f.nf) {
    if (evBool[slot]) return 1;
    if (!strcmp(f.f[slot].name, "ER_CODE")) return 4;
    return f.f[slot].digits[0] ? f.f[slot].digits[0] : 2;
  }
  return slot < f.nf + 16 ? 4 : 2;
}

static void recordEvents() {
  const SpFrame &f = asmb.frame;
  if (!evHave) evInit(f);
  uint16_t cur[EV_SLOTS];
  int ns = f.nf + 32;
  if (ns > EV_SLOTS) return;
  for (int i = 0; i < f.nf; i++) cur[i] = evKey(f, i);
  for (int k = 0; k < 16; k++) { cur[f.nf + k] = f.rawA[k]; cur[f.nf + 16 + k] = f.rawB[k]; }
  for (int i = 0; i < ns; i++) {
    if (!evHave) { evBase[i] = cur[i]; evPrev[i] = cur[i]; continue; }
    if (evSkip[i] || cur[i] == evPrev[i]) { evPrev[i] = cur[i]; continue; }
    if (evChg[i] < 255) evChg[i]++;
    char nm[24];
    evName(i, nm, sizeof nm);
    if (evChg[i] <= EV_FIELD_CAP) {
      Ev &e = evs[evHead];
      e.t = millis(); e.slot = i; e.o = evPrev[i]; e.n = cur[i];
      evHead = (evHead + 1) % EV_RING;
      if (evCount < EV_RING) evCount++;
      if (!strcmp(nm, "ER_CODE")) logf("ER_CODE: %04X -> %04X", evPrev[i], cur[i]);
    } else if (evChg[i] == EV_FIELD_CAP + 1) {
      logf("Events: %s changes often, further changes are not logged (still counted)", nm);
    }
    evPrev[i] = cur[i];
  }
  evHave = true;
}

static void handleEvents() {
  String j;
  j.reserve(4000);
  char b[80], nm[24];
  const SpFrame &f = asmb.frame;
  if (!evHave) { server.send(200, "text/plain", "no frame yet\n"); return; }
  int ns = f.nf + 32;
  j += F("BASELINE (first frame after boot; only monitored fields):\n");
  for (int i = 0; i < ns; i++) {
    if (evSkip[i]) continue;
    evName(i, nm, sizeof nm);
    snprintf(b, sizeof b, "%s=%0*X  ", nm, evDigits(i), evBase[i]);
    j += b;
    if (i % 6 == 5) j += '\n';
  }
  j += F("\n\nEVENTS (time since boot, field, old -> new, hex). Measurements (temperatures, Hz, current) are not logged.\n");
  for (int k = 0; k < evCount; k++) {
    const Ev &e = evs[(evHead + EV_RING - evCount + k) % EV_RING];
    evName(e.slot, nm, sizeof nm);
    snprintf(b, sizeof b, "%7lu.%01lu s  %-14s %0*X -> %0*X\n", (unsigned long)(e.t / 1000), (unsigned long)((e.t % 1000) / 100),
             nm, evDigits(e.slot), e.o, evDigits(e.slot), e.n);
    j += b;
  }
  j += F("\nNUMBER OF CHANGES per field (only fields that have changed):\n");
  for (int i = 0; i < ns; i++) {
    if (!evChg[i]) continue;
    evName(i, nm, sizeof nm);
    snprintf(b, sizeof b, "%s: %u\n", nm, evChg[i]);
    j += b;
  }
  server.send(200, "text/plain; charset=utf-8", j);
}

// ---- energy counters: integrate HPOWER/CPOWER/TPOWER (assumed watts) to kWh, stored in EEPROM ----
struct EnergyStore { uint32_t magic; double wh[3]; };   // 0 = heat, 1 = cool, 2 = tank
static const uint32_t EN_MAGIC = 0x45454E31;
static EnergyStore en = {EN_MAGIC, {0, 0, 0}};
static uint32_t enLastFrame = 0, enLastSave = 0;
static bool enDirty = false;

static void enLoad() {
  EEPROM.begin(64);
  EnergyStore t;
  EEPROM.get(0, t);
  if (t.magic == EN_MAGIC) en = t;
}
static void enSave() {
  EEPROM.put(0, en);
  EEPROM.commit();
  enDirty = false;
  enLastSave = millis();
}
static uint16_t evWord(const SpFrame &f, const char *name) {
  for (int i = 0; i < f.nf; i++)
    if (!strcmp(f.f[i].name, name)) return f.f[i].n ? f.f[i].v[0] : 0;
  return 0;
}
static void enIntegrate() {
  uint32_t now = millis();
  if (enLastFrame) {
    uint32_t dt = now - enLastFrame;
    if (dt < 10000) {                       // skip gaps
      const SpFrame &f = asmb.frame;
      double p[3] = {(double)evWord(f, "HPOWER"), (double)evWord(f, "CPOWER"), (double)evWord(f, "TPOWER")};
      for (int i = 0; i < 3; i++) en.wh[i] += p[i] * dt / 3600000.0;
      enDirty = true;
    }
  }
  enLastFrame = now;
}

static void pollRx() {
  if (phase == PH_STREAM) {          // parsing only, no hex log
    while (Serial.available() > 0) {
      int b = Serial.read();
      if (b < 0) break;
      if (asmb.feed((uint8_t)b)) { lastFrameMs = millis(); recordEvents(); enIntegrate(); }
    }
    return;
  }
  while (Serial.available() > 0) {
    int b = Serial.read();
    if (b < 0) break;
    uint32_t now = millis();
    if (inActive) {
      activeCnt++;
      if (capN < sizeof cap) cap[capN++] = (uint8_t)b;
    } else {
      passiveCnt++;
      if (capPN < sizeof capPassive) capPassive[capPN++] = (uint8_t)b;
    }
    byteHist[b & 0xFF]++;
    if (!lineN) lineT0 = now;
    lineBuf[lineN++] = (uint8_t)b;
    lastRxMs = now;
    if (lineN == sizeof lineBuf) flushLine();
  }
  if (lineN && (millis() - lastRxMs) > 60) flushLine();
}

static uint8_t sumBytes(const uint8_t *b, size_t n) {
  uint8_t s = 0;
  for (size_t i = 0; i < n; i++) s += b[i];
  return s;
}

static uint8_t analyze() {
  uint8_t flag = 0;
  if (passiveCnt + activeCnt) flag = 1;
  if (capN >= 4 && cap[0] == 0x71 && cap[1] == 0x6C && cap[2] == 0x01 && cap[3] == 0x10) {
    logf("ANALYSIS: received a copy of the own query (71 6C 01 10..) -> TX and RX shorted/loopback?");
    flag = 2;
  }
  // valid HeishaMon answer: 203 bytes, starts with 0x71, sum==0
  for (uint16_t s = 0; s + 203 <= capN; s++) {
    if (cap[s] == 0x71 && sumBytes(cap + s, 203) == 0) {
      logf("ANALYSIS: VALID HeishaMon answer (0x71, 203 bytes, checksum ok) at offset %u !!!", s);
      return 4;
    }
  }
  if (capN >= 4 && flag != 2 && sumBytes(cap, capN) == 0) {
    logf("ANALYSIS: sum of all %u received bytes == 0 (checksum-like)", capN);
    flag = 3;
  }
  if (capPN >= 4 && sumBytes(capPassive, capPN) == 0 && flag < 3) {
    logf("ANALYSIS: sum of the %u passive bytes == 0 (checksum-like)", capPN);
    flag = 3;
  }
  return flag;
}

static void histSummary() {
  // top 4 most frequent byte values
  int top[4] = {-1, -1, -1, -1};
  for (int k = 0; k < 4; k++) {
    int best = -1; uint8_t bc = 0;
    for (int v = 0; v < 256; v++) {
      bool used = false;
      for (int j = 0; j < k; j++) if (top[j] == v) used = true;
      if (!used && byteHist[v] > bc) { bc = byteHist[v]; best = v; }
    }
    top[k] = best;
  }
  if (top[0] < 0) return;
  char buf[120]; size_t p = 0;
  for (int k = 0; k < 4 && top[k] >= 0; k++)
    p += snprintf(buf + p, sizeof buf - p, "%02X x%u  ", top[k], byteHist[top[k]]);
  logf("Most frequent bytes: %s", buf);
}

static void startCombo(int idx) {
  comboIdx = idx;
  int bi = idx / NP, pi = idx % NP;
  digitalWrite(ENABLEPIN, LOW);          // TX floats during passive listening
  Serial.end();
  Serial.begin(BAUDS[bi], PARS[pi].cfg);
  Serial.swap();                         // GPIO13 RX / GPIO15 TX
  Serial.flush();
  while (Serial.available()) Serial.read();
  passiveCnt = activeCnt = 0;
  capN = capPN = 0;
  lineN = 0; linesLogged = 0;
  memset(byteHist, 0, sizeof byteHist);
  inActive = false;
  phase = PH_PASSIVE;
  phaseStart = millis();
  logf("---- [%d/%d] %lu baud 8%c1: passive listening %lu ms ----", idx + 1, NCOMBO,
       (unsigned long)BAUDS[bi], PARS[pi].c, (unsigned long)PASSIVE_MS);
}

static void summary() {
  logf("======== SUMMARY ========");
  const char *names[] = {"nothing", "bytes seen", "ECHO of own query", "checksum ok (sum==0)", "VALID HEISHAMON ANSWER"};
  bool any = false;
  for (int i = 0; i < NCOMBO; i++) {
    if (results[i].flag == 0) continue;
    any = true;
    logf("%6lu 8%c1: passive=%lu active=%lu -> %s", (unsigned long)BAUDS[i / NP], PARS[i % NP].c,
         (unsigned long)results[i].passive, (unsigned long)results[i].active, names[results[i].flag]);
  }
  if (!any) logf("No bytes seen on any combination. Check the cable/connector (CN-NMODE vs CN-CNT) and that the pump is powered.");
  logf("Tip: /hold?baud=9600&par=E holds one combination, /rescan starts over.");
}

static void finishCombo() {
  flushLine();
  digitalWrite(ENABLEPIN, LOW);
  inActive = false;
  uint8_t flag = analyze();
  histSummary();
  int bi = comboIdx / NP, pi = comboIdx % NP;
  results[comboIdx] = {passiveCnt, activeCnt, flag};
  logf("RESULT %lu 8%c1: passive=%lu B, active=%lu B", (unsigned long)BAUDS[bi], PARS[pi].c,
       (unsigned long)passiveCnt, (unsigned long)activeCnt);
  if (holdIdx >= 0) { startCombo(holdIdx); return; }
  if (comboIdx + 1 < NCOMBO) {
    startCombo(comboIdx + 1);
  } else {
    phase = PH_DONE;
    summary();
  }
}

static void sendQueryNow() {
  digitalWrite(ENABLEPIN, HIGH);         // enable the TX level shifter
  delay(5);
  Serial.write(query, sizeof query);
  Serial.flush();
  inActive = true;
  phase = PH_ACTIVE;
  phaseStart = millis();
  logf("TX: sent read query (111 bytes: 71 6C 01 10 00.. chk=%02X), listening %lu ms", query[110], (unsigned long)ACTIVE_MS);
}

static void startStream() {
  holdIdx = -1;
  digitalWrite(ENABLEPIN, LOW);          // TX disabled: nothing is sent to the pump
  Serial.end();
  Serial.begin(9600, SERIAL_8E1);
  Serial.swap();
  Serial.flush();
  while (Serial.available()) Serial.read();
  asmb.reset();
  inActive = false;
  lineN = 0;
  phase = PH_STREAM;
  phaseStart = millis();
  logf("######## STREAM: 9600 8E1, listen only (TX disabled), parser active. /live and /data ########");
}

static void startScan() {
  memset(results, 0, sizeof results);
  holdIdx = -1;
  logf("######## Start scanning (%d combinations) ########", NCOMBO);
  startCombo(0);
}

// ---------------- Web ----------------
static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Aquarea scan</title>
<style>body{font:14px system-ui,sans-serif;margin:12px}pre{background:#111;color:#cfc;padding:8px;height:70vh;overflow:auto;font-size:12px}
a,button{margin:2px 6px 2px 0;padding:5px 9px}</style></head><body>
<b>Aquarea scan</b> <span id="v"></span> &mdash;
<a href="/live">Live data</a><a href="/events">Events</a><a href="/stream">Stream</a><a href="/rescan">Rescan</a><a href="/stop">Stop</a><a href="/send?on=1">Send query: on</a><a href="/send?on=0">off</a>
<a href="/log" download="aquarea-scan.txt">Download log</a><a href="/update">Firmware upload</a><a href="/wifi">Wi-Fi</a>
<label><input type="checkbox" id="as" checked> autoscroll</label>
<pre id="l">...</pre>
<script>
fetch('/version').then(r=>r.text()).then(x=>document.getElementById('v').textContent=x);
async function t(){try{const r=await fetch('/log');const x=await r.text();const p=document.getElementById('l');p.textContent=x;
if(document.getElementById('as').checked)p.scrollTop=p.scrollHeight;}catch(e){}setTimeout(t,2000)}t();
</script></body></html>)HTML";

static void redirectHome() {
  server.sendHeader("Location", "/");
  server.send(303);
}

static void handleLog() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain; charset=utf-8", "");
  uint32_t start = logPos > LOG_SIZE ? logPos - LOG_SIZE : 0;
  char chunk[512];
  while (start < logPos) {
    size_t n = 0;
    while (n < sizeof chunk && start < logPos) chunk[n++] = logbuf[start++ % LOG_SIZE];
    server.sendContent(chunk, n);
  }
}

static const SpField *findField(const SpFrame &f, const char *name) {
  for (int i = 0; i < f.nf; i++) if (!strcmp(f.f[i].name, name) && f.f[i].n) return &f.f[i];
  return nullptr;
}
static long fieldWord(const SpFrame &f, const char *name) {   // first value as int16, otherwise a sentinel
  const SpField *x = findField(f, name);
  return x ? (long)(int16_t)x->v[0] * 1000L / 256L : -2147483647L;   // in thousandths of a degree
}
static long fieldByte(const SpFrame &f, const char *name) {   // first value as int8, in thousandths of a degree
  const SpField *x = findField(f, name);
  return x ? (long)(int8_t)x->v[0] * 1000L : -2147483647L;
}
static void addTemp(String &j, bool &first, const char *key, long milli, bool) {
  if (milli == -2147483647L) return;
  char b[40];
  long a = milli < 0 ? -milli : milli;
  snprintf(b, sizeof b, "%s\"%s\":%s%ld.%01ld", first ? "" : ",", key, milli < 0 ? "-" : "", a / 1000, (a % 1000) / 100);
  first = false;
  j += b;
}

static void handleData() {
  bool hex = server.hasArg("hex");
  String j;
  j.reserve(2600);
  char b[24];
  j += F("{\"mode\":\""); j += (phase == PH_STREAM) ? F("stream") : F("scan");
  j += F("\",\"frames\":"); j += asmb.framesOk;
  j += F(",\"bad_frames\":"); j += asmb.framesBad;
  j += F(",\"bytes\":"); j += asmb.bytes;
  j += F(",\"age_ms\":"); j += asmb.haveFrame ? (long)(millis() - lastFrameMs) : -1L;
  if (asmb.haveFrame) {
    const SpFrame &f = asmb.frame;
    j += F(",\"fields\":{");
    for (int i = 0; i < f.nf; i++) {
      if (i) j += ',';
      j += '"'; j += f.f[i].name; j += F("\":[");
      for (int k = 0; k < f.f[i].n; k++) {
        if (k) j += ',';
        if (hex) { snprintf(b, sizeof b, "\"%0*X\"", f.f[i].digits[k], f.f[i].v[k]); }
        else snprintf(b, sizeof b, "%u", f.f[i].v[k]);
        j += b;
      }
      j += ']';
    }
    j += F("},\"rawA\":[");
    for (int i = 0; i < 16; i++) { if (i) j += ','; if (hex) snprintf(b, sizeof b, "\"%04X\"", f.rawA[i]); else snprintf(b, sizeof b, "%u", f.rawA[i]); j += b; }
    j += F("],\"rawB\":[");
    for (int i = 0; i < 16; i++) { if (i) j += ','; if (hex) snprintf(b, sizeof b, "\"%02X\"", f.rawB[i]); else snprintf(b, sizeof b, "%u", f.rawB[i]); j += b; }
    j += ']';
    // converted temperatures: word / 256 (checked against the display: outdoor, water out, tank)
    j += F(",\"temps_c\":{");
    bool first = true;
    addTemp(j, first, "out_temp_c", fieldByte(f, "OUT_TEMP"), true);
    addTemp(j, first, "water_out_c", fieldWord(f, "WATER_TMP_AD"), false);
    addTemp(j, first, "tank_c", fieldWord(f, "TANK_TMP_AD"), false);
    addTemp(j, first, "water_in_c", fieldWord(f, "IN_TMP_AD"), false);      // checked against the display (35)
    addTemp(j, first, "r1_c", fieldWord(f, "R1_TMP_AD"), false);            // not confirmed
    addTemp(j, first, "water2_out_c", fieldWord(f, "WATER2_TMP_AD"), false); // not confirmed
    j += '}';
    snprintf(b, sizeof b, "%.3f", en.wh[0] / 1000.0); j += F(",\"energy_kwh\":{\"heat\":"); j += b;
    snprintf(b, sizeof b, "%.3f", en.wh[2] / 1000.0); j += F(",\"tank\":"); j += b;
    snprintf(b, sizeof b, "%.3f", en.wh[1] / 1000.0); j += F(",\"cool\":"); j += b;
    j += '}';
  }
  j += '}';
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", j);
}

static const char LIVE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Aquarea live</title>
<style>body{font:14px system-ui,sans-serif;margin:12px}table{border-collapse:collapse}td,th{border:1px solid #8884;padding:3px 9px;text-align:left}
td.n{font-weight:600}.m{color:#888}</style></head><body>
<a href="/">&larr; log</a> <b>Aquarea live</b> <span id="s" class="m"></span>
<table id="t"></table><p class="m">Raw values as the pump sends them (hex and decimal). Scaling is not settled.</p>
<script>
async function t(){try{const r=await fetch('/data?hex=1');const d=await r.json();
document.getElementById('s').textContent=' frames '+d.frames+', age '+(d.age_ms/1000).toFixed(1)+' s, rejected '+d.bad_frames;
let h='<tr><th>field<th>hex<th>dec</tr>';
if(d.fields){for(const k in d.fields){const v=d.fields[k];h+='<tr><td class=n>'+k+'<td>'+v.join(' ')+'<td>'+v.map(x=>parseInt(x,16)).join(' ')+'</tr>';}
h+='<tr><td class=n>rawA<td colspan=2>'+d.rawA.join(' ')+'</tr><tr><td class=n>rawB<td colspan=2>'+d.rawB.join(' ')+'</tr>';}
if(d.energy_kwh){h='<tr><th colspan=3>Energy (kWh, integrated HPOWER/TPOWER)</th></tr><tr><td class=n>heat<td colspan=2>'+d.energy_kwh.heat+'</tr><tr><td class=n>tank<td colspan=2>'+d.energy_kwh.tank+'</tr>'+h;}
if(d.temps_c){let x='<tr><th colspan=3>Temperatures (&deg;C) - word/256</th></tr>';for(const k in d.temps_c)x+='<tr><td class=n>'+k+'<td colspan=2>'+d.temps_c[k]+'</tr>';h=x+h;}
document.getElementById('t').innerHTML=h;}catch(e){}setTimeout(t,2000)}t();
</script></body></html>)HTML";

static void setupWeb() {
  server.on("/", []() { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/log", handleLog);
  server.on("/data", handleData);
  server.on("/events", handleEvents);
  server.on("/energy", []() {          // /energy?heat=17884&tank=6373[&cool=0] sets the totals (kWh); without arguments it shows them
    if (server.hasArg("heat")) en.wh[0] = server.arg("heat").toDouble() * 1000.0;
    if (server.hasArg("cool")) en.wh[1] = server.arg("cool").toDouble() * 1000.0;
    if (server.hasArg("tank")) en.wh[2] = server.arg("tank").toDouble() * 1000.0;
    if (server.hasArg("heat") || server.hasArg("cool") || server.hasArg("tank")) { enSave(); logf("Energy set: heat %.1f, cool %.1f, tank %.1f kWh", en.wh[0] / 1000, en.wh[1] / 1000, en.wh[2] / 1000); }
    char b[120];
    snprintf(b, sizeof b, "heat %.3f kWh\ncool %.3f kWh\ntank %.3f kWh\n", en.wh[0] / 1000.0, en.wh[1] / 1000.0, en.wh[2] / 1000.0);
    server.send(200, "text/plain", b);
  });
  server.on("/live", []() { server.send_P(200, "text/html; charset=utf-8", LIVE); });
  server.on("/stream", []() { startStream(); redirectHome(); });
  server.on("/version", []() { server.send(200, "text/plain", String(FW_VERSION) + ", built " + FW_BUILD); });
  server.on("/rescan", []() { startScan(); redirectHome(); });
  server.on("/stop", []() {
    holdIdx = -1; phase = PH_DONE; inActive = false;
    digitalWrite(ENABLEPIN, LOW);
    logf("Stopped manually."); redirectHome();
  });
  server.on("/send", []() {
    sendQuery = server.arg("on") != "0";
    logf("Send query: %s", sendQuery ? "ON" : "OFF (passive listening only)");
    redirectHome();
  });
  server.on("/hold", []() {
    uint32_t baud = server.arg("baud").toInt();
    String par = server.arg("par"); par.toUpperCase();
    int bi = -1, pi = -1;
    for (int i = 0; i < NB; i++) if (BAUDS[i] == baud) bi = i;
    for (int i = 0; i < NP; i++) if (par.length() && PARS[i].c == par[0]) pi = i;
    if (bi < 0 || pi < 0) { server.send(400, "text/plain", "use /hold?baud=9600&par=E (par E/N/O)"); return; }
    holdIdx = bi * NP + pi;
    logf("######## HOLD on %lu 8%c1 (repeats passive+query) ########", (unsigned long)baud, PARS[pi].c);
    startCombo(holdIdx);
    redirectHome();
  });
  server.on("/wifi", HTTP_GET, []() {
    String h = F("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Wi-Fi</title><body style='font:16px system-ui;margin:14px'><h3>Wi-Fi</h3><form method=post action=/wifi>SSID<br><input name=ssid list=n style='width:100%;padding:6px'><datalist id=n>");
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++) { h += F("<option value='"); h += WiFi.SSID(i); h += F("'>"); }
    h += F("</datalist><br><br>Password<br><input name=pass type=password style='width:100%;padding:6px'><br><br><button style='padding:8px 14px'>Save and restart</button></form>");
    server.send(200, "text/html; charset=utf-8", h);
  });
  server.on("/wifi", HTTP_POST, []() {
    String ssid = server.arg("ssid"), pass = server.arg("pass");
    if (!ssid.length()) { server.send(400, "text/plain", "SSID missing"); return; }
    server.send(200, "text/html; charset=utf-8", "<meta charset=utf-8>Saved. Restarting and connecting to '" + ssid + "'. Look for the device aquarea-scan in your router.");
    delay(500);
    WiFi.persistent(true);
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    delay(1500);
    ESP.restart();
  });
  httpUpdater.setup(&server, "/update");
  server.begin();
}

static void setupWifi() {
  WiFi.persistent(false);            // do not touch the saved Wi-Fi credentials
  WiFi.mode(WIFI_STA);
  WiFi.hostname(HOSTNAME);
  WiFi.begin();                      // reuse the SSID/password saved by HeishaMon
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) { delay(250); yield(); }
  if (WiFi.status() == WL_CONNECTED) {
    logf("Wi-Fi connected: SSID '%s', IP %s", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
    if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("AquareaScan", "aquarea-scan");
    logf("No Wi-Fi. Started AP 'AquareaScan' (password aquarea-scan), IP %s", WiFi.softAPIP().toString().c_str());
  }
}

// ---------------- Arduino ----------------
void setup() {
  pinMode(ENABLEPIN, OUTPUT);
  digitalWrite(ENABLEPIN, LOW);
  buildQuery();
  enLoad();
  logf("%s, built %s", FW_VERSION, FW_BUILD);
  logf("Aquarea scan starting. Chip %06X, flash %u KB", ESP.getChipId(), ESP.getFlashChipRealSize() / 1024);
  setupWifi();
  setupWeb();
  startStream();
}

void loop() {
  server.handleClient();
  if (enDirty && millis() - enLastSave > 1800000UL) enSave();   // every 30 minutes
  if (WiFi.getMode() == WIFI_STA) MDNS.update();
  pollRx();
  uint32_t el = millis() - phaseStart;
  if (phase == PH_PASSIVE && el >= PASSIVE_MS) {
    flushLine();
    if (sendQuery) sendQueryNow(); else finishCombo();
  } else if (phase == PH_ACTIVE && el >= ACTIVE_MS) {
    finishCombo();
  }
  yield();
}
