// ********************************************
// Wifi stack shared by the bicoque firmwares (bicoqueEVSE, bicoqueTeleinfo, ...)
//
// This file must stay IDENTICAL in every project : fix it once, copy it everywhere.
// WIFI_STACK_VERSION has to be changed at each modification.
//
// - up to WIFINUMBER networks into config, the prefered one is tried first
// - if no configured network is visible (at boot or after a loss) : open an AP named
//   SOFT_NAME to configure the wifi, scan every WIFI_RETRY_INTERVAL and reconnect as
//   soon as a configured ssid is back
// - wifi disabled into config : wifi stays up WIFI_BOOT_WINDOW after boot, then off
//
// The sketch has to :
// - define SOFT_NAME (hostname and AP ssid) before including this file
// - define WIFI_DEBUG_PORT before including this file if traces do not go to Serial
// - keep a "configWifi" into its config and load / save it
// - call wifiSetup(config) once from setup(), wifiCheck(config) from loop()
// - optional : set wifiEventHandler to be told about wifi changes (display, actions)
// ********************************************
#ifndef BICOQUE_WIFI_H
#define BICOQUE_WIFI_H

#include <ESP8266WiFi.h>

#define WIFI_STACK_VERSION "1.0"

#define WIFINUMBER             3         // number of wifi networks into config

#define WIFI_RETRY_INTERVAL    30000UL   // ms between 2 scans when wifi is down
#define WIFI_BOOT_SCAN_TIMEOUT 10000UL   // ms max to wait for the scan at boot
#define WIFI_CONNECT_TIMEOUT   40000UL   // ms max to wait for the connection at boot
#define WIFI_BOOT_WINDOW       600000UL  // ms of wifi at startup when wifi is disabled into config

#ifndef WIFI_DEBUG_PORT
#define WIFI_DEBUG_PORT Serial
#endif
#ifndef WIFI_DEBUG
#define WIFI_DEBUG 1
#endif

// Events given to wifiEventHandler
#define WIFI_EVENT_BOOT_CONNECTING 1     // wifiSetup() starts
#define WIFI_EVENT_BOOT_CONNECTED  2     // wifiSetup() : connected
#define WIFI_EVENT_BOOT_STANDALONE 3     // wifiSetup() : no wifi, AP opened
#define WIFI_EVENT_BACK            4     // wifiCheck() : wifi is back
#define WIFI_EVENT_LOST            5     // wifiCheck() : wifi lost
#define WIFI_EVENT_DISABLED        6     // wifiCheck() : wifi switched off (disabled into config)


// Config : to store into the config of the sketch
struct configWifiList
{
  String ssid;
  String password;
};
struct configWifi
{
  boolean enable = 1;
  int prefered   = 0;   // index of the network to try first
  int nextRecord = 0;   // index used by the next network saved
  configWifiList list[WIFINUMBER];
};


// State
bool networkEnable         = 1;      // 0 when wifi has been switched off
bool internetConnection    = 0;      // 1 when connected to a wifi network
IPAddress ip;                        // station IP when connected, AP IP otherwise
unsigned long wifiLastScan = 0;
bool wifiScanRunning       = false;
bool wifiApActive          = false;
bool wifiBootWindow        = false;
void (*wifiEventHandler)(int event) = NULL;


void wifiEvent(int event)
{
  if (wifiEventHandler) { wifiEventHandler(event); }
}

// Return true if at least one ssid is configured
bool wifiHasConfig(configWifi &cfg)
{
  for (int i = 0; i < WIFINUMBER; i++)
  {
    if (cfg.list[i].ssid.length() > 0) { return true; }
  }
  return false;
}

// Search a configured ssid into the last scan result. Prefered one first.
// Return the index into cfg.list or -1 if nothing found
int wifiFindKnownNetwork(configWifi &cfg, int networksFound)
{
  int prefered = cfg.prefered;
  if (prefered < 0 || prefered >= WIFINUMBER) { prefered = 0; }

  for (int k = 0; k < WIFINUMBER; k++)
  {
    int i = (prefered + k) % WIFINUMBER;
    if (cfg.list[i].ssid.length() == 0) { continue; }

    for (int j = 0; j < networksFound; j++)
    {
      if (cfg.list[i].ssid == WiFi.SSID(j)) { return i; }
    }
  }
  return -1;
}

