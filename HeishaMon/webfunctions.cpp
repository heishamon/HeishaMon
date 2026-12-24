#include "webfunctions.h"
#include "decode.h"
#include "version.h"
#include "htmlcode.h"
#include "commands.h"
#ifdef ESP32
#include "HeishaModbusServer.h"
#endif
#include "src/common/progmem.h"
#include "src/common/webserver.h"
#include "src/common/timerqueue.h"

#include "lwip/apps/sntp.h"
#include "lwip/dns.h"

#include <ArduinoJson.h>          //https://github.com/bblanchon/ArduinoJson
#include <time.h>

#define UPTIME_OVERFLOW 4294967295 // Uptime overflow value

static uint8_t ntpservers = 0;

void log_message(char* string);
void log_message(const __FlashStringHelper *msg);
extern bool doInitialWifiScan;
extern settingsStruct heishamonSettings;

// Top bar of every page; the description from the settings (if set) is shown next to the logo, HTML escaped.
static void sendBodyStart(struct webserver_t *client) {
  webserver_send_content_P(client, webBodyStart, strlen_P(webBodyStart));
  if (heishamonSettings.description[0] != '\0') {
    char html[sizeof(heishamonSettings.description) * 6 + 32];
    char *p = html + sprintf(html, "<span class='topbar-desc'>");
    for (const char *c = heishamonSettings.description; *c != '\0'; c++) {
      switch (*c) {
        case '&': p += sprintf(p, "&amp;"); break;
        case '<': p += sprintf(p, "&lt;"); break;
        case '>': p += sprintf(p, "&gt;"); break;
        case '"': p += sprintf(p, "&quot;"); break;
        case '\'': p += sprintf(p, "&#39;"); break;
        default: *p++ = *c;
      }
    }
    p += sprintf(p, "</span>");
    webserver_send_content(client, html, p - html);
  }
  webserver_send_content_P(client, webBodyStart2, strlen_P(webBodyStart2));
}

int dBmToQuality(int dBm) {
  if (dBm == 31)
    return -1;
  if (dBm <= -100)
    return 0;
  if (dBm >= -50)
    return 100;
  return 2 * (dBm + 100);
}


static String wifiScanJson; // last WiFi scan result for /wifiscan

// The list for the settings page stays in RAM, so keep it small: only the strongest networks,
// and no more scan entries on the stack than fit comfortably on the ESP8266.
#define WIFI_SCAN_MAX_ENTRIES 64 // scan entries looked at
#define WIFI_SCAN_MAX_LIST 20    // networks in the list

void getWifiScanResults(int numSsid) {
  if (numSsid > 0) { //found wifi networks
    if (numSsid > WIFI_SCAN_MAX_ENTRIES) numSsid = WIFI_SCAN_MAX_ENTRIES;
    int indexes[numSsid];
    for (int i = 0; i < numSsid; i++) { //fill the sorted list with normal indexes first
      indexes[i] = i;
    }
    for (int i = 0; i < numSsid; i++) { //then sort
      for (int j = i + 1; j < numSsid; j++) {
        if (WiFi.RSSI(indexes[j]) > WiFi.RSSI(indexes[i])) {
          int temp = indexes[j];
          indexes[j] = indexes[i];
          indexes[i] = temp;
        }
      }
    }
    String ssid;
    for (int i = 0; i < numSsid; i++) { //then remove duplicates
      if (indexes[i] == -1) continue;
      ssid = WiFi.SSID(indexes[i]);
      for (int j = i + 1; j < numSsid; j++) {
        if (ssid == WiFi.SSID(indexes[j])) {
          indexes[j] = -1;
        }
      }
    }
    JsonDocument wifiJsonDoc;
    JsonArray wifiJsonArray = wifiJsonDoc.to<JsonArray>();
    int listed = 0;
    for (int i = 0; (i < numSsid) && (listed < WIFI_SCAN_MAX_LIST); i++) { //then output json, strongest first
      if (indexes[i] == -1) {
        continue;
      }
      listed++;
      JsonObject wifiJsonObject = wifiJsonArray.add<JsonObject>();
      wifiJsonObject[F("ssid")] = WiFi.SSID(indexes[i]);
      String quality = String(dBmToQuality(WiFi.RSSI(indexes[i]))) + "%";
      wifiJsonObject[F("rssi")] = quality;
    }
    // Kept in RAM for /wifiscan, not on flash: a scan runs up to once a
    // minute while the settings page is open.
    wifiScanJson = "";
    serializeJson(wifiJsonDoc, wifiScanJson);
    WiFi.scanDelete();
  }
}

int getWifiQuality() {
  if (WiFi.status() != WL_CONNECTED)
    return -1;
  return dBmToQuality(WiFi.RSSI());
}

int getFreeMemory() {
  //store total memory at boot time
  static uint32_t total_memory = 0;  
#if defined(ESP8266)
  if ( 0 == total_memory ) total_memory = ESP.getFreeHeap();
#else
  //on esp32 we have the total heap size
  if ( 0 == total_memory ) total_memory = ESP.getHeapSize();
#endif

  uint32_t free_memory   = ESP.getFreeHeap();
  return (100 * free_memory / total_memory ) ; // as a %
}

// returns system uptime in seconds
char *getUptime(void) {
  static uint32_t last_uptime      = 0;
  static uint8_t  uptime_overflows = 0;

  if (millis() < last_uptime) {
    ++uptime_overflows;
  }
  last_uptime             = millis();
  uint32_t t = uptime_overflows * (UPTIME_OVERFLOW / 1000) + (last_uptime / 1000);

  uint8_t  d   = t / 86400L;
  uint8_t  h   = ((t % 86400L) / 3600L) % 60;
  uint32_t rem = t % 3600L;
  uint8_t  m   = rem / 60;
  uint8_t  sec = rem % 60;

  unsigned int len = snprintf_P(NULL, 0, PSTR("%d day%s %d hour%s %d minute%s %d second%s"), d, (d == 1) ? "" : "s", h, (h == 1) ? "" : "s", m, (m == 1) ? "" : "s", sec, (sec == 1) ? "" : "s");

  char *str = (char *)malloc(len + 2);
  if (str == NULL) {
    Serial1.printf("Out of memory %s:#%d\n", __FUNCTION__, __LINE__);
    ESP.restart();
    exit(-1);
  }

  memset(str, 0, len + 2);
  snprintf_P(str, len + 1, PSTR("%d day%s %d hour%s %d minute%s %d second%s"), d, (d == 1) ? "" : "s", h, (h == 1) ? "" : "s", m, (m == 1) ? "" : "s", sec, (sec == 1) ? "" : "s");
  return str;
}

#if defined(ESP8266)
void ntp_dns_found(const char *name, const ip4_addr *addr, void *arg) {
  sntp_stop();
  sntp_setserver(ntpservers++, addr);
  sntp_init();
}
#elif defined(ESP32)
void ntp_dns_found(const char *name, const ip_addr_t *addr, void *arg) {
  // ESP32 core 3.x may assert if sntp_stop is called without the TCPIP core lock.
  // Keep this callback minimal; ESP32 uses configTzTime in ntpReload instead.
  sntp_setserver(ntpservers++, addr);
}
#endif


void ntpReload(settingsStruct *heishamonSettings) {
#if defined(ESP32)
  tzStruct tzCfg;
  memcpy_P(&tzCfg, &tzdata[heishamonSettings->timezone], sizeof(tzCfg));
  setenv("TZ", tzCfg.value, 1);
  tzset();

  // static: configTzTime()/sntp_setservername() only stores the pointer we pass in and
  // resolves it asynchronously later, so the buffer these hostnames live in must outlive
  // this function call - a stack-local array here left SNTP holding a dangling pointer.
  static char ntpList[sizeof(heishamonSettings->ntp_servers)];
  strlcpy(ntpList, heishamonSettings->ntp_servers, sizeof(ntpList));
  char *servers[3] = { NULL, NULL, NULL };
  uint8_t count = 0;
  char *token = strtok(ntpList, ",");
  while (token != NULL && count < 3) {
    while (*token == ' ') token++;
    if (*token != '\0') servers[count++] = token;
    token = strtok(NULL, ",");
  }

  if (count == 0) configTzTime(tzCfg.value, "pool.ntp.org");
  else if (count == 1) configTzTime(tzCfg.value, servers[0]);
  else if (count == 2) configTzTime(tzCfg.value, servers[0], servers[1]);
  else configTzTime(tzCfg.value, servers[0], servers[1], servers[2]);
  return;
#endif

  ip_addr_t addr;
  uint8_t len = strlen(heishamonSettings->ntp_servers);
  uint8_t ptr = 0, i = 0;
  ntpservers = 0;
  for (i = 0; i <= len; i++) {
    if (heishamonSettings->ntp_servers[i] == ',') {
      heishamonSettings->ntp_servers[i] = 0;

      uint8_t err = dns_gethostbyname(&heishamonSettings->ntp_servers[ptr], &addr, ntp_dns_found, 0);
      if (err == ERR_OK) {
        sntp_stop();
        sntp_setserver(ntpservers++, &addr);
        sntp_init();
      }
      heishamonSettings->ntp_servers[i++] = ',';
      while (heishamonSettings->ntp_servers[i] == ' ') {
        i++;
      }
      ptr = i;
    }
  }

  uint8_t err = dns_gethostbyname(&heishamonSettings->ntp_servers[ptr], &addr, ntp_dns_found, 0);
  if (err == ERR_OK) {
    sntp_stop();
    sntp_setserver(ntpservers++, &addr);
    sntp_init();
  }

  sntp_stop();
  tzStruct tz;
  memcpy_P(&tz, &tzdata[heishamonSettings->timezone], sizeof(tz));
#if defined(ESP8266)
  setTZ(tz.value);
#elif defined(ESP32)
  setenv("TZ",tz.value,1);
  tzset();
#endif
  sntp_init();
}