// Save a network into the next slot of the list : it becomes the prefered one.
// With WIFINUMBER networks already saved, the oldest one is replaced.
// The sketch has to save its config after.
void wifiSaveNetwork(configWifi &cfg, String ssid, String password)
{
  if (cfg.nextRecord < 0 || cfg.nextRecord >= WIFINUMBER) { cfg.nextRecord = 0; }

  cfg.list[cfg.nextRecord].ssid     = ssid;
  cfg.list[cfg.nextRecord].password = password;
  cfg.prefered                      = cfg.nextRecord;
  cfg.nextRecord++;
  if (cfg.nextRecord >= WIFINUMBER) { cfg.nextRecord = 0; }
  cfg.enable = 1;
}

// Signal quality, 0 to 100
int wifiPower()
{
  int dBm = WiFi.RSSI();
  int quality;
  // dBm to Quality:
  if (dBm <= -100)     { quality = 0; }
  else if (dBm >= -50) { quality = 100; }
  else                 { quality = 2 * (dBm + 100); }

  return quality;
}

// Html list of the visible networks, for the wifi configuration page. Blocking (about 2 s)
String wifiScan(void)
{
  String st;
  int n = WiFi.scanNetworks();
  if (n == WIFI_SCAN_RUNNING)
  {
    // A background scan is running (see wifiCheck)
    return F("<p>Scan in progress, reload this page in a few seconds</p>");
  }

  if (n > 0)
  {
    st = F("<ol>");
    for (int i = 0; i < n; ++i)
    {
      // SSID and RSSI for each network found
      st += F("<li>");
      st += WiFi.SSID(i);
      st += F(" (");
      st += WiFi.RSSI(i);
      st += F(")");
      st += (WiFi.encryptionType(i) == ENC_TYPE_NONE) ? " " : "*";
      st += F("</li>");
    }
    st += F("</ol>");
  }
  WiFi.scanDelete();

  return st;
}

// Blocking : only used at boot
bool wifiConnectSsid(const char* ssid, const char* password)
{
  WiFi.begin(ssid, password);

  if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Waiting for Wifi to connect")); }
  unsigned long connectStart = millis();
  while ( (millis() - connectStart) < WIFI_CONNECT_TIMEOUT )
  {
    if (WiFi.status() == WL_CONNECTED) { return true; }
    delay(500);
    if (WIFI_DEBUG) { WIFI_DEBUG_PORT.print(WiFi.status()); }
  }

  if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(""); WIFI_DEBUG_PORT.println(F("Connect timed out")); }
  return false;
}

// Standalone mode : open the AP used to configure the wifi.
// STA stay enable to be able to scan and reconnect.
void wifiStartAp()
{
  if (wifiApActive) { return; }

  if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Wifi: start AP mode")); }
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(SOFT_NAME);
  ip = WiFi.softAPIP();
  wifiApActive = true;
}
void wifiStopAp()
{
  if (!wifiApActive) { return; }

  if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Wifi: stop AP mode")); }
  WiFi.softAPdisconnect(true);
  wifiApActive = false;
}

// Called once from setup(). Can block (wait for scan and connection).
// To save time, the sketch can launch the scan at the very beginning of setup()
// with WiFi.scanNetworks(true, true) : wifiSetup() will use its result.
void wifiSetup(configWifi &cfg)
{
  if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Enter wifi config")); }
  wifiEvent(WIFI_EVENT_BOOT_CONNECTING);

  internetConnection = 0;

  if (cfg.enable == 0)
  {
    // Enable Wifi for 10 minutes at startup.
    wifiBootWindow = true;
  }

  if (wifiHasConfig(cfg))
  {
    // No scan launched by the sketch : do it now
    if (WiFi.scanComplete() == WIFI_SCAN_FAILED) { WiFi.scanNetworks(true, true); }

    unsigned long scanStart = millis();
    while (WiFi.scanComplete() == WIFI_SCAN_RUNNING && (millis() - scanStart) < WIFI_BOOT_SCAN_TIMEOUT)
    {
      delay(100);
    }
    int wifiFound = WiFi.scanComplete();
    int wifiIndex = -1;
    if (wifiFound > 0) { wifiIndex = wifiFindKnownNetwork(cfg, wifiFound); }
    WiFi.scanDelete();

    if (WIFI_DEBUG) { WIFI_DEBUG_PORT.print(F("Wifi: networks found : ")); WIFI_DEBUG_PORT.println(wifiFound); }

    if (wifiIndex >= 0)
    {
      if (WIFI_DEBUG) { WIFI_DEBUG_PORT.print(F("Wifi: Connecting to '")); WIFI_DEBUG_PORT.print(cfg.list[wifiIndex].ssid); WIFI_DEBUG_PORT.println(F("'")); }
      WiFi.mode(WIFI_STA);
      WiFi.hostname(SOFT_NAME);
      internetConnection = wifiConnectSsid(cfg.list[wifiIndex].ssid.c_str(), cfg.list[wifiIndex].password.c_str());
    }
    else
    {
      if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Wifi: no configured ssid found")); }
    }
  }
  else
  {
    if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Wifi config not present")); }
  }

  if (internetConnection)
  {
    if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("WiFi connected")); }
    ip = WiFi.localIP();
    wifiEvent(WIFI_EVENT_BOOT_CONNECTED);
  }
  else
  {
    // No wifi for now : standalone mode. wifiCheck() will retry in loop()
    wifiStartAp();
    wifiLastScan = millis();
    wifiEvent(WIFI_EVENT_BOOT_STANDALONE);
  }
}

// Called from loop(). Never block.
// If wifi is down, scan every WIFI_RETRY_INTERVAL and reconnect as soon as a configured ssid is back.
void wifiCheck(configWifi &cfg)
{
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);

  // Wifi disabled into config : it was only enable for 10 minutes at startup
  if (cfg.enable == 0 && wifiBootWindow && millis() > WIFI_BOOT_WINDOW)
  {
    if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Wifi: disabled into config. Shutdown")); }
    WiFi.mode(WIFI_OFF);
    WiFi.disconnect();

    wifiBootWindow     = false;
    wifiScanRunning    = false;
    wifiApActive       = false;
    internetConnection = 0;
    networkEnable      = 0;
    wifiEvent(WIFI_EVENT_DISABLED);
    return;
  }

  if (wifiConnected)
  {
    if (!internetConnection)
    {
      // Wifi is back
      internetConnection = 1;
      wifiScanRunning    = false;
      wifiStopAp();
      ip = WiFi.localIP();
      if (WIFI_DEBUG) { WIFI_DEBUG_PORT.print(F("Wifi: connected. IP : ")); WIFI_DEBUG_PORT.println(ip); }
      wifiEvent(WIFI_EVENT_BACK);
    }
    return;
  }

  if (internetConnection)
  {
    // Wifi just lost. The SDK try to reconnect by itself, give it one interval before scanning
    internetConnection = 0;
    wifiLastScan       = millis();
    if (WIFI_DEBUG) { WIFI_DEBUG_PORT.println(F("Wifi: connection lost")); }
    wifiEvent(WIFI_EVENT_LOST);
  }

  // Wifi disabled and startup delay is over : nothing to do
  if (cfg.enable == 0 && !wifiBootWindow) { return; }

  if (!wifiHasConfig(cfg))
  {
    wifiStartAp();
    return;
  }

  if (wifiScanRunning)
  {
    int wifiFound = WiFi.scanComplete();
    if (wifiFound == WIFI_SCAN_RUNNING) { return; }

    wifiScanRunning = false;
    int wifiIndex = -1;
    if (wifiFound > 0) { wifiIndex = wifiFindKnownNetwork(cfg, wifiFound); }
    WiFi.scanDelete();

    if (wifiIndex >= 0)
    {
      // A configured ssid is visible : connect to it. Result is checked on next calls
      if (WIFI_DEBUG) { WIFI_DEBUG_PORT.print(F("Wifi: ssid found, connecting to '")); WIFI_DEBUG_PORT.print(cfg.list[wifiIndex].ssid); WIFI_DEBUG_PORT.println(F("'")); }
      WiFi.hostname(SOFT_NAME);
      WiFi.begin(cfg.list[wifiIndex].ssid.c_str(), cfg.list[wifiIndex].password.c_str());
    }
    return;
  }

  if ( (millis() - wifiLastScan) >= WIFI_RETRY_INTERVAL )
  {
    // Still no wifi : be sure the AP is up to be able to change config, and scan again
    wifiStartAp();

    wifiLastScan    = millis();
    wifiScanRunning = true;
    WiFi.scanNetworks(true, true);
  }
}

#endif