void loadSettings(settingsStruct *heishamonSettings) {
  //read configuration from FS json
  log_message(_F("mounting FS..."));

  if (LittleFS.begin()) {
    log_message(_F("mounted file system"));
    if (LittleFS.exists("/config.json")) {
      //file exists, reading and loading
      log_message(_F("reading config file"));
      File configFile = LittleFS.open("/config.json", "r");
      if (configFile) {
        log_message(_F("opened config file"));
        size_t size = configFile.size();
        // Allocate a buffer to store contents of the file.
        std::unique_ptr<char[]> buf(new char[size]);

        configFile.readBytes(buf.get(), size);
        JsonDocument jsonDoc;
        DeserializationError error = deserializeJson(jsonDoc, buf.get(), size);
        if (!error) {
          log_message(_F("parsed json"));
          //read updated parameters, make sure no overflow
          if ( jsonDoc[F("wifi_ssid")] ) strlcpy(heishamonSettings->wifi_ssid, jsonDoc[F("wifi_ssid")], sizeof(heishamonSettings->wifi_ssid));
          if ( jsonDoc[F("wifi_password")] ) strlcpy(heishamonSettings->wifi_password, jsonDoc[F("wifi_password")], sizeof(heishamonSettings->wifi_password));
          if ( jsonDoc[F("wifi_hostname")] ) strlcpy(heishamonSettings->wifi_hostname, jsonDoc[F("wifi_hostname")], sizeof(heishamonSettings->wifi_hostname));
          if ( jsonDoc[F("description")] ) strlcpy(heishamonSettings->description, jsonDoc[F("description")], sizeof(heishamonSettings->description));
          if ( jsonDoc[F("ota_password")] ) strlcpy(heishamonSettings->ota_password, jsonDoc[F("ota_password")], sizeof(heishamonSettings->ota_password));
          if ( jsonDoc[F("mqtt_topic_base")] ) strlcpy(heishamonSettings->mqtt_topic_base, jsonDoc[F("mqtt_topic_base")], sizeof(heishamonSettings->mqtt_topic_base));
          if ( jsonDoc[F("mqtt_server")] ) strlcpy(heishamonSettings->mqtt_server, jsonDoc[F("mqtt_server")], sizeof(heishamonSettings->mqtt_server));
          if ( jsonDoc[F("mqtt_port")] ) strlcpy(heishamonSettings->mqtt_port, jsonDoc[F("mqtt_port")], sizeof(heishamonSettings->mqtt_port));
          if ( jsonDoc[F("mqtt_username")] ) strlcpy(heishamonSettings->mqtt_username, jsonDoc[F("mqtt_username")], sizeof(heishamonSettings->mqtt_username));
          if ( jsonDoc[F("mqtt_password")] ) strlcpy(heishamonSettings->mqtt_password, jsonDoc[F("mqtt_password")], sizeof(heishamonSettings->mqtt_password));
          if ( jsonDoc[F("ntp_servers")] ) strlcpy(heishamonSettings->ntp_servers, jsonDoc[F("ntp_servers")], sizeof(heishamonSettings->ntp_servers));
          if ( jsonDoc[F("timezone")]) heishamonSettings->timezone = jsonDoc[F("timezone")];
#ifdef TLS_SUPPORT
          heishamonSettings->mqtt_tls_enabled = ( jsonDoc[F("mqtt_tls_enabled")] == "enabled" ) ? true : false; 
#endif
          heishamonSettings->force_rules = ( jsonDoc[F("force_rules")] == "enabled" ) ? true : false;
          heishamonSettings->rules_mqtt_events = ( jsonDoc[F("rules_mqtt_events")] == "enabled" ) ? true : false;
          heishamonSettings->use_1wire = ( jsonDoc[F("use_1wire")] == "enabled" ) ? true : false;
          heishamonSettings->use_s0 = ( jsonDoc[F("use_s0")] == "enabled" ) ? true : false;
          heishamonSettings->hotspot = ( jsonDoc[F("hotspot")] == "disabled" ) ? false : true; //default to true if not found in settings
          heishamonSettings->listenonly = ( jsonDoc[F("listenonly")] == "enabled" ) ? true : false;
          heishamonSettings->webLogin = ( jsonDoc[F("web_login")] == "enabled" ) ? true : false;
          strlcpy(heishamonSettings->webPassword, jsonDoc[F("web_password")] | "", sizeof(heishamonSettings->webPassword));
          if ( jsonDoc[F("web_trusted")] ) strlcpy(heishamonSettings->webTrusted, jsonDoc[F("web_trusted")], sizeof(heishamonSettings->webTrusted));
          heishamonSettings->logMqtt = ( jsonDoc[F("logMqtt")] == "enabled" ) ? true : false;
          heishamonSettings->logHexdump = ( jsonDoc[F("logHexdump")] == "enabled" ) ? true : false;
          heishamonSettings->logSerial1 = ( jsonDoc[F("logSerial1")] == "enabled" ) ? true : false;
          heishamonSettings->optionalPCB = ( jsonDoc[F("optionalPCB")] == "enabled" ) ? true : false;
          heishamonSettings->opentherm = ( jsonDoc[F("opentherm")] == "enabled" ) ? true : false;
          heishamonSettings->topicGroups = (1 << TG_BASIC);
          for (int g = 1; g < NUMBER_OF_TOPIC_GROUPS; g++) {
            char key[sizeof(topicGroupKeys[0])];
            strcpy_P(key, topicGroupKeys[g]);
            JsonVariant v = jsonDoc[key];
            bool enabled = v.isNull() ? ((TOPIC_GROUPS_DEFAULT >> g) & 1) : (v == "enabled"); //missing key: use the default
            if (enabled) heishamonSettings->topicGroups |= (1 << g);
          }
          setTopicGroups(heishamonSettings->topicGroups);
          setInstallerCommandsAllowed((heishamonSettings->topicGroups >> TG_INSTALLER) & 1); //installer menu commands follow the "Installer settings" topic group
#ifdef ESP32          
          heishamonSettings->proxy = ( jsonDoc[F("proxy")] == "enabled" ) ? true : false;
          heishamonSettings->proxyBlockWrites = ( jsonDoc[F("proxyBlockWrites")] == "enabled" ) ? true : false;
          heishamonSettings->ethernet = ( jsonDoc[F("ethernet")] == "disabled" ) ? false : true; //default to true if not found in settings
          heishamonSettings->modbus = ( jsonDoc[F("modbus")] == "enabled" ) ? true : false;
          heishamonSettings->modbusWrites = ( jsonDoc[F("modbusWrites")] == "enabled" ) ? true : false;
#endif          
          if ( jsonDoc[F("waitTime")]) heishamonSettings->waitTime = jsonDoc[F("waitTime")];
          if (heishamonSettings->waitTime < 5) heishamonSettings->waitTime = 5;
          if ( jsonDoc[F("waitDallasTime")]) heishamonSettings->waitDallasTime = jsonDoc[F("waitDallasTime")];
          if (heishamonSettings->waitDallasTime < 5) heishamonSettings->waitDallasTime = 5;
          if ( jsonDoc[F("dallasResolution")]) heishamonSettings->dallasResolution = jsonDoc[F("dallasResolution")];
          if ((heishamonSettings->dallasResolution < 9) || (heishamonSettings->dallasResolution > 12) ) heishamonSettings->dallasResolution = 12;
          if ( jsonDoc[F("updateAllTime")]) heishamonSettings->updateAllTime = jsonDoc[F("updateAllTime")];
          if (heishamonSettings->updateAllTime < heishamonSettings->waitTime) heishamonSettings->updateAllTime = heishamonSettings->waitTime;
          if ( jsonDoc[F("updataAllDallasTime")]) heishamonSettings->updataAllDallasTime = jsonDoc[F("updataAllDallasTime")];
          if (heishamonSettings->updataAllDallasTime < heishamonSettings->waitDallasTime) heishamonSettings->updataAllDallasTime = heishamonSettings->waitDallasTime;
          //if (jsonDoc[F("s0_1_gpio")]) heishamonSettings->s0Settings[0].gpiopin = jsonDoc[F("s0_1_gpio")];
          if (jsonDoc[F("s0_1_ppkwh")]) heishamonSettings->s0Settings[0].ppkwh = jsonDoc[F("s0_1_ppkwh")];
          if (jsonDoc[F("s0_1_interval")]) heishamonSettings->s0Settings[0].lowerPowerInterval = jsonDoc[F("s0_1_interval")];
          if (jsonDoc[F("s0_1_minpulsewidth")]) heishamonSettings->s0Settings[0].minimalPulseWidth = jsonDoc[F("s0_1_minpulsewidth")];
          if (jsonDoc[F("s0_1_maxpulsewidth")]) heishamonSettings->s0Settings[0].maximalPulseWidth = jsonDoc[F("s0_1_maxpulsewidth")];
          //if (jsonDoc[F("s0_2_gpio")]) heishamonSettings->s0Settings[1].gpiopin = jsonDoc[F("s0_2_gpio")];
          if (jsonDoc[F("s0_2_ppkwh")]) heishamonSettings->s0Settings[1].ppkwh = jsonDoc[F("s0_2_ppkwh")];
          if (jsonDoc[F("s0_2_interval")] ) heishamonSettings->s0Settings[1].lowerPowerInterval = jsonDoc[F("s0_2_interval")];
          if (jsonDoc[F("s0_2_minpulsewidth")]) heishamonSettings->s0Settings[1].minimalPulseWidth = jsonDoc[F("s0_2_minpulsewidth")];
          if (jsonDoc[F("s0_2_maxpulsewidth")]) heishamonSettings->s0Settings[1].maximalPulseWidth = jsonDoc[F("s0_2_maxpulsewidth")];
          for (int i = 0; i < NUMGPIO_USER; i++) {
            char key[16];
            snprintf(key, sizeof(key), "gpio_%d_mode", i + 1);
            if (jsonDoc[key]) {
              unsigned int mode = jsonDoc[key];
              if (mode > GPIO_MODE_OUTPUT) mode = GPIO_MODE_INPUT_PULLUP;
              heishamonSettings->gpioSettings.gpioUserMode[i] = mode;
            }
          }
          ntpReload(heishamonSettings);
        } else {
          log_message(_F("Failed to load json config, forcing config reset."));
          WiFi.persistent(true);
          WiFi.disconnect();
          WiFi.persistent(false);
        }
        configFile.close();
      }
    }
    else {
      log_message(_F("No config.json exists! Forcing a config reset."));
      WiFi.persistent(true);
      WiFi.disconnect();
      WiFi.persistent(false);
    }
  } else {
    log_message(_F("failed to mount FS"));
  }
  //end read

}

#if defined(ESP8266)
// The ESP8266 does not choose the strongest access point when several have the same SSID.
// With a mesh that can be a far away node with a bad signal, and it stays there. So scan first
// and connect to the strongest access point (BSSID) with our SSID, like the ESP32 does with
// WIFI_ALL_CHANNEL_SCAN. The same scan also fills the network list of the settings page, so the
// initial scan at 15 seconds after boot is skipped.
// At boot the scan blocks for about 2 seconds (wifiBeginStrongest). The retry in check_wifi() also
// scans, because the access point is locked by BSSID and that node may be gone, but in the
// background (wifiRetryStrongest/wifiRetryLoop): a blocking scan every retry would stall the loop,
// and with it OpenTherm and the heat pump communication, for as long as the wifi is away.
static bool wifiRetryScanPending = false;

// connect with the result of a finished scan; numSsid <= 0 is a failed scan
static void wifiBeginFromScan(const char *ssid, const char *password, int numSsid) {
  const char *pass = (password[0] == '\0') ? NULL : password;
  int best = -1;
  int found = 0;
  for (int i = 0; i < numSsid; i++) {
    if (strcmp(WiFi.SSID(i).c_str(), ssid) == 0) {
      found++;
      if ((best < 0) || (WiFi.RSSI(i) > WiFi.RSSI(best))) {
        best = i;
      }
    }
  }
  uint8_t bssid[6];
  int32_t channel = 0;
  if (best >= 0) {
    memcpy(bssid, WiFi.BSSID(best), sizeof(bssid));
    channel = WiFi.channel(best);
    char log_msg[128];
    snprintf_P(log_msg, sizeof(log_msg), PSTR("Wifi connecting to strongest access point %02X:%02X:%02X:%02X:%02X:%02X (channel %d, %d dBm, %d found)"),
               bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5], (int)channel, (int)WiFi.RSSI(best), found);
    log_message(log_msg);
  }
  if (numSsid > 0) {
    getWifiScanResults(numSsid); // save the list for the settings page
    doInitialWifiScan = false;
  }
  WiFi.scanDelete();
  if (best >= 0) {
    WiFi.begin(ssid, pass, channel, bssid);
  } else {
    // not found in the scan (hidden SSID or out of range), let the SDK search for it
    WiFi.begin(ssid, pass);
  }
}

void wifiBeginStrongest(const char *ssid, const char *password) {
  wifiRetryScanPending = false;
  wifiBeginFromScan(ssid, password, WiFi.scanNetworks(false, false));
}

// Start the scan for a retry. wifiRetryLoop() connects when the scan is done.
void wifiRetryStrongest() {
  if (wifiRetryScanPending) return;
  if (WiFi.scanComplete() != WIFI_SCAN_RUNNING) { // else use the scan that is already running (settings page)
    WiFi.scanNetworks(true, false);
  }
  wifiRetryScanPending = true;
}

void wifiRetryLoop(const char *ssid, const char *password) {
  if (!wifiRetryScanPending) return;
  int numSsid = WiFi.scanComplete();
  if (numSsid == WIFI_SCAN_RUNNING) return;
  wifiRetryScanPending = false;
  if (WiFi.status() == WL_CONNECTED) { // connected again in the meantime, leave it alone
    WiFi.scanDelete();
    return;
  }
  // a scan of the settings page may have taken the result away (numSsid < 0): then connect without one
  wifiBeginFromScan(ssid, password, numSsid);
}
#endif

void setupWifi(settingsStruct *heishamonSettings) {
  log_message(_F("Wifi reconnecting with new configuration..."));
#if defined(ESP8266)
  //no sleep wifi
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(true);
  WiFi.softAPdisconnect(true);

  if (heishamonSettings->wifi_ssid[0] != '\0') {
    log_message(_F("Wifi client mode..."));
    //WiFi.persistent(true); //breaks stuff

    wifiBeginStrongest(heishamonSettings->wifi_ssid, heishamonSettings->wifi_password);
  }
  else {
    if (heishamonSettings->hotspot) {
      log_message(_F("Wifi hotspot mode..."));
      WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
      WiFi.softAP(_F("HeishaMon-Setup"));
    }
  }

  if (heishamonSettings->wifi_hostname[0] == '\0') {
    //Set hostname on wifi rather than ESP_xxxxx
    WiFi.hostname(_F("HeishaMon"));
  } else {
    WiFi.hostname(heishamonSettings->wifi_hostname);
  }
#elif defined(ESP32)
  //WiFi.setTxPower(WIFI_POWER_8_5dBm); //fix for bad chips
  WiFi.setSleep(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPdisconnect(true); 
  delay(100);  // must delay to avoid error 
  WiFi.disconnect(true); 
  //sethostname on ESP32 before wifi.begin
  if (heishamonSettings->wifi_hostname[0] == '\0') {
    //Set hostname on wifi rather than ESP_xxxxx
    WiFi.setHostname("HeishaMon");
  } else {
    WiFi.setHostname(heishamonSettings->wifi_hostname);
  }
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN); //select best AP with same SSID
  if (heishamonSettings->wifi_ssid[0] != '\0') {
     log_message(_F("Wifi client mode..."));
    if (heishamonSettings->wifi_password[0] == '\0') {
        WiFi.begin(heishamonSettings->wifi_ssid);
      } else {
        WiFi.begin(heishamonSettings->wifi_ssid, heishamonSettings->wifi_password);
      }
  }
  else {
    if (heishamonSettings->hotspot) {
      log_message(_F("Wifi hotspot mode..."));
      WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0)); 
      WiFi.softAP("HeishaMon-Setup");
    }
  }


#endif
}

int handleFactoryReset(struct webserver_t *client) {
  switch (client->content) {
    case 0: {
        webserver_send(client, 200, (char *)"text/html", 0);
        webserver_send_content_P(client, webHeader, strlen_P(webHeader));
        webserver_send_content_P(client, webCSS, strlen_P(webCSS));
        webserver_send_content_P(client, refreshMeta, strlen_P(refreshMeta));
      } break;
    case 1: {
        sendBodyStart(client);
        webserver_send_content_P(client, webBodyRebootWarning, strlen_P(webBodyRebootWarning));
        webserver_send_content_P(client, menuJS, strlen_P(menuJS));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      } break;
    case 2: {
        timerqueue_insert(1, 0, -1); // Start reboot sequence
      } break;
  }

  return 0;
}

// ---- Login for the web interface and the HTTP API ---------------------------------------------------
// The web server runs actions while it reads the URL and its arguments, before the request headers
// arrive, so a cookie or an Authorization header comes too late. The login is therefore bound to the
// address of the client: a successful POST /login opens a session for that address, which ends after
// WEB_SESSION_MS without a request or with /logout. Addresses in the setting "web_trusted" need no
// login (integrations and scripts). This keeps other devices in the network out; it does not protect
// against a device that reads or redirects the network traffic (no HTTPS here).
#define WEB_SESSIONS 4
#define WEB_SESSION_MS 1800000UL
#define WEB_LOGIN_FAILS 5
#define WEB_LOGIN_LOCK_MS 60000UL

static struct {
  uint32_t ip;
  unsigned long seen;
  bool used;
} webSessions[WEB_SESSIONS];
static uint8_t webLoginFails = 0;
static unsigned long webLoginLastFail = 0;

static bool webAuthTrusted(uint32_t ip, settingsStruct *heishamonSettings) {
  char list[sizeof(heishamonSettings->webTrusted)];
  strlcpy(list, heishamonSettings->webTrusted, sizeof(list));
  char *save = NULL;
  for (char *token = strtok_r(list, ", ", &save); token != NULL; token = strtok_r(NULL, ", ", &save)) {
    IPAddress address;
    if (address.fromString(token) && (uint32_t)address == ip) return true;
  }
  return false;
}

// trustedMayPass: the request is one that an address without login may make (read data, send commands,
// reboot, upload firmware). Settings and rules always need a session.
bool webAuthAllowed(uint32_t ip, bool trustedMayPass, settingsStruct *heishamonSettings) {
  if (!heishamonSettings->webLogin) return true;
  if (trustedMayPass && webAuthTrusted(ip, heishamonSettings)) return true;
  for (uint8_t i = 0; i < WEB_SESSIONS; i++) {
    if (!webSessions[i].used || webSessions[i].ip != ip) continue;
    if ((unsigned long)(millis() - webSessions[i].seen) >= WEB_SESSION_MS) {
      webSessions[i].used = false;
      return false;
    }
    webSessions[i].seen = millis();
    return true;
  }
  return false;
}

// compares without stopping at the first different character, so the time does not tell how much of the password was right
static bool webAuthEqual(const char *given, size_t length, const char *expected, size_t expectedLength) {
  uint8_t diff = (length != expectedLength) ? 1 : 0;
  for (size_t i = 0; i < length; i++) diff |= (uint8_t)given[i] ^ (uint8_t)expected[i % expectedLength];
  return diff == 0;
}

// The current web password, asked for again before it is changed or the login is switched off.
// Wrong ones count for the same lock as wrong logins.
bool webPasswordMatches(const char *password, settingsStruct *heishamonSettings) {
  if (webLoginFails >= WEB_LOGIN_FAILS) {
    if ((unsigned long)(millis() - webLoginLastFail) < WEB_LOGIN_LOCK_MS) return false;
    webLoginFails = 0;
  }
  const size_t expected = strlen(heishamonSettings->webPassword);
  if (password == NULL || expected == 0 || !webAuthEqual(password, strlen(password), heishamonSettings->webPassword, expected)) {
    webLoginFails++;
    webLoginLastFail = millis();
    return false;
  }
  webLoginFails = 0;
  return true;
}

// Firmware upload with the login on: the update password has to come with the upload, whoever sends it.
// Wrong passwords count for the same lock as wrong logins.
bool webUpdatePassword(const char *password, size_t length, settingsStruct *heishamonSettings) {
  if (webLoginFails >= WEB_LOGIN_FAILS) {
    if ((unsigned long)(millis() - webLoginLastFail) < WEB_LOGIN_LOCK_MS) return false;
    webLoginFails = 0;
  }
  const size_t expected = strlen(heishamonSettings->ota_password);
  if (password == NULL || expected == 0 || !webAuthEqual(password, length, heishamonSettings->ota_password, expected)) {
    webLoginFails++;
    webLoginLastFail = millis();
    return false;
  }
  webLoginFails = 0;
  return true;
}

bool webAuthLogin(uint32_t ip, const char *password, size_t length, settingsStruct *heishamonSettings) {
  if (webLoginFails >= WEB_LOGIN_FAILS) {
    if ((unsigned long)(millis() - webLoginLastFail) < WEB_LOGIN_LOCK_MS) return false; // too many wrong passwords: wait
    webLoginFails = 0;
  }
  const size_t expected = strlen(heishamonSettings->webPassword);
  if (password == NULL || expected == 0 || !webAuthEqual(password, length, heishamonSettings->webPassword, expected)) {
    webLoginFails++;
    webLoginLastFail = millis();
    return false;
  }
  webLoginFails = 0;
  uint8_t slot = 0;
  unsigned long oldest = 0;
  for (uint8_t i = 0; i < WEB_SESSIONS; i++) {
    if (webSessions[i].used && webSessions[i].ip == ip) { slot = i; break; }
    const unsigned long age = webSessions[i].used ? (unsigned long)(millis() - webSessions[i].seen) : 0xFFFFFFFFUL;
    if (age >= oldest) { oldest = age; slot = i; } // a free slot, otherwise the session that was idle longest
  }
  webSessions[slot].ip = ip;
  webSessions[slot].seen = millis();
  webSessions[slot].used = true;
  return true;
}

void webAuthLogout(uint32_t ip) {
  for (uint8_t i = 0; i < WEB_SESSIONS; i++) {
    if (webSessions[i].used && webSessions[i].ip == ip) webSessions[i].used = false;
  }
}

int handleLogin(struct webserver_t *client, bool failed) {
  switch (client->content) {
    case 0: {
        webserver_send(client, failed ? 403 : 200, (char *)"text/html", 0);
        webserver_send_content_P(client, webHeader, strlen_P(webHeader));
        webserver_send_content_P(client, webCSS, strlen_P(webCSS));
      } break;
    case 1: {
        webserver_send_content_P(client, webBodyLogin1, strlen_P(webBodyLogin1));
        if (failed) webserver_send_content_P(client, webBodyLoginFailed, strlen_P(webBodyLoginFailed));
        webserver_send_content_P(client, webBodyLogin2, strlen_P(webBodyLogin2));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      } break;
  }
  return 0;
}

// The page "Secure this device": sets the web password (asked twice) and switches the login on in one
// step. Offered in the menu and at first setup; nothing changes until it is saved.
int handleSecure(struct webserver_t *client, uint8_t failed) {
  switch (client->content) {
    case 0: {
        webserver_send(client, 200, (char *)"text/html", 0);
        webserver_send_content_P(client, webHeader, strlen_P(webHeader));
        webserver_send_content_P(client, webCSS, strlen_P(webCSS));
      } break;
    case 1: {
        webserver_send_content_P(client, webBodySecure1, strlen_P(webBodySecure1));
        if (failed == 1) webserver_send_content_P(client, webBodySecureFailed, strlen_P(webBodySecureFailed));
        webserver_send_content_P(client, webBodySecure2, strlen_P(webBodySecure2));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      } break;
  }
  return 0;
}

// Saves what the page above posted (collected by cacheSettings). Only the login settings are touched.
// The browser that set the password is logged in right away.
// Returns 0 when saved, 1 when the two entries differ, 2 when a web password already exists.
uint8_t saveWebLogin(struct webserver_t *client, uint32_t ip, settingsStruct *heishamonSettings) {
  String password, repeat, trusted;
  bool hasRepeat = false;
  while (client->userdata) {
    struct websettings_t *tmp = (struct websettings_t *)client->userdata;
    client->userdata = tmp->next;
    if (strcmp(tmp->name.c_str(), "new_web_password") == 0) {
      password = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "repeat_web_password") == 0) {
      repeat = tmp->value;
      hasRepeat = true;
    } else if (strcmp(tmp->name.c_str(), "web_trusted") == 0) {
      trusted = tmp->value;
    }
    delete tmp;
  }
  if (heishamonSettings->webPassword[0] != 0) {
    return 2; // a web password exists: it is changed on the settings page, with the current one
  }
  if (password.length() == 0 || password.length() >= sizeof(heishamonSettings->webPassword) || !hasRepeat || password != repeat) {
    return 1;
  }
  strlcpy(heishamonSettings->webPassword, password.c_str(), sizeof(heishamonSettings->webPassword));
  if (trusted.length() > 0) strlcpy(heishamonSettings->webTrusted, trusted.c_str(), sizeof(heishamonSettings->webTrusted));
  heishamonSettings->webLogin = true;
  JsonDocument jsonDoc;
  settingsToJson(jsonDoc, heishamonSettings);
  saveJsonToFile(jsonDoc, "/config.json");
  log_message(_F("Web login switched on"));
  webAuthLogin(ip, password.c_str(), password.length(), heishamonSettings);
  return 0;
}

int handleReboot(struct webserver_t *client) {
  switch (client->content) {
    case 0: {
        webserver_send(client, 200, (char *)"text/html", 0);
        webserver_send_content_P(client, webHeader, strlen_P(webHeader));
        webserver_send_content_P(client, webCSS, strlen_P(webCSS));
        webserver_send_content_P(client, refreshMeta, strlen_P(refreshMeta));
      } break;
    case 1: {
        sendBodyStart(client);
        webserver_send_content_P(client, webBodyRebootWarning, strlen_P(webBodyRebootWarning));
        webserver_send_content_P(client, menuJS, strlen_P(menuJS));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      } break;
    case 2: {
        timerqueue_insert(5, 0, -2); // Start reboot sequence
      } break;
  }

  return 0;
}

void settingsToJson(JsonDocument &jsonDoc, settingsStruct *heishamonSettings) {
  //set jsonDoc with current settings
  jsonDoc[F("wifi_hostname")] = heishamonSettings->wifi_hostname;
  jsonDoc[F("description")] = heishamonSettings->description;
  jsonDoc[F("wifi_password")] = heishamonSettings->wifi_password;
  jsonDoc[F("wifi_ssid")] = heishamonSettings->wifi_ssid;
  jsonDoc[F("ota_password")] = heishamonSettings->ota_password;
  jsonDoc[F("mqtt_topic_base")] = heishamonSettings->mqtt_topic_base;
  jsonDoc[F("mqtt_server")] = heishamonSettings->mqtt_server;
  jsonDoc[F("mqtt_port")] = heishamonSettings->mqtt_port;
  jsonDoc[F("mqtt_username")] = heishamonSettings->mqtt_username;
  jsonDoc[F("mqtt_password")] = heishamonSettings->mqtt_password;
  jsonDoc[F("ntp_servers")] = heishamonSettings->ntp_servers;
  jsonDoc[F("web_login")] = heishamonSettings->webLogin ? "enabled" : "disabled";
  jsonDoc[F("web_password")] = heishamonSettings->webPassword;
  jsonDoc[F("web_trusted")] = heishamonSettings->webTrusted;
  jsonDoc[F("timezone")] = heishamonSettings->timezone;
#ifdef TLS_SUPPORT
  if (heishamonSettings->mqtt_tls_enabled) {
    jsonDoc[F("mqtt_tls_enabled")] = "enabled";
  } else {
    jsonDoc[F("mqtt_tls_enabled")] = "disabled";
  }
#endif
  if (heishamonSettings->use_1wire) {
    jsonDoc[F("use_1wire")] = "enabled";
  } else {
    jsonDoc[F("use_1wire")] = "disabled";
  }
  if (heishamonSettings->use_s0) {
    jsonDoc[F("use_s0")] = "enabled";
  } else {
    jsonDoc[F("use_s0")] = "disabled";
  }
  if (heishamonSettings->hotspot) {
    jsonDoc[F("hotspot")] = "enabled";
  } else {
    jsonDoc[F("hotspot")] = "disabled";
  }
  if (heishamonSettings->listenonly) {
    jsonDoc[F("listenonly")] = "enabled";
  } else {
    jsonDoc[F("listenonly")] = "disabled";
  }
  if (heishamonSettings->rules_mqtt_events) {
    jsonDoc[F("rules_mqtt_events")] = "enabled";
  } else {
    jsonDoc[F("rules_mqtt_events")] = "disabled";
  }
  if (heishamonSettings->force_rules) {
    jsonDoc[F("force_rules")] = "enabled";
  } else {
    jsonDoc[F("force_rules")] = "disabled";
  }
  if (heishamonSettings->logMqtt) {
    jsonDoc[F("logMqtt")] = "enabled";
  } else {
    jsonDoc[F("logMqtt")] = "disabled";
  }
  if (heishamonSettings->logHexdump) {
    jsonDoc[F("logHexdump")] = "enabled";
  } else {
    jsonDoc[F("logHexdump")] = "disabled";
  }
  if (heishamonSettings->logSerial1) {
    jsonDoc[F("logSerial1")] = "enabled";
  } else {
    jsonDoc[F("logSerial1")] = "disabled";
  }
  if (heishamonSettings->optionalPCB) {
    jsonDoc[F("optionalPCB")] = "enabled";
  } else {
    jsonDoc[F("optionalPCB")] = "disabled";
  }
  if (heishamonSettings->opentherm) {
    jsonDoc[F("opentherm")] = "enabled";
  } else {
    jsonDoc[F("opentherm")] = "disabled";
  }
  for (int g = 1; g < NUMBER_OF_TOPIC_GROUPS; g++) {
    char key[sizeof(topicGroupKeys[0])];
    strcpy_P(key, topicGroupKeys[g]);
    jsonDoc[key] = ((heishamonSettings->topicGroups >> g) & 1) ? "enabled" : "disabled";
  }
#ifdef ESP32  
  if (heishamonSettings->proxy) {
    jsonDoc[F("proxy")] = "enabled";
  } else {
    jsonDoc[F("proxy")] = "disabled";
  }
  jsonDoc[F("proxyBlockWrites")] = heishamonSettings->proxyBlockWrites ? "enabled" : "disabled";
  if (heishamonSettings->ethernet) {
    jsonDoc[F("ethernet")] = "enabled";
  } else {
    jsonDoc[F("ethernet")] = "disabled";
  }
  if (heishamonSettings->modbus) {
    jsonDoc[F("modbus")] = "enabled";
  } else {
    jsonDoc[F("modbus")] = "disabled";
  }
  if (heishamonSettings->modbusWrites) {
    jsonDoc[F("modbusWrites")] = "enabled";
  } else {
    jsonDoc[F("modbusWrites")] = "disabled";
  }
#endif 
  jsonDoc[F("waitTime")] = heishamonSettings->waitTime;
  jsonDoc[F("waitDallasTime")] = heishamonSettings->waitDallasTime;
  jsonDoc[F("dallasResolution")] = heishamonSettings->dallasResolution;
  jsonDoc[F("updateAllTime")] = heishamonSettings->updateAllTime;
  jsonDoc[F("updataAllDallasTime")] = heishamonSettings->updataAllDallasTime;
  jsonDoc[F("s0_1_ppkwh")] = heishamonSettings->s0Settings[0].ppkwh;
  jsonDoc[F("s0_1_interval")] = heishamonSettings->s0Settings[0].lowerPowerInterval;
  jsonDoc[F("s0_1_minpulsewidth")] = heishamonSettings->s0Settings[0].minimalPulseWidth;
  jsonDoc[F("s0_1_maxpulsewidth")] = heishamonSettings->s0Settings[0].maximalPulseWidth;
  jsonDoc[F("s0_2_ppkwh")] = heishamonSettings->s0Settings[1].ppkwh;
  jsonDoc[F("s0_2_interval")] = heishamonSettings->s0Settings[1].lowerPowerInterval;
  jsonDoc[F("s0_2_minpulsewidth")] = heishamonSettings->s0Settings[1].minimalPulseWidth;
  jsonDoc[F("s0_2_maxpulsewidth")] = heishamonSettings->s0Settings[1].maximalPulseWidth;
  for (int i = 0; i < NUMGPIO_USER; i++) {
    char key[16];
    snprintf(key, sizeof(key), "gpio_%d_mode", i + 1);
    jsonDoc[key] = heishamonSettings->gpioSettings.gpioUserMode[i];
  }
}

void saveJsonToFile(JsonDocument &jsonDoc, const char* filename) {
  if (LittleFS.begin()) {
    File configFile = LittleFS.open(filename, "w");
    if (configFile) {
      serializeJson(jsonDoc, configFile);
      configFile.close();
    }
  }
}

#ifdef TLS_SUPPORT
static bool processCAtmp_to_CAPEM(String &outMsg) {
  outMsg = "";
  File rf = LittleFS.open("/ca.tmp", "r");
  if (!rf) {
    outMsg = "Could not open /ca.tmp for reading";
    return false;
  }

  size_t sz = rf.size();
  if (sz == 0) {
    outMsg = "Upload is empty";
    rf.close();
    return false;
  }

  if (sz > 6144) {
    outMsg = "Uploaded file too large (>6kB)";
    rf.close();
    return false;
  }

  std::string s;
  s.resize(sz);
  size_t n = rf.readBytes(&s[0], sz);
  rf.close();
  s.resize(n);

  // BEGIN/END check
  const char *BEGIN_TAG = "-----BEGIN CERTIFICATE-----";
  const char *END_TAG   = "-----END CERTIFICATE-----";
  size_t b = s.find(BEGIN_TAG);
  size_t e = s.find(END_TAG);

  if (b == std::string::npos || e == std::string::npos) {
    outMsg = "Uploaded certificate missing BEGIN/END";
    return false;
  }
  e += strlen(END_TAG);


  std::string cert = s.substr(b, e - b);
  if (!cert.empty() && cert.back() != '\n') cert.push_back('\n');

  if (cert.size() > 4096) {
    outMsg = "Certificate too large (>4kB)";
    log_message(_F("[WARN] Certificate >4kB – discarding."));
    return false;
  }

  // Character check (PEM/Base64 + CR/LF/Space)
  for (char c : cert) {
    unsigned char uc = (unsigned char)c;
    if (!(isalnum(uc) || c=='+'||c=='/'||c=='='||c=='\n'||c=='\r'||c==' '||c=='-')) {
      outMsg = "Certificate contains invalid characters";
      log_message(_F("[ERROR] Invalid character in certificate"));
      return false;
    }
  }

  File wf = LittleFS.open("/ca.pem.new", "w");
  if (!wf) {
    outMsg = "Could not open /ca.pem.new for writing";
    return false;
  }
  size_t w = wf.write((const uint8_t*)cert.data(), cert.size());
  wf.close();
  if (w != cert.size()) {
    outMsg = "Write to /ca.pem.new incomplete";
    log_message(_F("[ERROR] Failed to write complete certificate to /ca.pem.new."));
    LittleFS.remove("/ca.pem.new");
    return false;
  }

  LittleFS.remove("/ca.pem");
  LittleFS.rename("/ca.pem.new", "/ca.pem");
  LittleFS.remove("/ca.tmp");

  log_message(_F("[INFO] CA certificate stored as /ca.pem"));
  outMsg = "CA certificate stored in filesystem";
  return true;
}
#endif

bool passwordWasChanged(const char *returned) {
    for (size_t i = 0; i < strlen(returned); i++) {
        if (returned[i] != '*') return true;
    }
    return false;
}

static bool settingsWrongWebPassword = false; // the last save was refused for the web login, not for the update password

int saveSettings(struct webserver_t *client, settingsStruct *heishamonSettings) {
  const char *wifi_ssid = NULL;
  const char *wifi_password = NULL;
  const char *mqtt_password = NULL;
  const char *new_ota_password = NULL;
  const char *current_ota_password = NULL;
  const char *new_web_password = NULL;
  const char *repeat_web_password = NULL;
  const char *current_web_password = NULL;

  bool reconnectWiFi = false;
  bool wrongPassword = false;
  JsonDocument jsonDoc;

  settingsToJson(jsonDoc, heishamonSettings); //stores current settings in a json document

  jsonDoc[F("force_rules")] = String("disabled");
  jsonDoc[F("rules_mqtt_events")] = String("disabled");
  jsonDoc[F("hotspot")] = String("disabled");
  jsonDoc[F("web_login")] = String("disabled");
  jsonDoc[F("listenonly")] = String("disabled");
  jsonDoc[F("logMqtt")] = String("disabled");
  jsonDoc[F("logHexdump")] = String("disabled");
  jsonDoc[F("logSerial1")] = String("disabled");
  jsonDoc[F("optionalPCB")] = String("disabled");
  jsonDoc[F("opentherm")] = String("disabled");
  for (int g = 1; g < NUMBER_OF_TOPIC_GROUPS; g++) {
    char key[sizeof(topicGroupKeys[0])];
    strcpy_P(key, topicGroupKeys[g]);
    jsonDoc[key] = String("disabled"); //unchecked checkboxes are not posted
  }

#ifdef ESP32  
  jsonDoc[F("proxy")] = String("disabled");
  jsonDoc[F("proxyBlockWrites")] = String("disabled");
  jsonDoc[F("ethernet")] = String("disabled");
  jsonDoc[F("modbus")] = String("disabled");
  jsonDoc[F("modbusWrites")] = String("disabled");
#endif  
#ifdef TLS_SUPPORT
  jsonDoc[F("mqtt_tls_enabled")] = String("disabled");
#endif

  jsonDoc[F("use_1wire")] = String("disabled");
  jsonDoc[F("use_s0")] = String("disabled");

  struct websettings_t *tmp = (struct websettings_t *)client->userdata;
  while (tmp) {
    if (strcmp(tmp->name.c_str(), "wifi_hostname") == 0) {
      jsonDoc[F("wifi_hostname")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "description") == 0) {
      jsonDoc[F("description")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "mqtt_topic_base") == 0) {
      jsonDoc[F("mqtt_topic_base")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "mqtt_server") == 0) {
      jsonDoc[F("mqtt_server")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "mqtt_port") == 0) {
      jsonDoc[F("mqtt_port")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "mqtt_username") == 0) {
      jsonDoc[F("mqtt_username")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "mqtt_password") == 0) {
      mqtt_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "use_1wire") == 0) {
      jsonDoc[F("use_1wire")] = tmp->value;
#ifdef TLS_SUPPORT
    } else if (strcmp(tmp->name.c_str(), "mqtt_tls_enabled") == 0) {
    jsonDoc[F("mqtt_tls_enabled")] = tmp->value;
#endif
    } else if (strcmp(tmp->name.c_str(), "use_s0") == 0) {
      jsonDoc[F("use_s0")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "hotspot") == 0) {
      jsonDoc[F("hotspot")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "listenonly") == 0) {
      jsonDoc[F("listenonly")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "force_rules") == 0) {
      jsonDoc[F("force_rules")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "rules_mqtt_events") == 0) {
      jsonDoc[F("rules_mqtt_events")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "logMqtt") == 0) {
      jsonDoc[F("logMqtt")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "logHexdump") == 0) {
      jsonDoc[F("logHexdump")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "logSerial1") == 0) {
      jsonDoc[F("logSerial1")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "optionalPCB") == 0) {
      jsonDoc[F("optionalPCB")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "opentherm") == 0) {
      jsonDoc[F("opentherm")] = tmp->value;
#ifdef ESP32      
    } else if (strcmp(tmp->name.c_str(), "proxy") == 0) {
      jsonDoc[F("proxy")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "proxyBlockWrites") == 0) {
      jsonDoc[F("proxyBlockWrites")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "ethernet") == 0) {
      jsonDoc[F("ethernet")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "modbus") == 0) {
      jsonDoc[F("modbus")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "modbusWrites") == 0) {
      jsonDoc[F("modbusWrites")] = tmp->value;
#endif      
    } else if (strcmp(tmp->name.c_str(), "ntp_servers") == 0) {
      jsonDoc[F("ntp_servers")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "web_login") == 0) {
      jsonDoc[F("web_login")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "web_trusted") == 0) {
      jsonDoc[F("web_trusted")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "new_web_password") == 0) {
      new_web_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "repeat_web_password") == 0) {
      repeat_web_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "current_web_password") == 0) {
      current_web_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "timezone") == 0) {
      jsonDoc[F("timezone")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "waitTime") == 0) {
      jsonDoc[F("waitTime")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "waitDallasTime") == 0) {
      jsonDoc[F("waitDallasTime")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "updateAllTime") == 0) {
      jsonDoc[F("updateAllTime")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "dallasResolution") == 0) {
      jsonDoc[F("dallasResolution")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "updataAllDallasTime") == 0) {
      jsonDoc[F("updataAllDallasTime")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "wifi_ssid") == 0) {
      wifi_ssid = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "wifi_password") == 0) {
      wifi_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "new_ota_password") == 0) {
      new_ota_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "current_ota_password") == 0) {
      current_ota_password = tmp->value.c_str();
    } else if (strcmp(tmp->name.c_str(), "s0_1_ppkwh") == 0) {
      jsonDoc[F("s0_1_ppkwh")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_1_interval") == 0) {
      jsonDoc[F("s0_1_interval")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_1_minpulsewidth") == 0) {
      jsonDoc[F("s0_1_minpulsewidth")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_1_maxpulsewidth") == 0) {
      jsonDoc[F("s0_1_maxpulsewidth")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_2_ppkwh") == 0) {
      jsonDoc[F("s0_2_ppkwh")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_2_ppkwh") == 0) {
      jsonDoc[F("s0_2_ppkwh")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_2_interval") == 0) {
      jsonDoc[F("s0_2_interval")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_2_minpulsewidth") == 0) {
      jsonDoc[F("s0_2_minpulsewidth")] = tmp->value;
    } else if (strcmp(tmp->name.c_str(), "s0_2_maxpulsewidth") == 0) {
      jsonDoc[F("s0_2_maxpulsewidth")] = tmp->value;
    } else if (strncmp(tmp->name.c_str(), "topics_", 7) == 0) {
      for (int g = 1; g < NUMBER_OF_TOPIC_GROUPS; g++) {
        if (strcmp_P(tmp->name.c_str(), topicGroupKeys[g]) == 0) {
          jsonDoc[tmp->name] = tmp->value;
          break;
        }
      }
    } else {
      // Handle gpio_N_mode keys dynamically
      for (int i = 0; i < NUMGPIO_USER; i++) {
        char key[16];
        snprintf(key, sizeof(key), "gpio_%d_mode", i + 1);
        if (strcmp(tmp->name.c_str(), key) == 0) {
          jsonDoc[key] = tmp->value;
          break;
        }
      }
    }
    tmp = tmp->next;
  }

  if (new_ota_password != NULL && strlen(new_ota_password) > 0 && current_ota_password != NULL && strlen(current_ota_password) > 0) {
    if (strcmp(heishamonSettings->ota_password, current_ota_password) == 0) {
      jsonDoc[F("ota_password")] = new_ota_password;
    } else {
      wrongPassword = true;
    }
  }
  // changing an existing web password or switching the login off needs the current web password
  settingsWrongWebPassword = false;
  if (heishamonSettings->webPassword[0] != 0 &&
      (jsonDoc[F("web_login")] != "enabled" || (new_web_password != NULL && strlen(new_web_password) > 0)) &&
      !webPasswordMatches(current_web_password, heishamonSettings)) {
    log_message(_F("Web login not changed: the current web password is missing or wrong"));
    jsonDoc[F("web_login")] = String("enabled");
    new_web_password = NULL;
    settingsWrongWebPassword = true;
    wrongPassword = true;
  }
  if (new_web_password != NULL && strlen(new_web_password) > 0) {
    // the page checks this too; a typo here would lock the user out
    if (repeat_web_password != NULL && strcmp(new_web_password, repeat_web_password) == 0) {
      jsonDoc[F("web_password")] = new_web_password;
    } else {
      log_message(_F("Web password not changed: the two entries are not the same"));
    }
  }
  if (jsonDoc[F("web_login")] != "enabled") {
    // switching the login off removes the web password; switching it on again asks for a new one
    jsonDoc[F("web_password")] = "";
  } else if (strlen(jsonDoc[F("web_password")] | "") == 0) {
    // a login without a password would lock everybody out: keep it off until a web password is set
    jsonDoc[F("web_login")] = String("disabled");
    log_message(_F("Login not enabled: set a web password first"));
  }

  if (wifi_ssid != NULL && strlen(wifi_ssid) > 0) {
    if (strcmp(jsonDoc[F("wifi_ssid")], wifi_ssid) != 0) reconnectWiFi = true;
    jsonDoc[F("wifi_ssid")] = wifi_ssid; 
  }

  if (wifi_password != NULL && passwordWasChanged(wifi_password)) {
    reconnectWiFi = true;
    jsonDoc[F("wifi_password")] = wifi_password;
  }

  if (mqtt_password != NULL && passwordWasChanged(mqtt_password) ) {
    jsonDoc[F("mqtt_password")] = mqtt_password;
  } else if (strcmp(jsonDoc[F("mqtt_server")] | "", heishamonSettings->mqtt_server) != 0) {
    jsonDoc[F("mqtt_password")] = ""; // never send the stored password to another server
  }

  saveJsonToFile(jsonDoc, "/config.json"); //save to config file
  loadSettings(heishamonSettings); //load config file to current settings

  while (client->userdata) {
    tmp = (struct websettings_t *)client->userdata;
    client->userdata = ((struct websettings_t *)(client->userdata))->next;
    delete tmp;
  }

  if (wrongPassword) {
    client->route = 111;
    return 0;
  }

  if (reconnectWiFi) {
    client->route = 112;
    return 0;
  }

  client->route = 113;
  return 0;
}

int cacheSettings(struct webserver_t *client, struct arguments_t * args) {
  struct websettings_t *tmp = (struct websettings_t *)client->userdata;
  while (tmp) {
    /*
        this part is useless as websettings is always NULL at start of a new POST
        it will only interrate over already POSTed args which are pushed on the list below
        we only need to find the tail of the list
        /

      if (strcmp(tmp->name.c_str(), (char *)args->name) == 0) {
        char *cpy = (char *)malloc(args->len + 1);
        memset(cpy, 0, args->len + 1);
        memcpy(cpy, args->value, args->len);
        tmp->value += cpy;
        free(cpy);
        break;
      }
    */
    tmp = tmp->next;
  }
  if (tmp == NULL) {
    websettings_t *node = new websettings_t;
    if (node == NULL) {
      Serial1.printf("Out of memory %s:#%d\n", __FUNCTION__, __LINE__);
      ESP.restart();
      exit(-1);
    }
    node->next = NULL;
    node->name += (char *)args->name;
    if (args->value != NULL) {
      char *cpy = (char *)malloc(args->len + 1);
      if (cpy == NULL) {
        Serial1.printf("Out of memory %s:#%d\n", __FUNCTION__, __LINE__);
        ESP.restart();
        exit(-1);
      }
      memset(cpy, 0, args->len + 1);
      strncpy(cpy, (char *)args->value, args->len);
      node->value += cpy;
      free(cpy);
    }

    node->next = (struct websettings_t *)client->userdata;
    client->userdata = node;
  }

  return 0;
}

int settingsNewPassword(struct webserver_t *client, settingsStruct *heishamonSettings) {
  switch (client->content) {
    case 0: {
        webserver_send(client, 200, (char *)"text/html", 0);
        webserver_send_content_P(client, webHeader, strlen_P(webHeader));
        webserver_send_content_P(client, webCSS, strlen_P(webCSS));
        sendBodyStart(client);
      } break;
    case 1: {
        if (settingsWrongWebPassword) {
          webserver_send_content_P(client, webBodySettingsWrongWebPassword, strlen_P(webBodySettingsWrongWebPassword));
        } else {
          webserver_send_content_P(client, webBodySettingsResetPasswordWarning, strlen_P(webBodySettingsResetPasswordWarning));
        }
      } break;
    case 2: {
        webserver_send_content_P(client, refreshMeta, strlen_P(refreshMeta));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      } break;
    case 3: {
        setupConditionals();
      } break;
  }

  return 0;
}

int settingsReconnectWifi(struct webserver_t *client, settingsStruct *heishamonSettings) {
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"text/html", 0);
    webserver_send_content_P(client, webHeader, strlen_P(webHeader));
    webserver_send_content_P(client, webCSS, strlen_P(webCSS));
    sendBodyStart(client);
  } else if (client->content == 2) {
    webserver_send_content_P(client, menuJS, strlen_P(menuJS));
    webserver_send_content_P(client, webBodySettingsNewWifiWarning, strlen_P(webBodySettingsNewWifiWarning));
    char meta[96];
    snprintf(meta, sizeof(meta), "<meta http-equiv='refresh' content='5; url=http://%s.local/' />",
             heishamonSettings->wifi_hostname[0] != '\0' ? heishamonSettings->wifi_hostname : "heishamon");
    webserver_send_content(client, meta, strlen(meta));
    webserver_send_content_P(client, webFooter, strlen_P(webFooter));
    timerqueue_insert(5, 0, -3); //handle wifi reconnect after 5 sec to make sure all above data is sent to client so no memory leak is introduced
  }

  return 0;
}

void maskPassword(const char *input, char *output) {
    size_t len = strlen(input);
    memset(output, '*', len);
    output[len] = '\0';
}

int getSettings(struct webserver_t *client, settingsStruct *heishamonSettings) {
    switch (client->content) {
    case 0: {
        JsonDocument jsonDoc;
        settingsToJson(jsonDoc, heishamonSettings); //stores current settings in a json document  
        //overwrite passwords with placeholder string
        char masked_wifi_password[PASSWORD_LENGTH];
        maskPassword(jsonDoc[F("wifi_password")], masked_wifi_password);
        jsonDoc[F("wifi_password")] = masked_wifi_password;
        char masked_mqtt_password[PASSWORD_LENGTH];
        maskPassword(jsonDoc[F("mqtt_password")], masked_mqtt_password);
        jsonDoc[F("mqtt_password")] = masked_mqtt_password;
        //the update password is never needed by the settings page (it has its own "current" and "new" fields)
        jsonDoc.remove(F("ota_password"));
        //same for the web password (the page only has a "new" field); the page only needs to know whether one is set
        jsonDoc.remove(F("web_password"));
        jsonDoc[F("web_password_set")] = (heishamonSettings->webPassword[0] != 0);
#ifdef TLS_SUPPORT
        jsonDoc[F("mqtt_ca_cert")] = LittleFS.exists("/ca.pem") ? F("CA certificate stored in filesystem") : F("No CA certificate found");
#endif   
        int size = measureJson(jsonDoc);
        char* buffer = (char*)malloc(size+1);
        if (buffer == nullptr) {
            //alloc failed
            log_message(_F("Failed to initialize buffer for getsettings serialize json"));
            return -1;
        }
        serializeJson(jsonDoc, buffer, size);
        webserver_send(client, 200, (char *)"application/json", 0);
        webserver_send_content(client, buffer, size);
        free(buffer);
      }  break;
    }
  return 0;
}

int handleSettings(struct webserver_t *client) {
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"text/html", 0);
    webserver_send_content_P(client, webHeader, strlen_P(webHeader));
    webserver_send_content_P(client, webCSS, strlen_P(webCSS));
    sendBodyStart(client);
  } else if (client->content == 1) {
    webserver_send_content_P(client, settingsForm1, strlen_P(settingsForm1));
    webserver_send_content_P(client, tzDataOptions, strlen_P(tzDataOptions));
  } else if (client->content == 2) {
    webserver_send_content_P(client, settingsForm2, strlen_P(settingsForm2));
    webserver_send_content_P(client, menuJS, strlen_P(menuJS));
    webserver_send_content_P(client, settingsJS, strlen_P(settingsJS));
#ifdef TLS_SUPPORT
    webserver_send_content_P(client, caUploadJS, strlen_P(caUploadJS));
#endif
    webserver_send_content_P(client, populategetsettingsJS, strlen_P(populategetsettingsJS));
  } else if (client->content == 3) {
    webserver_send_content_P(client, populatescanwifiJS, strlen_P(populatescanwifiJS));
    webserver_send_content_P(client, changewifissidJS, strlen_P(changewifissidJS));
    webserver_send_content_P(client, webFooter, strlen_P(webFooter));
  }

  return 0;
}

#ifdef TLS_SUPPORT
int handleCACert(struct webserver_t *client) {
  static String s_resp; 
  if (client->content == 0) {
    String msg;
    bool ok = processCAtmp_to_CAPEM(msg); 
    
    if (ok) {
      s_resp = "CA upload success: " + msg;
    } else {
      s_resp = "CA upload failed: " + msg;
    }

    webserver_send(client, 200, (char*)"text/plain", s_resp.length());
    return 0;
  }

  if (client->content == 1) {
    if (s_resp.length() > 0) {
      webserver_send_content(client, (char*)s_resp.c_str(), s_resp.length());
    }
    s_resp = "";
    return 0;
  }

  return 0;
}
#endif

int handleWifiScan(struct webserver_t *client) {
#if defined(ESP32) 
  //first get result from previous scan
  int numSSID = WiFi.scanComplete();
  if (numSSID > 0) { 
    getWifiScanResults(numSSID);
  }
#endif
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"application/json", 0);
    if (wifiScanJson.length() > 0) {
      webserver_send_content(client, (char *)wifiScanJson.c_str(), wifiScanJson.length());
    } else {
      webserver_send_content_P(client, PSTR("[]"), 2);
    }

  }
  //initatie a new async scan for next try
#if defined(ESP8266)
  WiFi.scanNetworksAsync(getWifiScanResults);
#elif defined(ESP32)
  WiFi.scanNetworks(true);
#endif
  return 0;
}

int handleDebug(struct webserver_t *client, char *hex, byte hex_len) {
  {
#define LOGHEXBYTESPERLINE 32
    char log_msg[254];
    for (int i = 0; i < hex_len; i += LOGHEXBYTESPERLINE) {
      char buffer [(LOGHEXBYTESPERLINE * 3) + 1];
      buffer[LOGHEXBYTESPERLINE * 3] = '\0';
      for (int j = 0; ((j < LOGHEXBYTESPERLINE) && ((i + j) < hex_len)); j++) {
        sprintf(&buffer[3 * j], PSTR("%02X "), hex[i + j]);
      }
      uint8_t len = sprintf_P(log_msg, PSTR("[%03d]: %s\n"), i, buffer);
      webserver_send_content(client, log_msg, len);
    }
  }
  return 0;
}


#ifdef ESP32
int handleModbus(struct webserver_t *client) {
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"text/html", 0);
    webserver_send_content_P(client, webHeader, strlen_P(webHeader));
    webserver_send_content_P(client, webCSS, strlen_P(webCSS));
    sendBodyStart(client);
    webserver_send_content_P(client, webModbusStart, strlen_P(webModbusStart));
  } else {
    String row;
    if (HeishaModbusServer::registerRow(client->content - 1, row)) {
      webserver_send_content(client, const_cast<char *>(row.c_str()), row.length());
    } else {
      // Send the footer once; the following empty callback ends chunked output.
      String previous;
      if (client->content == 1 || HeishaModbusServer::registerRow(client->content - 2, previous)) {
        webserver_send_content_P(client, webModbusEnd, strlen_P(webModbusEnd));
        webserver_send_content_P(client, menuJS, strlen_P(menuJS));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      }
    }
  }
  return 0;
}
#endif

int handleRoot(struct webserver_t *client, float readpercentage, int mqttReconnects, settingsStruct *heishamonSettings) {
  switch (client->content) {
    case 0: {
        webserver_send(client, 200, (char *)"text/html", 0);
        webserver_send_content_P(client, webHeader, strlen_P(webHeader));
        webserver_send_content_P(client, webCSS, strlen_P(webCSS));
        sendBodyStart(client);
        webserver_send_content_P(client, webBodyRoot1, strlen_P(webBodyRoot1));
      } break;
    case 1: {
        if (!heishamonSettings->webLogin) {
          webserver_send_content_P(client, webBodyRootLoginOff, strlen_P(webBodyRootLoginOff));
        }
        webserver_send_content_P(client, webTabnavOpen, strlen_P(webTabnavOpen));
        if (heishamonSettings->use_1wire) {
          webserver_send_content_P(client, webBodyRootDallasTab, strlen_P(webBodyRootDallasTab));
        }
        if (heishamonSettings->use_s0) {
          webserver_send_content_P(client, webBodyRootS0Tab, strlen_P(webBodyRootS0Tab));
        }
        if (heishamonSettings->opentherm) {
          webserver_send_content_P(client, webBodyRootOpenthermTab, strlen_P(webBodyRootOpenthermTab));
        }
        if (!extraGPIOBlockedByListenOnly(heishamonSettings->listenonly)) {
          webserver_send_content_P(client, webBodyRootGpioTab, strlen_P(webBodyRootGpioTab));
        }
        webserver_send_content_P(client, webTabnavClose, strlen_P(webTabnavClose));
        if (heishamonSettings->listenonly) {
          webserver_send_content_P(client, webBodyRootStatusListenOnly, strlen_P(webBodyRootStatusListenOnly));
        }
        webserver_send_content_P(client, webBodyEndDiv, strlen_P(webBodyEndDiv));
      } break;
    case 2: {
        webserver_send_content_P(client, webBodyRootHeatpumpValues, strlen_P(webBodyRootHeatpumpValues));
        if (heishamonSettings->use_1wire) {
          webserver_send_content_P(client, webBodyRootDallasValues, strlen_P(webBodyRootDallasValues));
        }
        if (heishamonSettings->opentherm) {
          webserver_send_content_P(client, webBodyRootOpenthermValues, strlen_P(webBodyRootOpenthermValues));
        }        
        if (heishamonSettings->use_s0) {
          webserver_send_content_P(client, webBodyRootS0Values, strlen_P(webBodyRootS0Values));
        }
        if (!extraGPIOBlockedByListenOnly(heishamonSettings->listenonly)) {
          webserver_send_content_P(client, webBodyRootGpioValues, strlen_P(webBodyRootGpioValues));
        }
      } break;
    case 3: {
        webserver_send_content_P(client, webBodyRootConsole, strlen_P(webBodyRootConsole));
      } break;
    case 4: {
        webserver_send_content_P(client, menuJS, strlen_P(menuJS));
      } break;
    case 5: {
        webserver_send_content_P(client, refreshJS, strlen_P(refreshJS));
        webserver_send_content_P(client, consoleTogglesJS, strlen_P(consoleTogglesJS));

      } break;
    case 6: {
        webserver_send_content_P(client, selectJS, strlen_P(selectJS));
        webserver_send_content_P(client, websocketJS, strlen_P(websocketJS));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      } break;
  }
  return 0;
}

/*
 * Single values from /json, one argument per request:
 *   /json?topic=<TOPn, XTOPn, OPTn or topic name>
 *   /json?opentherm=<name>   /json?1wire=<address or alias>   /json?s0=<1 or 2>   /json?gpio=<extra/N, N or relay/one|two>
 * The request is kept in client->userdata as ((kind << 8) | index) + 1, so no memory is
 * allocated; NULL means the full document.
 */
#define JSON_KIND_TOP       1
#define JSON_KIND_XTOP      2
#define JSON_KIND_OPT       3
#define JSON_KIND_OPENTHERM 5
#define JSON_KIND_1WIRE     6
#define JSON_KIND_S0        7
#define JSON_KIND_GPIO      8
#define JSON_KIND_MULTIPLE  0xFE
#define JSON_KIND_UNKNOWN   0xFF

#define JSON_REQUEST(kind, index) ((uint16_t)(((kind) << 8) | ((index) & 0xFF)))
// the index is 8 bits (and the list loops use uint8_t counters)
static_assert(NUMBER_OF_TOPICS <= 256, "topic numbers no longer fit in 8 bits, widen JSON_REQUEST and the /json loop counters");

// parse "<prefix><number>" (case-insensitive), returns -1 if it doesn't match
static int jsonTopicNumber(const char *token, const char *prefix, unsigned int count) {
  size_t len = strlen(prefix);
  if (strncasecmp(token, prefix, len) != 0 || token[len] == '\0') {
    return -1;
  }
  unsigned int nr = 0;
  for (const char *p = &token[len]; *p != '\0'; p++) {
    if (*p < '0' || *p > '9' || nr >= count) {
      return -1;
    }
    nr = nr * 10 + (*p - '0');
  }
  return nr < count ? (int)nr : -1;
}

// find a topic by name (case-insensitive) in a PROGMEM name table, -1 if none
template <size_t N>
static int jsonTopicName(const char *token, const char (*names)[N], unsigned int count) {
  for (unsigned int i = 0; i < count; i++) {
    if (strcasecmp_P(token, names[i]) == 0) {
      return i;
    }
  }
  return -1;
}

static uint16_t jsonTopicLookup(const char *token) {
  int nr;
  if ((nr = jsonTopicNumber(token, "XTOP", NUMBER_OF_TOPICS_EXTRA)) >= 0 || (nr = jsonTopicName(token, xtopics, NUMBER_OF_TOPICS_EXTRA)) >= 0) {
    return JSON_REQUEST(JSON_KIND_XTOP, nr);
  }
  if ((nr = jsonTopicNumber(token, "TOP", NUMBER_OF_TOPICS)) >= 0 || (nr = jsonTopicName(token, topics, NUMBER_OF_TOPICS)) >= 0) {
    return JSON_REQUEST(JSON_KIND_TOP, nr);
  }
  if ((nr = jsonTopicNumber(token, "OPT", NUMBER_OF_OPT_TOPICS)) >= 0 || (nr = jsonTopicName(token, optTopics, NUMBER_OF_OPT_TOPICS)) >= 0) {
    return JSON_REQUEST(JSON_KIND_OPT, nr);
  }
  return JSON_REQUEST(JSON_KIND_UNKNOWN, 0);
}

// called for each GET argument of /json; arguments other than the ones above are ignored
int handleJsonArgs(struct webserver_t *client, struct arguments_t *args, settingsStruct *heishamonSettings) {
  const char *name = (const char *)args->name;
  uint8_t kind;
  if (strcmp_P(name, PSTR("topic")) == 0) {
    kind = JSON_KIND_TOP;
  } else if (strcmp_P(name, PSTR("opentherm")) == 0) {
    kind = JSON_KIND_OPENTHERM;
  } else if (strcmp_P(name, PSTR("1wire")) == 0) {
    kind = JSON_KIND_1WIRE;
  } else if (strcmp_P(name, PSTR("s0")) == 0) {
    kind = JSON_KIND_S0;
  } else if (strcmp_P(name, PSTR("gpio")) == 0) {
    kind = JSON_KIND_GPIO;
  } else {
    return 0;
  }
  if (client->userdata != NULL) {
    client->userdata = (void *)(intptr_t)(JSON_REQUEST(JSON_KIND_MULTIPLE, 0) + 1);
    return 0;
  }

  char value[MAX_TOPIC_LEN];
  uint16_t len = (args->value == NULL) ? 0 : args->len;
  if (len >= sizeof(value)) {
    len = 0; // too long to be a valid name, reported as unknown
  }
  if (len > 0) {
    memcpy(value, args->value, len);
  }
  value[len] = '\0';

  uint16_t request = JSON_REQUEST(JSON_KIND_UNKNOWN, 0);
  int i = -1;
  switch (kind) {
    case JSON_KIND_TOP:
      request = jsonTopicLookup(value);
      break;
    case JSON_KIND_OPENTHERM:
      if (heishamonSettings->opentherm && (i = openthermJsonFind(value)) >= 0) request = JSON_REQUEST(kind, i);
      break;
    case JSON_KIND_1WIRE:
      if (heishamonSettings->use_1wire && (i = dallasJsonFind(value)) >= 0) request = JSON_REQUEST(kind, i);
      break;
    case JSON_KIND_S0:
      if (heishamonSettings->use_s0 && (i = jsonTopicNumber(value, "", NUM_S0_COUNTERS + 1)) >= 1) request = JSON_REQUEST(kind, i - 1);
      break;
    case JSON_KIND_GPIO:
      if ((i = gpioJsonFind(value, heishamonSettings->gpioSettings, heishamonSettings->opentherm, heishamonSettings->listenonly)) >= 0) request = JSON_REQUEST(kind, i);
      break;
  }
  client->userdata = (void *)(intptr_t)(request + 1);
  return 0;
}

// send one {"Topic":..,"Name":..,"Value":..,"Description":..} entry
static void sendJsonTopic(struct webserver_t *client, const char *prefix, uint8_t topic, const char *name, const String &dataValue, bool quoteValue, const char **description, bool noData) {
  webserver_send_content_P(client, PSTR("{\"Topic\":\""), 10);
  webserver_send_content_P(client, prefix, strlen_P(prefix));
  {
    char str[12];
    itoa(topic, str, 10);
    webserver_send_content(client, str, strlen(str));
  }
  webserver_send_content_P(client, PSTR("\",\"Name\":\""), 10);
  webserver_send_content_P(client, name, strlen_P(name));
  if (quoteValue) {
    webserver_send_content_P(client, PSTR("\",\"Value\":\""), 11);
  } else {
    webserver_send_content_P(client, PSTR("\",\"Value\":"), 10);
  }
  webserver_send_content(client, (char *)dataValue.c_str(), dataValue.length());
  if (quoteValue) {
    webserver_send_content_P(client, PSTR("\",\"Description\":\""), 17);
  } else {
    webserver_send_content_P(client, PSTR(",\"Description\":\""), 16);
  }

  int maxvalue = atoi(description[0]);
  int value = noData ? 0 : dataValue.toInt();
  if (maxvalue == 0) { //this takes the special case where the description is a real value description instead of a mode, so value should take first index (= 0 + 1)
    value = 0;
  }
  if ((value < 0) || ((maxvalue > 0) && (value >= maxvalue))) { // a mode value indexes description[1..maxvalue], more is past the end
    webserver_send_content_P(client, _unknown, strlen_P(_unknown));
  } else {
    webserver_send_content_P(client, description[value + 1], strlen_P(description[value + 1]));
  }
  webserver_send_content_P(client, PSTR("\"}"), 2);
}

static void sendJsonHeatpumpTopic(struct webserver_t *client, char* actData, uint8_t topic) {
  bool quoted = (topic == 44) || (topic == 92); //ERROR topic #44 and #92 are the only one to be a string value
  sendJsonTopic(client, PSTR("TOP"), topic, topics[topic], getDataValue(actData, topic), quoted, topicDescription[topic], actData[0] == '\0');
}

static void sendJsonExtraTopic(struct webserver_t *client, char* actDataExtra, uint8_t topic) {
  sendJsonTopic(client, PSTR("XTOP"), topic, xtopics[topic], getDataValueExtra(actDataExtra, topic), true, xtopicDescription[topic], actDataExtra[0] == '\0');
}

static void sendJsonOptTopic(struct webserver_t *client, char* actOptData, uint8_t topic) {
  sendJsonTopic(client, PSTR("OPT"), topic, optTopics[topic], getOptDataValue(actOptData, topic), true, opttopicDescription[topic], actOptData[0] == '\0');
}


static int handleJsonSingle(struct webserver_t *client, char* actData, char* actDataExtra, char* actOptData, settingsStruct *heishamonSettings, bool extraDataBlockAvailable) {
  uint16_t request = (uint16_t)((intptr_t)client->userdata - 1);
  uint8_t kind = request >> 8;
  uint8_t nr = request & 0xFF;
  if (client->content != 0) {
    return 0; // the single entry is sent in one go
  }
  // extra and optional topics only exist when that data is available
  if ((kind == JSON_KIND_XTOP && !extraDataBlockAvailable) || (kind == JSON_KIND_OPT && !heishamonSettings->optionalPCB)) {
    kind = JSON_KIND_UNKNOWN;
  }
  // the sensor may have been removed since the arguments were parsed
  if (kind == JSON_KIND_1WIRE && !dallasJsonKnown(nr)) {
    kind = JSON_KIND_UNKNOWN;
  }
  if (kind == JSON_KIND_MULTIPLE) {
    webserver_send(client, 400, (char *)"application/json", 0);
    webserver_send_content_P(client, PSTR("{\"error\":\"only one value per request\"}"), 38);
    return 0;
  }
  if (kind == JSON_KIND_UNKNOWN) {
    webserver_send(client, 404, (char *)"application/json", 0);
    webserver_send_content_P(client, PSTR("{\"error\":\"unknown value\"}"), 25);
    return 0;
  }
  // no datagram received yet (after boot or without a heat pump): don't report decoded zeros as a value
  if ((kind == JSON_KIND_TOP && actData[0] == '\0') || (kind == JSON_KIND_XTOP && actDataExtra[0] == '\0') || (kind == JSON_KIND_OPT && actOptData[0] == '\0')) {
    webserver_send(client, 503, (char *)"application/json", 0);
    webserver_send_content_P(client, PSTR("{\"error\":\"no data yet\"}"), 23);
    return 0;
  }
  webserver_send(client, 200, (char *)"application/json", 0);
  switch (kind) {
    case JSON_KIND_TOP: sendJsonHeatpumpTopic(client, actData, nr); break;
    case JSON_KIND_XTOP: sendJsonExtraTopic(client, actDataExtra, nr); break;
    case JSON_KIND_OPT: sendJsonOptTopic(client, actOptData, nr); break;
    case JSON_KIND_OPENTHERM: openthermJsonMember(client, nr); break;
    case JSON_KIND_1WIRE: dallasJsonSensor(client, nr); break;
    case JSON_KIND_S0: s0JsonSingle(client, nr); break;
    case JSON_KIND_GPIO: gpioJsonPin(client, nr, heishamonSettings->gpioSettings, heishamonSettings->mqtt_topic_base); break;
  }
  return 0;
}

int handleJsonOutput(struct webserver_t *client, char* actData, char* actDataExtra, char* actOptData, settingsStruct *heishamonSettings, bool extraDataBlockAvailable) {
  if (client->userdata != NULL) {
    return handleJsonSingle(client, actData, actDataExtra, actOptData, heishamonSettings, extraDataBlockAvailable);
  }
  int extraTopics = extraDataBlockAvailable ? NUMBER_OF_TOPICS_EXTRA : 0; //set to 0 if there is no datablock so we don't run json data for it
  int numOptTopics = heishamonSettings->optionalPCB ? NUMBER_OF_OPT_TOPICS : 0; //set to 0 if there is no optionalPCB emulation so we don't run json data for it
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"application/json", 0);
    webserver_send_content_P(client, PSTR("{\"heatpump\":["), 13);
  } else if ((client->content - 1) < NUMBER_OF_TOPICS) {
    // send at most 5 topics per webloop. Skip switched off topics here: a webloop that sends nothing ends
    // the response, so stop at the next enabled topic (or the end of the list), never after a disabled one.
    uint8_t sent = 0;
    uint8_t topic = client->content - 1;
    for (; topic < NUMBER_OF_TOPICS; topic++) {
      if (!topicEnabled(topic)) {
        continue;
      }
      if (sent == 5) {
        break;
      }
      if (topic > 0) { // TOP0 is always enabled, so it is always the first one
        webserver_send_content_P(client, PSTR(","), 1);
      }
      sendJsonHeatpumpTopic(client, actData, topic);
      sent++;
    }
    client->content = topic; // The webserver also increases by 1
  } else if ((client->content - NUMBER_OF_TOPICS - 1) < extraTopics) {
    if (client->content == NUMBER_OF_TOPICS + 1) {
      webserver_send_content_P(client, PSTR("],\"heatpump extra\":["), 20);
    }
    uint8_t maxTopics =  client->content - NUMBER_OF_TOPICS + 4; //limit the amount of topic sent per webloop
    for (uint8_t topic = (client->content - NUMBER_OF_TOPICS - 1); topic < extraTopics && topic < maxTopics ; topic++) {
      if (topic > 0) {
        webserver_send_content_P(client, PSTR(","), 1);
      }
      sendJsonExtraTopic(client, actDataExtra, topic);
      client->content++;
    }
    client->content--; // The webserver also increases by 1
  } else if ((client->content - NUMBER_OF_TOPICS - extraTopics - 1) < numOptTopics) {
    if (client->content == NUMBER_OF_TOPICS + extraTopics + 1) {
      webserver_send_content_P(client, PSTR("],\"heatpump optional\":["), 23);
    }
    uint8_t maxTopics =  client->content - NUMBER_OF_TOPICS - extraTopics + 4; //limit the amount of topic sent per webloop
    for (uint8_t topic = (client->content - NUMBER_OF_TOPICS - extraTopics - 1); topic < numOptTopics && topic < maxTopics ; topic++) {
      if (topic > 0) {
        webserver_send_content_P(client, PSTR(","), 1);
      }
      sendJsonOptTopic(client, actOptData, topic);
      client->content++;
    }
    client->content--; // The webserver also increases by 1
  } else if (client->content == (NUMBER_OF_TOPICS + extraTopics + numOptTopics + 1)) {
    webserver_send_content_P(client, PSTR("]"), 1);
    if (heishamonSettings->use_1wire) {
      webserver_send_content_P(client, PSTR(",\"1wire\":"), 9);
      dallasJsonOutput(client);
    }
    if (heishamonSettings->use_s0 ) {
      webserver_send_content_P(client, PSTR(",\"s0\":"), 6);
      s0JsonOutput(client);
    }
    if (heishamonSettings->opentherm) {
      webserver_send_content_P(client, PSTR(",\"opentherm\":"), 13);
      openthermJsonOutput(client);
    }
    webserver_send_content_P(client, PSTR(",\"gpio\":"), 8);
    gpioJsonOutput(client, heishamonSettings->gpioSettings, heishamonSettings->mqtt_topic_base, heishamonSettings->opentherm, heishamonSettings->listenonly);
    webserver_send_content_P(client, PSTR("}"), 1);
  }
  return 0;
}


// the rules are shown inside a html element, so < and & in a rule may not be read as html
static const char *htmlReplacement(char c) {
  if (c == '<') return "&lt;";
  if (c == '>') return "&gt;";
  if (c == '&') return "&amp;";
  return NULL;
}

static void sendRulesText(struct webserver_t *client, const char *content, uint16_t len) {
  uint16_t htmlLen = 0;
  for (uint16_t i = 0; i < len; i++) {
    const char *replacement = htmlReplacement(content[i]);
    htmlLen += replacement ? strlen(replacement) : 1;
  }
  char *html = (char *)malloc(htmlLen); // not on the stack, the ESP8266 has too little of it left here
  if (html == NULL) {
    ESP.restart(); // same as webserver_send_content() does without memory
    exit(-1);
  }
  uint16_t pos = 0;
  for (uint16_t i = 0; i < len; i++) {
    const char *replacement = htmlReplacement(content[i]);
    if (replacement) {
      memcpy(&html[pos], replacement, strlen(replacement));
      pos += strlen(replacement);
    } else {
      html[pos++] = content[i];
    }
  }
  webserver_send_content(client, html, htmlLen);
  free(html);
}

int showRules(struct webserver_t *client) {
  uint16_t len = 0, len1 = 0;

  if (client->content == 0) {
    webserver_send(client, 200, (char *)"text/html", 0);
    webserver_send_content_P(client, webHeader, strlen_P(webHeader));
    webserver_send_content_P(client, webCSS, strlen_P(webCSS));
    sendBodyStart(client);
    webserver_send_content_P(client, showRulesPage1, strlen_P(showRulesPage1));
    if (LittleFS.begin()) {
      client->userdata = new fs::File(LittleFS.open("/rules.txt", "r"));
    }
  } else if (client->userdata != NULL) {
#define BUFFER_SIZE 128
    File *f = (File *)client->userdata;
    char content[BUFFER_SIZE];
    memset(content, 0, BUFFER_SIZE);
    if (f && *f) {
      len = f->size();
    }

    if (len > 0) {
      f->seek((client->content - 1)*BUFFER_SIZE, SeekSet);
      if (client->content * BUFFER_SIZE <= len) {
        f->readBytes(content, BUFFER_SIZE);
        len1 = BUFFER_SIZE;
      } else if ((client->content * BUFFER_SIZE) >= len && (client->content * BUFFER_SIZE) <= len + BUFFER_SIZE) {
        f->readBytes(content, len - ((client->content - 1)*BUFFER_SIZE));
        len1 = len - ((client->content - 1) * BUFFER_SIZE);
      } else {
        len1 = 0;
      }

      if (len1 > 0) {
        sendRulesText(client, content, len1);
        if (len1 < BUFFER_SIZE || client->content * BUFFER_SIZE == len) {
          if (f) {
            if (*f) {
              f->close();
            } 
            delete f;
          }
          client->userdata = NULL;
          webserver_send_content_P(client, showRulesPage2, strlen_P(showRulesPage2));
          webserver_send_content_P(client, rulesJS, strlen_P(rulesJS));
          webserver_send_content_P(client, menuJS, strlen_P(menuJS));
          webserver_send_content_P(client, webFooter, strlen_P(webFooter));
        }
      } else if (client->content == 1) {
        if (f) {
          if (*f) {
            f->close();
          }
          delete f;
        }
        client->userdata = NULL;
        webserver_send_content_P(client, showRulesPage2, strlen_P(showRulesPage2));
        webserver_send_content_P(client, rulesJS, strlen_P(rulesJS));
        webserver_send_content_P(client, menuJS, strlen_P(menuJS));
        webserver_send_content_P(client, webFooter, strlen_P(webFooter));
      }
    } else if (client->content == 1) {
      if (f) {
        if (*f) {
          f->close();
        }
        delete f;
      }
      client->userdata = NULL;
      webserver_send_content_P(client, showRulesPage2, strlen_P(showRulesPage2));
      webserver_send_content_P(client, rulesJS, strlen_P(rulesJS));
      webserver_send_content_P(client, menuJS, strlen_P(menuJS));
      webserver_send_content_P(client, webFooter, strlen_P(webFooter));
    }
  } else if (client->content == 1) {
    webserver_send_content_P(client, showRulesPage2, strlen_P(showRulesPage2));
    webserver_send_content_P(client, rulesJS, strlen_P(rulesJS));
    webserver_send_content_P(client, menuJS, strlen_P(menuJS));
    webserver_send_content_P(client, webFooter, strlen_P(webFooter));
  }

  return 0;
}

int showFirmware(struct webserver_t *client) {
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"text/html", 0);
    webserver_send_content_P(client, webHeader, strlen_P(webHeader));
    webserver_send_content_P(client, webCSS, strlen_P(webCSS));
    sendBodyStart(client);
  } else  if (client->content == 1) {
    webserver_send_content_P(client, showFirmwarePage, strlen_P(showFirmwarePage));
    webserver_send_content_P(client, menuJS, strlen_P(menuJS));
    webserver_send_content_P(client, webFooter, strlen_P(webFooter));
  }

  return 0;
}

#ifdef TLS_SUPPORT
int showCACert(struct webserver_t *client) {
  if (client->content == 0) {
    webserver_send(client, 200, (char*)"text/plain", 0);
    if (!LittleFS.exists("/ca.pem")) {
      webserver_send_content_P(client, PSTR("No CA certificate uploaded yet\n"), 31);
      return 0;
    }
    File f = LittleFS.open("/ca.pem", "r");
    if (!f) {
      webserver_send_content_P(client, PSTR("Failed to open /ca.pem\n"), 24);
      return 0;
    }
    char buf[256];
    while (f.available()) {
      size_t n = f.readBytes(buf, sizeof(buf));
      if (n > 0) {
        webserver_send_content(client, buf, n);
      }
    }
    f.close();
  }
  return 0;
}
#endif

int showFirmwareSuccess(struct webserver_t *client) {
  if (client->content == 0) {
    webserver_send(client, 200, (char *)"text/html", strlen_P(firmwareSuccessResponse));
    webserver_send_content_P(client, firmwareSuccessResponse, strlen_P(firmwareSuccessResponse));
  }
  return 0;
}

static void printUpdateError(char **out, uint8_t size) {
  uint8_t len = 0;
  len = snprintf_P(*out, size, PSTR("ERROR[%u]: "), Update.getError());
  if (Update.getError() == UPDATE_ERROR_OK) {
    snprintf_P(&(*out)[len], size - len, PSTR("No Error"));
  } else if (Update.getError() == UPDATE_ERROR_WRITE) {
    snprintf_P(&(*out)[len], size - len, PSTR("Flash Write Failed"));
  } else if (Update.getError() == UPDATE_ERROR_ERASE) {
    snprintf_P(&(*out)[len], size - len, PSTR("Flash Erase Failed"));
  } else if (Update.getError() == UPDATE_ERROR_READ) {
    snprintf_P(&(*out)[len], size - len, PSTR("Flash Read Failed"));
  } else if (Update.getError() == UPDATE_ERROR_SPACE) {
    snprintf_P(&(*out)[len], size - len, PSTR("Not Enough Space"));
  } else if (Update.getError() == UPDATE_ERROR_SIZE) {
    snprintf_P(&(*out)[len], size - len, PSTR("Bad Size Given"));
  } else if (Update.getError() == UPDATE_ERROR_STREAM) {
    snprintf_P(&(*out)[len], size - len, PSTR("Stream Read Timeout"));
#ifdef UPDATE_ERROR_NO_DATA
  } else if (Update.getError() == UPDATE_ERROR_NO_DATA) {
    snprintf_P(&(*out)[len], size - len, PSTR("No data supplied"));
#endif
  } else if (Update.getError() == UPDATE_ERROR_MD5) {
    snprintf_P(&(*out)[len], size - len, PSTR("MD5 Failed\n"));
#if defined(ESP8266)
  } else if (Update.getError() == UPDATE_ERROR_SIGN) {
    snprintf_P(&(*out)[len], size - len, PSTR("Signature verification failed"));
  } else if (Update.getError() == UPDATE_ERROR_FLASH_CONFIG) {
    snprintf_P(&(*out)[len], size - len, PSTR("Flash config wrong real: %d IDE: %d\n"), ESP.getFlashChipRealSize(), ESP.getFlashChipSize());
  } else if (Update.getError() == UPDATE_ERROR_NEW_FLASH_CONFIG) {
    snprintf_P(&(*out)[len], size - len, PSTR("new Flash config wrong real: %d\n"), ESP.getFlashChipRealSize());
  } else if (Update.getError() == UPDATE_ERROR_MAGIC_BYTE) {
    snprintf_P(&(*out)[len], size - len, PSTR("Magic byte is wrong, not 0xE9"));
  } else if (Update.getError() == UPDATE_ERROR_BOOTSTRAP) {
    snprintf_P(&(*out)[len], size - len, PSTR("Invalid bootstrapping state, reset ESP8266 before updating"));
  } else {
    snprintf_P(&(*out)[len], size - len, PSTR("UNKNOWN"));
  }
}
#elif defined(ESP32)
  } else if (Update.getError() == UPDATE_ERROR_MAGIC_BYTE) {   //####ESP32
    snprintf_P(&(*out)[len], size - len, PSTR("Wrong Magic Byte, not 0xE9"));   //####ESP32
  } else if (Update.getError() == UPDATE_ERROR_ACTIVATE) {   //####ESP32
    snprintf_P(&(*out)[len], size - len, PSTR("Could Not Activate The Firmwaren"));   //####ESP32
  } else if (Update.getError() == UPDATE_ERROR_NO_PARTITION) {   //####ESP32
    snprintf_P(&(*out)[len], size - len, PSTR("Partition Could Not be Found"));   //####ESP32
  } else if (Update.getError() == UPDATE_ERROR_BAD_ARGUMENT) {   //####ESP32
    snprintf_P(&(*out)[len], size - len, PSTR("Bad Argument"));   //####ESP32
  } else if (Update.getError() == UPDATE_ERROR_ABORT) {   //####ESP32
    snprintf_P(&(*out)[len], size - len, PSTR("Aborted , Invalid bootstrapping state, reset ESP32 before updating"));   //####ESP32
  } else {   //####ESP32
    snprintf_P(&(*out)[len], size - len, PSTR("UNKNOWN"));   //####ESP32
  }
}
#endif


bool firmwareRefused = false; // the last firmware upload came without the right update password

int showFirmwareFail(struct webserver_t *client) {
  if (client->content == 0) {
    char str[255] = { '\0' }, *p = str;
    printUpdateError(&p, sizeof(str));

    if (firmwareRefused) strlcpy(str, "Update password missing or wrong.", sizeof(str));
    webserver_send(client, 200, (char *)"text/html", strlen_P(firmwareFailResponse) + strlen(str));
    webserver_send_content_P(client, firmwareFailResponse, strlen_P(firmwareFailResponse));
    webserver_send_content(client, str, strlen(str));
  }
  return 0;
}
