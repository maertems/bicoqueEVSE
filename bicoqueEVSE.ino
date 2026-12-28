// screen
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// modbus
#include <ModbusMaster232.h>

// basic
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

#include <ESP8266httpUpdate.h>
#include <EEPROM.h>
#include <ArduinoJson.h>
#include <FS.h>

// NTP
#include <NTPClient.h>
#include <WiFiUdp.h>

#include "lib/storage.h"

// Instantiate ModbusMaster object as slave ID 1
ModbusMaster232 node(1);
// Modbus RTU use SoftwareSerial (see ModbusMaster232 lib) : RX = D7 (GPIO13) / TX = D8 (GPIO15)

// firmware version
#define SOFT_NAME "bicoqueEVSE"
#define SOFT_VERSION "1.5.20"
#define SOFT_DATE "2026-12-28"
#define EVSE_VERSION 10

#define DEBUG 1

// Wifi AP info for configuration
const char* wifiApSsid = "bicoqueEVSE";
bool networkEnable      = 1;
bool internetConnection = 0;

// Wifi retry
#define WIFI_RETRY_INTERVAL    30000UL   // ms between 2 scans when wifi is down
#define WIFI_BOOT_SCAN_TIMEOUT 10000UL   // ms max to wait for the scan at boot
#define WIFI_BOOT_WINDOW       600000UL  // ms of wifi at startup when wifi is disabled into config
unsigned long wifiLastScan = 0;
bool wifiScanRunning       = false;
bool wifiApActive          = false;
bool wifiBootWindow        = false;

#define WIFINUMBER 3

// Update info
#define BASE_URL "http://esp.bicoque.com/" SOFT_NAME "/"
#define UPDATE_URL BASE_URL "update.php"

// Web server info
ESP8266WebServer server(80);

// Web pages : stored on SPIFFS, downloaded from BASE_URL when missing or after a firmware update
const char* webFiles[] = { "/web/index.html", "/web/config.html", "/web/style.css" };
#define WEB_FILES_VERSION "/web/version"  // version of the firmware which downloaded the files
#define WEB_FILES_TMP "/download.tmp"
bool webFilesCheckPending = true;         // check (and download if needed) as soon as internet is up
IPAddress ip;


// EVSE info
char* evseStatusName[] = { "n/a", "Waiting Car", "Car Connected", "Charging", "Charging", "Error" } ;
#define EVSE_STATUS_NAME_COUNT 6
String evseRegisters[29]; // indicate the number of registers
int registers[] = { 1000, 1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009, 1010, 2000, 2001, 2002, 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013, 2014, 2015, 2016, 2017 };
int simpleEvseVersion ; // need to have it to check a beginning and not start if it's not the same
int evseCurrentLimit  = 0;
int evsePowerOnLimit  = 0;
int evseHardwareLimit = 0;
int evseStatus        = 0;
int evseStatusLast    = 0; // last status handled by loop(). evseStatus can be changed outside (evseReload)
int evseEnable        = 0;
int evseStatusCounter = 0;
int evseConnectionProblem = 0;
#define EVSE_MIN_AMPS 5   // lowest amperage accepted (0 is also accepted : no power)
#define EVSE_MAX_AMPS 80  // used only if hardware limit is unknown
#define EVSE_ACTIVE 0
#define EVSE_INACTIVE 1

// Json allocation
//-- For all http API paramerters
StaticJsonDocument<1000> jsonBuffer;

String dataJsonConsumption;
DynamicJsonDocument jsonConsumption(1000);

// For timers
int timerPerHourLast     = 0;


// NTP Constant
#define NTP_SERVER "ntp.ovh.net"
#define NTP_TIME_ZONE 1         // GMT +1:00

// params WifiUDP object / ntp server / timeZone in sec / request ntp every xx milisec
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, NTP_SERVER , (NTP_TIME_ZONE * 3600) , 86400000);



// config default
typedef struct configWifiList
{
  String ssid;
  String password;
};
typedef struct configWifi 
{
  String ssid;
  String password;
  boolean enable;
  int prefered;
  int nextRecord;
  configWifiList list[WIFINUMBER];
};
typedef struct configEvse 
{
  boolean autoStart;
};
typedef struct config
{
  configWifi wifi;
  configEvse evse;
  boolean alreadyStart;
  String softName;
  String softVersion;
};
config softConfig;


// Button switch
int inPin = 12; // D6
int buttonCounter = 0;
int buttonPressed = 0; //When a button just pressed, do not continue to think it's pressed. Need to release button to restart counter


// Module
int internalMode   = 0; // 0: normal - 1: Not define - 2: menu
int menuTimerIdle  = 0;
int sleepModeTimer = 0;
int sleepMode      = 0;

// Screen LCD
// Using ports SDCLK / SDA / SCL / VCC +5V / GND
#define LCD_ADDR 0x27
#define LCD_PIN_SDA 4 // D2
#define LCD_PIN_SCL 5 // D1
LiquidCrystal_I2C lcd(LCD_ADDR, 20, 4); // set the LCD address to 0x27 for a 20 chars and 4 line display

// Relay install on v3.3 / GND / D5
int relayOutput = D5; // set to 0 if not used





// screen default page
int page = 0;

// Menu settings
char* menu1[] = { "SETTINGS", "Amperage", "AutoStart", "Infos", "Wifi", "Reboot", "Exit" } ;
char* menu2[] = { "WIFI", "Activation", "Reset", "Back" } ;
//char* menu3[] = { "CONSOMMATION","Sur 24h","Sur 30 jours","Total","Back" };

char* enum101[] = { "AMPERAGE", "5A", "6A", "7A", "8A", "9A", "10A", "11A", "12A", "13A", "14A", "15A", "16A", "17A", "18A", "19A", "20A", "21A", "22A", "23A", "24A", "25A", "26A", "27A", "28A", "29A", "30A" };
char* enum201[] = { "AUTOSTART", "Active", "Desactive" };
char* enum301[] = { "WIFI ACTIVATION", "Active", "Desactive" };
char* enum401[] = { "WIFI RESET", "Oui", "Non" };

char* pages1001[] = { "INFOS", "page1", "page2" };

int menuStatus = 1;
char menuValue[30];
#define NUMITEMS(arg) ((unsigned int) (sizeof (arg) / sizeof (arg [0])))
#define MENU_DW 1
#define MENU_SELECT 2


// current consumptions
#define AC_POWER 230
unsigned long consumptionLastTime = 0; // millis() of last compute. 0 = not charging
float consumptionCounter   = 0;
int consumptionActual      = 0;
int consumptionTotal       = 0;
float consumptionTotalTemp = 0;
unsigned long statsLastWrite      = 0; // millis() of last write
int consumptionLastCharge  = 0;
int consumptionLastChargeRunning = 0;




void wifiReset()
{
  //softConfig.wifi.ssid     = "";
  //softConfig.wifi.password = "";
  //configSave();

  WiFi.mode(WIFI_OFF);
  WiFi.disconnect();
}

String wifiScan(void)
{
  String st;
  int n = WiFi.scanNetworks();
  Serial.println(F("scan done"));
  if (n == 0)
    Serial.println(F("no networks found"));
  else
  {
    Serial.print(n);
    Serial.println(F(" networks found"));
    st = "<ol>";
    for (int i = 0; i < n; ++i)
    {
      // Print SSID and RSSI for each network found
      st += F("<li>");
      st += WiFi.SSID(i);
      st += F(" (");
      st += WiFi.RSSI(i);
      st += F(")");
      st += (WiFi.encryptionType(i) == ENC_TYPE_NONE) ? " " : "*";
      st += F("</li>");
      Serial.print(i + 1);
      Serial.print(F(": "));
      Serial.print(WiFi.SSID(i));
      Serial.print(F(" ("));
      Serial.print(WiFi.RSSI(i));
      Serial.print(F(")"));
      Serial.println((WiFi.encryptionType(i) == ENC_TYPE_NONE) ? " " : "*");
      delay(10);
    }
    st += F("</ol>");
  }
  Serial.println(F(""));
  delay(100);

  return st;
}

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



// ********************************************
// All Menu Functions
// ********************************************
int menuGetFromAction(void)
{
  Serial.print(F("Debug menu: menuValue : ")); Serial.println(menuValue);

  if (menuStatus >= 100 && menuStatus < 200) // AMPERAGE
  {
    menuStatus = 1; // menu to return to
    // remove the 'A' at the end of value ex: 5A -> 5
    menuValue[ strlen(menuValue) - 1 ] = '\0';
    String tempValue = menuValue;

    //-- write data
    evseUpdatePower(tempValue.toInt());
  }
  else if (menuStatus >= 200 && menuStatus < 300) // AUTOSTART
  {
    menuStatus = 2;
    if ( strcmp(menuValue, enum201[1]) == 0)
    {
      softConfig.evse.autoStart = 1;
    }
    else if (strcmp(menuValue, enum201[2]) == 0)
    {
      softConfig.evse.autoStart = 0;
    }

    evseUpdatePower(evsePowerOnLimit);
    configSave();
  }
  else if (menuStatus >= 300 && menuStatus < 400)
  {
    menuStatus = 11;
    if ( strcmp(menuValue, enum301[1]) == 0) {
      softConfig.wifi.enable = 1;
    }
    else if ( strcmp(menuValue, enum301[2]) == 0)
    {
      softConfig.wifi.enable = 0;
      WiFi.mode(WIFI_OFF);
      WiFi.disconnect();
    }

    configSave();
  }
  else if (menuStatus >= 400 && menuStatus < 500)
  {
    menuStatus = 12;
    if ( strcmp(menuValue, enum401[1]) == 0)
    {
      // Reset Wifi info from eeprom
      wifiReset();
    }
  }
  else if (menuStatus >= 1000 && menuStatus < 2000)
  {
    menuStatus = 3;
  }
  else
  {
    // continue navigation into menu
    switch (menuStatus)
    {
      case 1: if (evsePowerOnLimit < 5) {
          evsePowerOnLimit = 5;
        }; menuStatus = 101 + evsePowerOnLimit - 5 ; break;
      case 2: if (softConfig.evse.autoStart) {
          menuStatus = 201;
        } else {
          menuStatus = 202;
        }; break;
      case 3: menuStatus = 1001; evseAllInfo() ; break;
      case 4: menuStatus = 11; break;
      case 5: ESP.restart(); return 0;
      case 6: menuStatus = 1 ; internalMode = 3 ; return 0; // exit menu

      case 11:
        // get actual value and set the good menu
        if (softConfig.wifi.enable) {
          menuStatus = 301;
        } else {
          menuStatus = 302;
        };
        break; // enum
      case 12: menuStatus = 401; break;
      case 13: menuStatus = 4; break;
    }
  }
  return 1;
}

void getMenu(int action)
{

  String menuToPrint[30] ;
  int itemsToPrint;
  int menuTemp;
  int valueSelecting = 0;

  // Need to check select action
  if (action == MENU_SELECT)
  {
    int fnret = menuGetFromAction();
    if (fnret == 0) {
      return;  // Exit wanted
    }

    if (DEBUG > 0)
    {
      printf("Value to store : %s\n", menuValue);
    }
  }

  // set array to generic one
  if (menuStatus < 10)
  {
    menuTemp = 0; itemsToPrint = NUMITEMS(menu1); for ( int i = 0 ; i < itemsToPrint ; i++) {
      menuToPrint[i] = menu1[i];
    }
  }
  else if (menuStatus >= 10 && menuStatus < 20)
  {
    menuTemp = 10; itemsToPrint = NUMITEMS(menu2); for ( int i = 0 ; i < itemsToPrint ; i++) {
      menuToPrint[i] = menu2[i];
    }
  }
  else if (menuStatus >= 100 && menuStatus < 200)
  {
    menuTemp = 100; itemsToPrint = NUMITEMS(enum101); for ( int i = 0 ; i < itemsToPrint ; i++) {
      menuToPrint[i] = enum101[i];
    }
    valueSelecting = 1;
  }
  else if (menuStatus >= 200 && menuStatus < 300)
  {
    menuTemp = 200; itemsToPrint = NUMITEMS(enum201); for ( int i = 0 ; i < itemsToPrint ; i++) {
      menuToPrint[i] = enum201[i];
    }
    valueSelecting = 1;
  }
  else if (menuStatus >= 300 && menuStatus < 400)
  {
    menuTemp = 300; itemsToPrint = NUMITEMS(enum301); for ( int i = 0 ; i < itemsToPrint ; i++) {
      menuToPrint[i] = enum301[i];
    }
    valueSelecting = 1;
  }
  else if (menuStatus >= 400 && menuStatus < 500)
  {
    menuTemp = 400; itemsToPrint = NUMITEMS(enum401); for ( int i = 0 ; i < itemsToPrint ; i++) {
      menuToPrint[i] = enum401[i];
    }
    valueSelecting = 1;
  }
  else if (menuStatus > 1000)
  {
    menuTemp = 1000;
    itemsToPrint = NUMITEMS(evseRegisters);
    for ( int i = 0 ; i < itemsToPrint ; i++)
    {
      menuToPrint[i] = evseRegisters[i];
      if (DEBUG > 0)
      {
        Serial.print(F("pointer address : ")); Serial.println((long)&menuToPrint[i]);
        Serial.print(i); Serial.print(F(" ----> ")); Serial.println(menuToPrint[i]);
      }
    }
    valueSelecting = 3;
  }

  if (action == MENU_DW) {
    menuStatus++;
  }
  if ( (menuStatus - menuTemp) >= itemsToPrint) {
    menuStatus = menuTemp + 1;
  }

  menuToPrint[ (menuStatus - menuTemp) ].toCharArray(menuValue, 30);

  // Printing on screen
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(menuToPrint[0]);


  if (valueSelecting == 0)
  {
    int screenCursor = 1;
    int myPosition = menuStatus - menuTemp;

    // we have only 3 lines to print.
    int startArray = 0;
    if ( myPosition < 4) {
      startArray = 1;
    }
    else if (myPosition >= 4) {
      startArray = myPosition - 2;
    }

    for (int i = startArray ; i < itemsToPrint; i++)
    {
      char temp2[18] = "                 ";
      int tempLength = menuToPrint[i].length();
      int lengthToAdd = 17 - tempLength; // align on right
      lengthToAdd = 1; // align on left
      for (int j = 0; j < tempLength ; j++) {
        temp2[(j + lengthToAdd)] = menuToPrint[i][j];
      }

      if (screenCursor < 4)
      {
        if ( i == myPosition )
        {
          lcd.setCursor( 1, screenCursor);
          lcd.write(0);
        }
        else
        {
          lcd.setCursor( 2, screenCursor);
        }
        lcd.print(temp2);
      }

      screenCursor++;
    }
  }
  else if (valueSelecting == 1)
  {
    char temp2[20] = "                   ";
    int tempLength = menuToPrint[(menuStatus - menuTemp)].length();
    int lengthToAdd = 19 - tempLength;
    for (int j = 0; j < tempLength ; j++) {
      temp2[(j + lengthToAdd)] = menuToPrint[(menuStatus - menuTemp)][j];
    }
    lcd.setCursor(0, 1);
    lcd.print(temp2);
  }
  else if (valueSelecting == 2)
  {
    for (int i = 1; i < itemsToPrint; i++)
    {
      char temp2[22] = "";
      int tempLength = menuToPrint[i].length(); //strlen(menuToPrint[i]);
      int lengthToAdd = 21 - tempLength;
      for (int j = 0; j < tempLength ; j++) {
        temp2[(j + lengthToAdd)] = menuToPrint[i][j];
      }


      if (i == (menuStatus - menuTemp))
      {
        lcd.setCursor(20 - tempLength , 3);
        lcd.print(temp2);
      }
    }
  }
  else if (valueSelecting == 3)
  {
    int beginArray = (menuStatus - menuTemp - 1);
    if (beginArray > itemsToPrint ) {
      beginArray = 0;
    }

    for ( int i = beginArray ; i < (beginArray + 4) ; i++)
    {
      lcd.setCursor(0, (i - beginArray));
      lcd.print(menuToPrint[i]);
      Serial.print(F("menu debug = ")); Serial.print(i); Serial.print(F("  --  ")); Serial.println(menuToPrint[i]);
    }

    menuStatus = menuTemp + beginArray + 4;
  }
}









// ********************************************
// EVSE Functions
// ********************************************
char* evseGetStatusName(int status)
{
  if (status >= 0 && status < EVSE_STATUS_NAME_COUNT) {
    return evseStatusName[status];
  }
  return evseStatusName[0]; // "n/a"
}

void evseReload()
{
  node.readHoldingRegisters(1000, 1);
  evseCurrentLimit = node.getResponseBuffer(0);
  node.clearResponseBuffer();
  node.readHoldingRegisters(1002, 1);
  evseStatus = node.getResponseBuffer(0);
  node.clearResponseBuffer();
  node.readHoldingRegisters(1003, 1);
  evseHardwareLimit = node.getResponseBuffer(0);
  node.clearResponseBuffer();
  node.readHoldingRegisters(2000, 1);
  evsePowerOnLimit = node.getResponseBuffer(0);
  node.clearResponseBuffer();

  evseEnableCheck();

}
void evseAllInfo()
{
  for (int i = 0; i < NUMITEMS(registers); i++)
  {
    node.readHoldingRegisters( registers[i], 1);
    int registerResult = node.getResponseBuffer(0);
    String tempValue = "";
    tempValue += registers[i] ;
    tempValue += F(" : ");
    tempValue += registerResult ;
    evseRegisters[i] = tempValue;

    if (i == 2)
    {
      String messageToLog = "Read register : "; messageToLog += registers[i]; messageToLog += F(" - value : "); messageToLog += registerResult ;
      logger(messageToLog);
    }
    if (DEBUG)
    {
      Serial.print(F("Debug : ")); Serial.println(evseRegisters[i]);
      delay(100);
    }
  }
  if (DEBUG)
  {
    for (int i = 0; i < 20; i++) {
      Serial.print(i);
      Serial.print(F(" - "));
      Serial.println(evseRegisters[i]);
    }
  }
}
void evseStatusCheck()
{
  node.readHoldingRegisters(1002, 1);
  evseStatus = node.getResponseBuffer(0);
  node.clearResponseBuffer();
}
void evseEnableCheck()
{
  node.readHoldingRegisters(2005, 1);
  int registerValue = node.getResponseBuffer(0);
  node.clearResponseBuffer();

  if (registerValue == 0)
  {
    // enable
    evseEnable = 1;
  }
  else if (registerValue == 16384)
  {
    // disable
    evseEnable = 0;
  }
  else if (registerValue == 8192)
  {
    // disable after charge
    evseEnable = 1;
  }
  else
  {
    evseEnable = 255;
  }
}
// Amperage accepted : 0 (no power) or from EVSE_MIN_AMPS to the hardware limit of the EVSE
bool evsePowerIsValid(int power)
{
  int maxPower = evseHardwareLimit;
  if (maxPower <= 0) { maxPower = EVSE_MAX_AMPS; }

  if (power == 0) { return true; }
  return (power >= EVSE_MIN_AMPS && power <= maxPower);
}
// Parse an amperage given as text. Return -1 if it is not a number
int evsePowerParse(String value)
{
  value.trim();
  if (value.length() == 0 || value.length() > 3) { return -1; }
  for (unsigned int i = 0; i < value.length(); i++)
  {
    if (!isDigit(value.charAt(i))) { return -1; }
  }
  return value.toInt();
}
bool evseUpdatePower(int power)
{
  if (!evsePowerIsValid(power))
  {
    Serial.print(F("Amperage refused : ")); Serial.println(power);
    return false;
  }

  evseWrite("currentLimit", power);
  evseCurrentLimit = power;
  
  evseWrite("powerOn", power);
  evsePowerOnLimit = power;

  return true;
}
void evseWrite(String evseRegister, int value)
{
   int RegisterToWriteIn;
   if (evseRegister == "currentLimit")
   {
        Serial.print(F("Current limit : ")); Serial.println(value);
        RegisterToWriteIn = 1000;
   }
   else if (evseRegister == "powerOn")
   {
        Serial.print(F("Power On : ")); Serial.println(value);
        RegisterToWriteIn = 2000;
   }
   else if (evseRegister == "modbus")
   {
        Serial.print(F("Set Modbus communication : ")); Serial.println(value);
        RegisterToWriteIn = 2001;
   }
   else if (evseRegister == "minAmpsValue")
   {
        // value can be 0-1-2-3-4-5
        // default 5. Need to set 0 for set currentLimit to 0A
        Serial.print(F("authorize min Amp : ")); Serial.println(value);
        RegisterToWriteIn = 2002; 
   }
   else if (evseRegister == "evseStatus")
   {
	int valueToWrite;
	if (value == EVSE_ACTIVE)
	{
		valueToWrite = 0;
                if (relayOutput)
                {
                   // There is a bug in simpleEVSE. If the EVSE is disable and the car
                   // is plug for more than 15 mins, when we active the EVSE, nothing happens.
                   // So we will cut the link between EVSE and CAR for 2 sec for init.

		   evseStatusCheck();
                   if (evseStatus < 3) // check that car is not charging
                   {
                     digitalWrite(relayOutput, HIGH);
                     delay(1000);
                     digitalWrite(relayOutput, LOW);
                     delay(1000);
                   }
                }
	}
	else if (value == EVSE_INACTIVE)
        {
                // valueToWrite = 8192; //-- disable EVSE after charge
                valueToWrite = 16384; //-- disable EVSE
        }
	else
	{
		Serial.println(F("evseStatus not correct"));
		return;
	}

	value = valueToWrite;
	Serial.print(F("evseStatus, write value into 2005 register : ")); Serial.println(value);
	RegisterToWriteIn = 2005;
   }
   else
   {

    Serial.println(F("No register given... exit"));
    return;
  }

  String messageToLog = "Write register : "; messageToLog += RegisterToWriteIn; messageToLog += F(" - value : "); messageToLog += value ;
  logger(messageToLog);

  node.setTransmitBuffer(0, value);
  node.writeMultipleRegisters(RegisterToWriteIn, 1);

  evseReload();
}




// ********************************************
// Hardware Button
// ********************************************
int checkButton()
{
  int buttonPress = 0;
  int pressType   = 0;
  buttonPress = digitalRead(inPin);

  if (buttonPress == LOW)
  {
    // button is press

    // button need to be released to count again
    if (buttonPressed == 0)
    {
      Serial.println(F("Button press"));
      buttonCounter++;
      Serial.print(F("Count : ")); Serial.println(buttonCounter);
      delay(100);
      if (buttonCounter > 3)
      {
        pressType = 2; // long press > 3sec
        buttonCounter = 0;
        buttonPressed = 1;
      }
      else
      {
        pressType = 3; // pressing
      }
    }
  }
  else
  {
    if (buttonCounter > 0)
    {
      // Short press
      Serial.println(F("Reset counter"));
      buttonCounter = 0;
      pressType = 1;
    }
    buttonPressed = 0;
  }

  return pressType;
}





//
//
// File and config manipulation
//
//


void consumptionSave()
{
  dataJsonConsumption = "";
  serializeJson(jsonConsumption, dataJsonConsumption);

  if (DEBUG) {
    Serial.print(F("write consumption : "));
    Serial.println(dataJsonConsumption);
  }

  storageWrite("/consumption.json", dataJsonConsumption);
}

String configSerialize()
{
  String dataJsonConfig;
  DynamicJsonDocument jsonConfig(800);
  JsonObject jsonConfigWifi     = jsonConfig.createNestedObject("wifi");
  JsonArray jsonConfigWifiList  = jsonConfigWifi.createNestedArray("list");;
  JsonObject jsonConfigEvse     = jsonConfig.createNestedObject("evse");
  

  jsonConfig["alreadyStart"]   = softConfig.alreadyStart;
  jsonConfig["softName"]       = softConfig.softName;
  jsonConfig["softVersion"]    = softConfig.softVersion;
  jsonConfigWifi["enable"]     = softConfig.wifi.enable;
  jsonConfigWifi["prefered"]   = softConfig.wifi.prefered;
  jsonConfigWifi["nextRecord"] = softConfig.wifi.nextRecord;
  jsonConfigEvse["autoStart"]  = softConfig.evse.autoStart;

  for (int i=0; i < WIFINUMBER ; i++)
  {
	JsonObject wifiInfo = jsonConfigWifiList.createNestedObject();
	wifiInfo["ssid"]     = softConfig.wifi.list[i].ssid; 
	wifiInfo["password"] = softConfig.wifi.list[i].password; 
  }

  serializeJson(jsonConfig, dataJsonConfig);

  return dataJsonConfig;
}


bool configSave()
{
  String dataJsonConfig = configSerialize();
  bool fnret = storageWrite("/config.json", dataJsonConfig);
  
  if (DEBUG) 
  {
    Serial.print(F("write config : "));
    Serial.println(dataJsonConfig);
    Serial.print(F("Return of write : ")); Serial.println(fnret);
  }

  return fnret;
}

bool configRead(config &ConfigTemp, char *fileName )
{
  String dataJsonConfig;
  DynamicJsonDocument jsonConfig(800);

  dataJsonConfig = storageRead(fileName);

  DeserializationError jsonError = deserializeJson(jsonConfig, dataJsonConfig);
  if (jsonError)
  {
    Serial.println(F("Got Error when deserialization : ")); //Serial.println(jsonError);
    Serial.print(F("deserializeJson() failed: "));
    Serial.println(jsonError.c_str());
    return false;
    // Getting error when deserialise... I don know what to do here...
  }

  ConfigTemp.alreadyStart    = jsonConfig["alreadyStart"];
  ConfigTemp.softName        = jsonConfig["softName"].as<String>();
  ConfigTemp.softVersion     = jsonConfig["softVersion"].as<String>();
  ConfigTemp.wifi.enable     = jsonConfig["wifi"]["enable"];
  ConfigTemp.wifi.prefered   = jsonConfig["wifi"]["prefered"];
  ConfigTemp.wifi.nextRecord = jsonConfig["wifi"]["nextRecord"];
  ConfigTemp.evse.autoStart  = jsonConfig["evse"]["autoStart"];

  for (int i=0; i < WIFINUMBER ; i++)
  {
        ConfigTemp.wifi.list[i].ssid     = jsonConfig["wifi"]["list"][i]["ssid"].as<String>();
        ConfigTemp.wifi.list[i].password = jsonConfig["wifi"]["list"][i]["password"].as<String>();
  }

  return true;

}

void configDump(config ConfigTemp)
{
  Serial.println(F("wifi data :"));
  Serial.print(F("  - enable : ")); Serial.println(ConfigTemp.wifi.enable);
  Serial.print(F("  - prefered : ")); Serial.println(ConfigTemp.wifi.prefered);
  Serial.print(F("  - nextRecord : ")); Serial.println(ConfigTemp.wifi.nextRecord);
  Serial.println(F("   - list:"));
  for (int i=0; i < WIFINUMBER ; i++)
  {
    Serial.print(F("    - ")); Serial.print(softConfig.wifi.list[i].ssid); Serial.print(F(" / ")); Serial.println(softConfig.wifi.list[i].password);
  }
  Serial.println(F("evse data :"));
  Serial.print(F("  - autostart : ")); Serial.println(ConfigTemp.evse.autoStart);
  Serial.println(F("General data :"));
  Serial.print(F("  - alreadyStart : ")); Serial.println(ConfigTemp.alreadyStart);
  Serial.print(F("  - softName : ")); Serial.println(ConfigTemp.softName);
}







// ********************************************
// SCREEN Functions
// ********************************************

void screenDefault(int page)
{
  Serial.println(F("enter screen default"));

  lcd.clear();
  lcd.home();

  String statusLine3;
  String statusLine1;
  String statusLine2;

  Serial.print(F("evseStatus : ")); Serial.println(evseStatus);

  switch (evseStatus)
  {
    case 0:
      statusLine1 = "                   "; statusLine2 = " EVSE not connected"; statusLine3 = "";
      break;
    case 1:
      statusLine1 = " ---- bicoque ---- "; statusLine2 = "Station de recharge "; statusLine3 = "  Attente vehicule";
      break;
    case 2:
      statusLine1 = "  Vehicule present";
      if (softConfig.evse.autoStart == 1)
      {
        statusLine2 = "                   "; statusLine3 = "     attente prog EV";
      }
      else
      {
        statusLine2 = " Lancer la charge ?"; statusLine3 = "          Long press";
      }
      break;
    case 3:
      statusLine1 = "   Chargement..."; statusLine2 = "Arreter la charge ?"; statusLine3 = "          Long press";
      break;
    case 4:
      statusLine1 = "   Chargement..."; statusLine2 = "Arreter la charge ?"; statusLine3 = "          Long press";
      break;
  }


  switch (page)
  {
    case 0:
      lcd.setCursor(0, 0);
      lcd.print(statusLine1);
      lcd.setCursor(0, 2);
      lcd.print(statusLine2);
      lcd.setCursor(0, 3);
      lcd.print(statusLine3);
      break;
    case 1:
      lcd.setCursor(0, 0); lcd.print(F("Wifi Power : ")); lcd.print(WiFi.RSSI());
      lcd.setCursor(0, 1); lcd.print(F("IP: ")); lcd.print(ip);
      lcd.setCursor(0, 2); lcd.print(F("Amps : ")); lcd.print(evseCurrentLimit); lcd.print(F("A"));
      lcd.setCursor(0, 3); lcd.print(F("Conso: ")); lcd.print(int(consumptionTotal / 1000)); lcd.print(F("kWh"));
      break;
    case 2:
      lcd.setCursor(0, 2); lcd.print(F("   SETTINGS"));
      break;
  }
}

// ********************************************
// WebServer
// ********************************************
void webRoot() {
  String message = "<!DOCTYPE HTML>";
  message += F("<html>");

  message += F("Bicoque EVSE v");
  message += SOFT_VERSION;
  message += F(" <a href='/reload'>reload</a> ");
  message += F("<br><br>");

  message += F("Hardware Limit : "); message += evseHardwareLimit; message += F("A<br>");
  message += F("On power on Limit : "); message += evsePowerOnLimit; message += F("A<br>");
  message += F("Actual Limit : "); message += evseCurrentLimit; message += F("A<br>");
  message += F("EVSE status : ");
  message += evseGetStatusName( evseStatus );
  message += F("<br><br>");

  message += F("Wifi power : "); message += WiFi.RSSI(); message += F("<br>");
  message += F("Wifi power : "); message += wifiPower(); message += F("<br>");
  message += F("<br>");

  message += F("</html>");
  server.send(200, "text/html", message);
}

// --------------- webDebug
void webDebug()
{
  // get all infos from registers
  evseAllInfo();

  String message = "<!DOCTYPE HTML>";
  message += F("<html>");

  message += F("Bicoque EVSE - debug -<a href='/reload'>reload</a> ");
  message += F("<br><br>\n");

  int itemsToPrint = NUMITEMS(evseRegisters);
  for ( int i = 0 ; i < itemsToPrint ; i++)
  {
    message += evseRegisters[i]; message += F("<br>\n");
  }
  message += F("<br>\n");

  message += F("<form action='/write' method='GET'>Amperage (0 or 5 to hardware limit): <input type=text name=amperage><input type=submit></form><br>\n");
  message += F("<form action='/write' method='GET'>Modbus (0-1) : <input type=text name=modbus><input type=submit></form><br>\n");
  message += F("<form action='/write' method='GET'>Raw write : Register : <input type=text name=register> / Value : <input type=text name=value><input type=submit></form><br>\n");
  message += F("<form action='/write' method='GET'>Start Charging: <input type=hidden name=chargeon value=yes><input type=submit></form><br>\n");
  message += F("<form action='/write' method='GET'>Stop Charging: <input type=hidden name=chargeoff value=yes><input type=submit></form><br>\n");
  message += F("<br><br>\n");
  message += F("<a href='/reboot'>Reboot device</a><br>\n");

  message += F("</html>\n");
  server.send(200, "text/html", message);
}
void webJsonInfo()
{

  long timestamp = int(millis() / 1000);

  String message;
  message.reserve(700);
  message = "{\n  \"version\": \""; message += SOFT_VERSION; message += F("\",\n");
  //message += F("  \"\": \""); message += ; message += F("\",\n");

  message += F("  \"powerHardwareLimit\": \""); message += evseHardwareLimit; message += F("\",\n");
  message += F("  \"powerOn\": \""); message += evsePowerOnLimit; message += F("\",\n");
  message += F("  \"currentLimit\": \""); message += evseCurrentLimit; message += F("\",\n");
  message += F("  \"consumptionLastCharge\": \""); message += consumptionLastCharge ; message += F("\",\n");
  message += F("  \"consumptionLastTime\": \""); message += consumptionLastTime ; message += F("\",\n");
  message += F("  \"consumptionCounter\": \""); message += consumptionCounter ; message += F("\",\n");
  message += F("  \"consumptions\": \""); message += consumptionTotal ; message += F("\",\n");
  message += F("  \"consumptionActual\": \""); message += consumptionActual ; message += F("\",\n");
  message += F("  \"wifiSignal\": \""); message += WiFi.RSSI(); message += F("\",\n");
  message += F("  \"wifiPower\": \""); message += wifiPower() ; message += F("\",\n");
  message += F("  \"uptime\": \""); message += timestamp ; message += F("\",\n");
  message += F("  \"time\": \""); message += timeClient.getEpochTime() ; message += F("\",\n");
  message += F("  \"statusName\": \""); message += evseGetStatusName( evseStatus ) ; message += F("\",\n");
  message += F("  \"enable\": \""); message += evseEnable ; message += F("\",\n");


  message += F("  \"status\": \""); message += evseStatus; message += F("\"\n");
  message += F("}");

  server.send(200, "application/json", message);
}
void webReboot()
{
  String message = "<!DOCTYPE HTML>";
  message += F("<html>");
  message += F("Reboot in progress...<b>");
  message += F("</html>\n");
  server.send(200, "text/html", message);
  delay(1000);

  ESP.restart();
}

void webApiStatus()
{
  String message = "{";

  String statusToSend = "on";
  if (evseEnable == 0)
  {
    statusToSend = "off";
  }


  if ( server.method() == HTTP_GET )
  {
    message += F("\"value\":\""); message += statusToSend ; message += F("\",");
    message += F("\"statusCar\":\""); message += evseGetStatusName( evseStatus ) ; message += F("\"}");
  }
  else
  {
    // For POST
    DeserializationError error = deserializeJson(jsonBuffer, server.arg(0));
    if (error)
    {
      message += F("\"message\": \"JSON parsing failed!\"\n}\n");
    }
    else
    {
      String actionValue = jsonBuffer["action"];
      if (actionValue == "on")
      {
        evseWrite("evseStatus", EVSE_ACTIVE);
        message += F("  \"msg\": \"Write on done : "); message += actionValue ; message += F("\",\n");
      }
      if (actionValue == "off")
      {
        evseWrite("evseStatus", EVSE_INACTIVE);
        message += F("  \"msg\": \"Write off done : "); message += actionValue ; message += F("\",\n");
      }
      message += F("  \"action\": \""); message += actionValue ; message += F("\"\n}\n");
    }
  }

  server.send(200, "application/json", message);
}

void webApiPower()
{
  String message = "{\n";
  int httpCode   = 200;

  if ( server.method() == HTTP_GET )
  {
    message += F("  \"status\": \""); message += evseCurrentLimit ; message += F("\"\n}\n");
  }
  else
  {
    // For POST
    DeserializationError error = deserializeJson(jsonBuffer, server.arg(0));
    if (error)
    {
      message += F("\"message\": \"JSON parsing failed!\"\n}\n");
    }
    else
    {
      // "action" is mandatory and must be a number (16 or "16")
      JsonVariant action = jsonBuffer["action"];
      int actionValue    = -1;
      if (action.is<int>())
      {
        actionValue = action.as<int>();
      }
      else if (action.is<const char*>())
      {
        actionValue = evsePowerParse(action.as<const char*>());
      }

      if (actionValue >= 0 && evseUpdatePower(actionValue))
      {
        message += F("  \"action\": \""); message += actionValue ; message += F("\"\n}\n");
      }
      else
      {
        httpCode = 400;
        message += F("  \"message\": \"Amperage not valid. Use 0 or a value between "); message += EVSE_MIN_AMPS;
        message += F(" and "); message += evseHardwareLimit; message += F("\"\n}\n");
      }
    }
  }

  server.send(httpCode, "application/json", message);
}


void webApiConfig()
{
  String dataJsonConfig = configSerialize();
  server.send(200, "application/json", dataJsonConfig);
}





void webNotFound() {
  String message = "File Not Found\n\n";
  message += F("URI: ");
  message += server.uri();
  message += F("\nMethod: ");
  message += (server.method() == HTTP_GET) ? "GET" : "POST";
  message += F("\nArguments: ");
  message += server.args();
  message += F("\n");
  for (uint8_t i = 0; i < server.args(); i++) {
    message += " Name: " + server.argName(i) + " - Value: " + server.arg(i) + "\n";
  }
  server.send(404, "text/plain", message);
}
void webReload()
{
  evseReload();
  webRoot();

}
void webWrite()
{
  String message;

  String chargeOn       = server.arg("chargeon");
  String chargeOff      = server.arg("chargeoff");
  String amp            = server.arg("amperage");
  String modbus         = server.arg("modbus");
  String qstatus        = server.arg("status");
  String registerNumber = server.arg("register");
  String value          = server.arg("value");
  String autoStart      = server.arg("autostart");
  String wifiEnable     = server.arg("wifienable");
  String alreadyBoot    = server.arg("alreadyboot");
  String relay          = server.arg("relay");

  String clearAll       = server.arg("clearall");
  String setConsumption = server.arg("setConsumption");


  if (autoStart != "")
  {
    softConfig.evse.autoStart = false;
    if (autoStart == "1") { softConfig.evse.autoStart = true; }
    configSave();
  }

  if ( wifiEnable != "")
  {
    softConfig.wifi.enable = false;
    if ( wifiEnable == "1") { softConfig.wifi.enable = true; }
    configSave();
  }

  if ( alreadyBoot != "")
  {
    softConfig.alreadyStart = false;
    if ( alreadyBoot == "1") { softConfig.alreadyStart = true; }
    configSave();
  }


  if (amp != "")
  {
    message += F("amp found\n");
    int tempAmp = evsePowerParse(amp);
    message += F("amp = ");
    message += amp;
    message += F("\n");
    if (tempAmp >= 0 && evseUpdatePower(tempAmp))
    {
      message += F("Update Power in normal state\n");
    }
    else
    {
      message += F("Amperage not valid. Nothing done\n");
    }
  }

  if (modbus != "")
  {
    message += F("modbus found : -"); message += modbus; message += F("-\n");
    evseWrite("modbus", modbus.toInt());
  }
  if (qstatus != "")
  {
    message += F("qstatus found : -"); message += qstatus; message += F("-\n");
    evseStatus = qstatus.toInt();
    Serial.print(F("Set evseStatus to : ")); Serial.println(evseStatus);
  }
  if (chargeOn != "")
  {
    message += F("chargeOn found : -"); message += chargeOn; message += F("-\n");
    evseWrite("evseStatus", EVSE_ACTIVE);
  }
  if (chargeOff != "")
  {
    message += F("chargeOff found : -"); message += chargeOff; message += F("-\n");
    evseWrite("evseStatus", EVSE_INACTIVE);
  }
  if (registerNumber != "" && value != "")
  {
    message += F("registerNumber found : -"); message += registerNumber ; message += F("-\n");
    node.setTransmitBuffer(0, value.toInt());
    node.writeMultipleRegisters(registerNumber.toInt(), 1);
  }

  if (relay != "")
  {
    message += F("relay action found : -"); message += relay ; message += F("-\n");
    if (relayOutput)
    {
      if (relay == "off")
      {
      	digitalWrite(relayOutput, HIGH);
      }
      else if (relay == "on")
      {
      	digitalWrite(relayOutput, LOW);
      }
      else
      {
      	digitalWrite(relayOutput, HIGH);
        delay(500);
      	digitalWrite(relayOutput, HIGH);
        delay(500);
      	digitalWrite(relayOutput, HIGH);
        delay(500);
      	digitalWrite(relayOutput, HIGH);
        delay(500);

        digitalWrite(relayOutput, LOW);
        delay(500);
        digitalWrite(relayOutput, LOW);
        delay(500);
        digitalWrite(relayOutput, LOW);
        delay(500);
        digitalWrite(relayOutput, LOW);
        delay(500);
      }
    }
  }


  if (clearAll == "yes")
  {
    message += F("clear all stats. removed");
  }

  if (setConsumption != "")
  {
    message += F("Consumption set to "); message += setConsumption ; message += F("-\n");
    // Update the value in memory too, or it will be overwritten by the next save
    consumptionTotal     = setConsumption.toInt();
    consumptionTotalTemp = 0;
    jsonConsumption["lastCharge"] = consumptionLastCharge;
    jsonConsumption["total"]      = consumptionTotal;
    consumptionSave();
  }

  Serial.println(F("Write done"));
  message += F("Write done...\n");
  server.send(200, "text/plain", message);
}
void webInitRoot()
{
  String wifiList = wifiScan();
  String message = "<!DOCTYPE HTML>";
  message += F("<html>");

  message += F("Bicoque EVSE");
  message += F("<br><br>\n");

  message += F("Please configure your Wifi : <br>\n");
  message += F("<p>\n");
  message += wifiList;
  message += F("</p>\n<form method='get' action='setting'><label>SSID: </label><input name='ssid' length=32><input name='pass' length=64><input type='submit'></form>\n");
  message += F("</html>\n");
  server.send(200, "text/html", message);
}
void webInitSetting()
{
  String content;
  int statusCode;
  String qsid = server.arg("ssid");
  String qpass = server.arg("pass");
  if (qsid.length() > 0 && qpass.length() > 0)
  {
    Serial.print(F("Debug : qsid : "));Serial.println(qsid);
    Serial.print(F("Debug : qpass : "));Serial.println(qpass);
    softConfig.wifi.list[softConfig.wifi.nextRecord ].ssid     = qsid;
    softConfig.wifi.list[softConfig.wifi.nextRecord ].password = qpass;
    softConfig.wifi.prefered                                   = softConfig.wifi.nextRecord;
    softConfig.wifi.nextRecord ++;
    if (softConfig.wifi.nextRecord >= WIFINUMBER ) { softConfig.wifi.nextRecord = 0; }
    softConfig.wifi.enable   = 1;
    configSave();

    content = "{\"Success\":\"saved to eeprom... reset to boot into new wifi\"}";
    statusCode = 200;
  }
  else
  {
    content = "{\"Error\":\"404 not found\"}";
    statusCode = 404;
    Serial.println(F("Sending 404"));
  }
  server.send(statusCode, "application/json", content);
}


// Page sent when the web files are not (yet) on SPIFFS
const char PAGE_FALLBACK[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html>
<head><meta name="viewport" content="width=device-width, initial-scale=1"><title>bicoqueEVSE</title></head>
<body style="font-family: sans-serif; margin: 20px;">
<h2>bicoqueEVSE</h2>
<p>Les pages web ne sont pas installees sur la borne.</p>
<p>La borne reste pilotable avec le bouton et l'API.</p>
<ul>
<li><a href="/wifi">Configurer le wifi</a></li>
<li><a href="/fs/webupdate">Telecharger les pages web</a> (connexion internet necessaire)</li>
<li><a href="/debug">Debug</a></li>
<li><a href="/jsonInfo">Etat (json)</a></li>
</ul>
</body>
</html>
)rawliteral";

// Send a page stored on SPIFFS, or the fallback page if the file is not there
void webPage(const char *fileName)
{
  File file = SPIFFS.open(fileName, "r");
  if (file && file.size() > 0)
  {
    server.streamFile(file, "text/html");
    file.close();
    return;
  }
  if (file) { file.close(); }

  server.send_P(200, "text/html", PAGE_FALLBACK);
}
void web_config()
{
  webPage("/web/config.html");
}
void web_index()
{
  webPage("/web/index.html");
}


// Storage webserver functions
// Download a file from BASE_URL to SPIFFS.
// The previous file is replaced only if the download is complete.
bool updateWebServerFile(String fileName)
{
    HTTPClient httpClient;
    String urlTemp = BASE_URL;
    if (fileName.startsWith("/")) { urlTemp += fileName.substring(1); }
    else                          { urlTemp += fileName; }

    if (DEBUG)
    {
      Serial.print(F("updateWebServerFiles : Url for external use : ")); Serial.println(urlTemp);
    }

    httpClient.begin(urlTemp);
    int httpResponseCode = httpClient.GET();
    if (httpResponseCode != HTTP_CODE_OK)
    {
      Serial.print(F("Download failed. Http code : ")); Serial.println(httpResponseCode);
      httpClient.end();
      return false;
    }

    int sizeExpected = httpClient.getSize(); // -1 if the server does not give it
    Serial.print(F("Size from file : ")); Serial.println(sizeExpected);

    File file = SPIFFS.open(WEB_FILES_TMP, "w");
    if (!file)
    {
      httpClient.end();
      return false;
    }
    int bytesWritten = httpClient.writeToStream(&file);
    file.close();
    httpClient.end();

    Serial.print(F("BytesWritten : ")); Serial.println(bytesWritten);

    if (bytesWritten <= 0 || (sizeExpected >= 0 && bytesWritten != sizeExpected))
    {
      // Incomplete : keep the previous file
      SPIFFS.remove(WEB_FILES_TMP);
      return false;
    }

    SPIFFS.remove(fileName);
    return SPIFFS.rename(WEB_FILES_TMP, fileName);
}

// Download the web files which are missing. All of them if force is set,
// or if they were downloaded by another version of the firmware.
// Return true if all the files are there.
bool webFilesUpdate(bool force)
{
  String versionFiles = storageRead(WEB_FILES_VERSION);
  versionFiles.trim();
  bool refresh = force || (versionFiles != SOFT_VERSION);
  bool allOk   = true;

  for (unsigned int i = 0; i < NUMITEMS(webFiles); i++)
  {
    if (refresh || !SPIFFS.exists(webFiles[i]))
    {
      if (!updateWebServerFile(webFiles[i])) { allOk = false; }
    }
  }

  if (allOk && versionFiles != SOFT_VERSION)
  {
    storageWrite(WEB_FILES_VERSION, SOFT_VERSION);
  }

  return allOk;
}

void webFsDir()
{
  String directory    = server.arg("directory");

  String message = storageDir(directory);
  server.send(200, "text/html", message);
}
void webFsRead()
{
  String file    = server.arg("file");

  String message = storageRead(file);
  server.send(200, "text/html", message);
}
void webFsDel()
{
  String file    = server.arg("file");

  storageDel(file);
  server.send(200, "text/html", "done");
}
void webFsDownload()
{
  String file    = server.arg("file");

  if (updateWebServerFile(file))
  {
    server.send(200, "text/html", "done");
  }
  else
  {
    server.send(500, "text/html", "error");
  }
}
void webFsWebUpdate()
{
  // Force the download of all the web files
  if (webFilesUpdate(true))
  {
    server.send(200, "text/html", "done. <a href='/'>Retour</a>");
  }
  else
  {
    server.send(500, "text/html", "error. <a href='/'>Retour</a>");
  }
}


















// ------------------------------
// Wifi
// ------------------------------
bool wifiConnectSsid(const char* ssid, const char* password)
{
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  int c = 0;
  Serial.println(F("Waiting for Wifi to connect"));
  while ( c < 80 ) {
    if (WiFi.status() == WL_CONNECTED) {
      return true;
    }
    delay(500);
    Serial.print(WiFi.status());
    c++;
  }
  Serial.println(F(""));
  Serial.println(F("Connect timed out"));
  return false;
}
// Return true if at least one ssid is configured
bool wifiHasConfig()
{
  for (int i = 0; i < WIFINUMBER; i++)
  {
    if (softConfig.wifi.list[i].ssid.length() > 0) { return true; }
  }
  return false;
}

// Search a configured ssid into the last scan result. Prefered one first.
// Return the index into softConfig.wifi.list or -1 if nothing found
int wifiFindKnownNetwork(int networksFound)
{
  int prefered = softConfig.wifi.prefered;
  if (prefered < 0 || prefered >= WIFINUMBER) { prefered = 0; }

  for (int k = 0; k < WIFINUMBER; k++)
  {
    int i = (prefered + k) % WIFINUMBER;
    if (softConfig.wifi.list[i].ssid.length() == 0) { continue; }

    for (int j = 0; j < networksFound; j++)
    {
      if (softConfig.wifi.list[i].ssid == WiFi.SSID(j)) { return i; }
    }
  }
  return -1;
}

// Standalone mode : open the AP used to configure the wifi.
// STA stay enable to be able to scan and reconnect.
void wifiStartAp()
{
  if (wifiApActive) { return; }

  if (DEBUG) { Serial.println(F("Wifi: start AP mode")); }
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(wifiApSsid);
  ip = WiFi.softAPIP();
  wifiApActive = true;
}
void wifiStopAp()
{
  if (!wifiApActive) { return; }

  if (DEBUG) { Serial.println(F("Wifi: stop AP mode")); }
  WiFi.softAPdisconnect(true);
  wifiApActive = false;
}

// Called once from setup(). Can block (wait for scan and connection)
void wifiSetup()
{
  if ( DEBUG ) { Serial.println(F("Enter wifi config")); }
  lcd.setCursor(1, 1);
  lcd.print(F("wifi settings"));
  lcd.setCursor(1, 2);
  lcd.print(F("   connecting..."));

  internetConnection = 0;

  if (softConfig.wifi.enable == 0)
  {
    // Enable Wifi for 10 minutes at startup.
    wifiBootWindow = true;
  }

  if (wifiHasConfig())
  {
    // Wait the end of the scan launched at the beginning of setup()
    unsigned long scanStart = millis();
    while (WiFi.scanComplete() == WIFI_SCAN_RUNNING && (millis() - scanStart) < WIFI_BOOT_SCAN_TIMEOUT)
    {
      delay(100);
    }
    int wifiFound = WiFi.scanComplete();
    int wifiIndex = -1;
    if (wifiFound > 0) { wifiIndex = wifiFindKnownNetwork(wifiFound); }
    WiFi.scanDelete();

    if (DEBUG) { Serial.print(F("Wifi: networks found : ")); Serial.println(wifiFound); }

    if (wifiIndex >= 0)
    {
      if (DEBUG) { Serial.print(F("Wifi: Connecting to '")); Serial.print(softConfig.wifi.list[wifiIndex].ssid); Serial.println(F("'")); }
      WiFi.mode(WIFI_STA);
      WiFi.hostname(SOFT_NAME);
      internetConnection = wifiConnectSsid(softConfig.wifi.list[wifiIndex].ssid.c_str(), softConfig.wifi.list[wifiIndex].password.c_str());
    }
    else
    {
      if (DEBUG) { Serial.println(F("Wifi: no configured ssid found")); }
    }
  }
  else
  {
    if (DEBUG) { Serial.println(F("Wifi config not present")); }
  }

  if (internetConnection)
  {
    if (DEBUG) { Serial.println(F("WiFi connected")); }
    lcd.print(F(" .. ok"));
    ip = WiFi.localIP();
  }
  else
  {
    // No wifi for now : standalone mode. wifiCheck() will retry in loop()
    lcd.setCursor(1, 2);
    lcd.print(F("   standalone mode"));
    wifiStartAp();
    wifiLastScan = millis();
  }
}

// Called from loop(). Never block.
// If wifi is down, scan every WIFI_RETRY_INTERVAL and reconnect as soon as a configured ssid is back.
void wifiCheck()
{
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);

  // Wifi disabled into config : it was only enable for 10 minutes at startup
  if (softConfig.wifi.enable == 0 && wifiBootWindow && millis() > WIFI_BOOT_WINDOW)
  {
    if (DEBUG) { Serial.println(F("Wifi: disabled into config. Shutdown")); }
    WiFi.mode(WIFI_OFF);
    WiFi.disconnect();

    wifiBootWindow     = false;
    wifiScanRunning    = false;
    wifiApActive       = false;
    internetConnection = 0;
    networkEnable      = 0;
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
      webFilesCheckPending = true;
      if (DEBUG) { Serial.print(F("Wifi: connected. IP : ")); Serial.println(ip); }
    }
    return;
  }

  if (internetConnection)
  {
    // Wifi just lost. The SDK try to reconnect by itself, give it one interval before scanning
    internetConnection = 0;
    wifiLastScan       = millis();
    if (DEBUG) { Serial.println(F("Wifi: connection lost")); }
  }

  // Wifi disabled and startup delay is over : nothing to do
  if (softConfig.wifi.enable == 0 && !wifiBootWindow) { return; }

  if (!wifiHasConfig())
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
    if (wifiFound > 0) { wifiIndex = wifiFindKnownNetwork(wifiFound); }
    WiFi.scanDelete();

    if (wifiIndex >= 0)
    {
      // A configured ssid is visible : connect to it. Result is checked on next calls
      if (DEBUG) { Serial.print(F("Wifi: ssid found, connecting to '")); Serial.print(softConfig.wifi.list[wifiIndex].ssid); Serial.println(F("'")); }
      WiFi.hostname(SOFT_NAME);
      WiFi.begin(softConfig.wifi.list[wifiIndex].ssid.c_str(), softConfig.wifi.list[wifiIndex].password.c_str());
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


// ********************************************
// LCD diagnostic : http://<ip>/lcdtest
// Check the I2C bus (levels, scan with normal and swapped pins), then drive the
// screen without the library (backlight blink + text). Report is sent as text.
// ********************************************
int lcdTestErrors = 0;

// Write one byte to the PCF8574 of the screen. Return the I2C status (0 = ack)
uint8_t lcdTestWrite(uint8_t addr, uint8_t value)
{
  Wire.beginTransmission(addr);
  Wire.write(value);
  uint8_t fnret = Wire.endTransmission();
  if (fnret != 0) { lcdTestErrors++; }
  return fnret;
}
// Send 4 bits to the HD44780 (in the high bits of nibble). Usual PCF8574 wiring : P0=RS P1=RW P2=EN P3=backlight P4-P7=D4-D7
void lcdTestNibble(uint8_t addr, uint8_t nibble, uint8_t rs)
{
  uint8_t value = (nibble & 0xF0) | rs | 0x08;
  lcdTestWrite(addr, value);
  lcdTestWrite(addr, value | 0x04);
  delayMicroseconds(1);
  lcdTestWrite(addr, value);
  delayMicroseconds(50);
}
void lcdTestSend(uint8_t addr, uint8_t value, uint8_t rs)
{
  lcdTestNibble(addr, value & 0xF0, rs);
  lcdTestNibble(addr, (value << 4) & 0xF0, rs);
}
void lcdTestRawInit(uint8_t addr)
{
  delay(50);
  lcdTestWrite(addr, 0x08);
  delay(100);
  lcdTestNibble(addr, 0x30, 0); delay(5);
  lcdTestNibble(addr, 0x30, 0); delay(5);
  lcdTestNibble(addr, 0x30, 0); delay(1);
  lcdTestNibble(addr, 0x20, 0);      // 4 bits mode
  lcdTestSend(addr, 0x28, 0);        // 2 lines, 5x8
  lcdTestSend(addr, 0x0C, 0);        // display on, no cursor
  lcdTestSend(addr, 0x01, 0);        // clear
  delay(3);
  lcdTestSend(addr, 0x06, 0);        // entry mode
}
void lcdTestRawPrint(uint8_t addr, uint8_t row, const char *text)
{
  const uint8_t rowOffsets[] = { 0x00, 0x40, 0x14, 0x54 };
  lcdTestSend(addr, 0x80 | rowOffsets[row & 3], 0);
  for (uint8_t i = 0; text[i] != 0 && i < 20; i++)
  {
    lcdTestSend(addr, text[i], 1);
  }
}
// Scan the I2C bus with the given pins. Return the list of addresses which answer
String lcdTestScan(int pinSda, int pinScl, int &found, uint8_t &addrFound, int &busErrors)
{
  String list;
  found     = 0;
  addrFound = 0;
  busErrors = 0;

  Wire.begin(pinSda, pinScl);
  for (uint8_t addr = 1; addr < 127; addr++)
  {
    Wire.beginTransmission(addr);
    uint8_t fnret = Wire.endTransmission();
    if (fnret == 0)
    {
      list += F(" 0x"); list += String(addr, HEX);
      // keep the expected address if it is there, else the first one
      if (found == 0 || addr == LCD_ADDR) { addrFound = addr; }
      found++;
    }
    else if (fnret == 4)
    {
      busErrors++;
    }
    yield();
  }
  if (found == 0) { list = F(" aucune"); }
  return list;
}

// Pull the line low, release it and read it : it only goes back to 1 if something pulls it up
int lcdTestPullup(int pin)
{
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  delay(2);
  pinMode(pin, INPUT);
  delayMicroseconds(500);
  return digitalRead(pin);
}

void webLcdTest()
{
  int hold = server.arg("hold").toInt();
  if (hold <= 0 || hold > 30) { hold = 8; }

  String r;
  r.reserve(2500);
  r += F("bicoqueEVSE - test ecran LCD - firmware "); r += SOFT_VERSION; r += F("\n");
  r += F("Config du firmware : adresse 0x"); r += String(LCD_ADDR, HEX); r += F(", SDA=D2 (GPIO4), SCL=D1 (GPIO5)\n\n");

  // ---- 1. levels of the lines, without driving them
  int levelD2 = lcdTestPullup(LCD_PIN_SDA);
  int levelD1 = lcdTestPullup(LCD_PIN_SCL);
  r += F("1. Resistances de tirage : chaque ligne est mise a 0 puis relachee (attendu : remonte a 1, tiree au + par le module ecran)\n");
  r += F("   D2 (SDA) = "); r += levelD2; r += F("   D1 (SCL) = "); r += levelD1; r += F("\n");
  if (levelD2 == 0 || levelD1 == 0)
  {
    r += F("   => PROBLEME : une ligne ne remonte pas. Ce fil n'arrive pas sur un module ecran alimente (fil coupe, mal branche, ou module sans tirage).\n");
  }
  else
  {
    r += F("   => ok : les deux fils arrivent sur un module alimente.\n");
  }

  // ---- 2. scan with the pins of the firmware
  int foundNormal, errNormal;
  uint8_t addrNormal;
  String listNormal = lcdTestScan(LCD_PIN_SDA, LCD_PIN_SCL, foundNormal, addrNormal, errNormal);
  r += F("\n2. Scan I2C, cablage du firmware (SDA=D2, SCL=D1)\n");
  r += F("   adresses qui repondent :"); r += listNormal; r += F("\n");
  r += F("   etat du bus : "); r += Wire.status(); r += F(" (0 = ok), erreurs de bus : "); r += errNormal; r += F("\n");

  // ---- 3. scan with swapped pins
  int foundSwap, errSwap;
  uint8_t addrSwap;
  String listSwap = lcdTestScan(LCD_PIN_SCL, LCD_PIN_SDA, foundSwap, addrSwap, errSwap);
  r += F("\n3. Scan I2C, fils inverses (SDA=D1, SCL=D2)\n");
  r += F("   adresses qui repondent :"); r += listSwap; r += F("\n");
  r += F("   etat du bus : "); r += Wire.status(); r += F(" (0 = ok), erreurs de bus : "); r += errSwap; r += F("\n");

  // ---- 3b. scan on the neighbour pins D3 (GPIO0) and D4 (GPIO2), in case the wires are not on D1/D2
  const int   otherPins[]  = { LCD_PIN_SCL, LCD_PIN_SDA, 0, 2 };
  const char* otherNames[] = { "D1", "D2", "D3", "D4" };
  int     pinSdaFound = -1, pinSclFound = -1;
  uint8_t addrOther   = 0;
  r += F("\n3b. Scan I2C sur les autres combinaisons de D1, D2, D3, D4\n");
  r += F("   tirage : D3 = "); r += lcdTestPullup(0); r += F("  D4 = "); r += lcdTestPullup(2); r += F(" (ces 2 broches ont un tirage sur la carte, 1 est normal)\n");
  for (int a = 0; a < 4; a++)
  {
    for (int b = 0; b < 4; b++)
    {
      if (a == b || (a < 2 && b < 2)) { continue; } // D1/D2 pairs already done
      int found, err;
      uint8_t addrTmp;
      String list = lcdTestScan(otherPins[a], otherPins[b], found, addrTmp, err);
      if (found > 0)
      {
        r += F("   SDA="); r += otherNames[a]; r += F(" SCL="); r += otherNames[b]; r += F(" :"); r += list; r += F("\n");
        if (pinSdaFound < 0) { pinSdaFound = otherPins[a]; pinSclFound = otherPins[b]; addrOther = addrTmp; }
      }
    }
  }
  if (pinSdaFound < 0) { r += F("   aucune reponse sur ces combinaisons\n"); }
  pinMode(0, INPUT);
  pinMode(2, INPUT);

  // ---- verdict on the bus
  bool    swapped = false;
  uint8_t addr    = 0;
  r += F("\n=> Bilan I2C : ");
  if (foundNormal > 0)
  {
    addr = addrNormal;
    if (addr == LCD_ADDR) { r += F("l'ecran repond a l'adresse et sur les fils attendus. La liaison I2C est bonne.\n"); }
    else                  { r += F("un module repond, mais PAS a l'adresse du firmware. Adresse a utiliser : 0x"); r += String(addr, HEX); r += F("\n"); }
  }
  else if (foundSwap > 0)
  {
    addr    = addrSwap;
    swapped = true;
    r += F("l'ecran ne repond que fils inverses : SDA et SCL sont croises par rapport au firmware (adresse 0x"); r += String(addr, HEX); r += F(").\n");
  }
  else if (pinSdaFound >= 0)
  {
    addr = addrOther;
    r += F("l'ecran repond, mais PAS sur D1/D2 : voir la combinaison de broches au point 3b (adresse 0x"); r += String(addr, HEX); r += F(").\n");
  }
  else
  {
    r += F("AUCUN module ne repond, sur aucune broche ni dans aucun sens.\n");
    if (levelD2 == 1 && levelD1 == 1) { r += F("   Les 2 lignes sont pourtant tirees au + : fils presents, mais la puce I2C du module ne repond pas (module HS, ou alimente sous sa tension mini).\n"); }
    else                              { r += F("   Au moins un fil n'arrive pas au module : verifier les 2 fils D1/D2 et l'alimentation 5V/GND de l'ecran.\n"); }
  }

  // ---- 4. drive the screen without the library
  if (addr != 0)
  {
    if (foundNormal > 0) { Wire.begin(LCD_PIN_SDA, LCD_PIN_SCL); }
    else if (swapped)    { Wire.begin(LCD_PIN_SCL, LCD_PIN_SDA); }
    else                 { Wire.begin(pinSdaFound, pinSclFound); }

    Wire.requestFrom(addr, (uint8_t)1);
    r += F("\n4. Lecture du port du module : ");
    if (Wire.available()) { r += F("0x"); r += String(Wire.read(), HEX); r += F("\n"); }
    else                  { r += F("pas de reponse\n"); }

    lcdTestErrors = 0;
    for (int i = 0; i < 3; i++)
    {
      lcdTestWrite(addr, 0x00); delay(400);
      lcdTestWrite(addr, 0x08); delay(400);
    }
    r += F("5. Retroeclairage : 3 clignotements envoyes, erreurs I2C : "); r += lcdTestErrors; r += F("\n");
    r += F("   A OBSERVER : l'ecran a-t-il clignote 3 fois ?\n");

    lcdTestErrors = 0;
    char line[21];
    lcdTestRawInit(addr);
    lcdTestRawPrint(addr, 0, "TEST LCD DIRECT");
    snprintf(line, sizeof(line), "adresse 0x%02x", addr);
    lcdTestRawPrint(addr, 1, line);
    lcdTestRawPrint(addr, 2, swapped ? "fils INVERSES" : "fils normaux");
    lcdTestRawPrint(addr, 3, "ligne 4 ABCDEFGH1234");
    r += F("6. Texte envoye sans la bibliotheque (4 lignes), erreurs I2C : "); r += lcdTestErrors; r += F("\n");
    r += F("   A OBSERVER pendant "); r += hold; r += F(" s : 'TEST LCD DIRECT' sur la 1ere ligne ?\n");
    r += F("   - texte visible : ecran et cablage bons.\n");
    r += F("   - rectangles pleins ou rien, sans erreur I2C : regler le contraste (potentiometre bleu au dos), ou ecran HS.\n");
    delay(hold * 1000);
  }

  // ---- 5. back to the normal display, with the library
  pinMode(0, INPUT);
  pinMode(2, INPUT);
  Wire.begin(LCD_PIN_SDA, LCD_PIN_SCL);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print(F("TEST LCD LIBRAIRIE"));
  r += F("\n7. Ecran reinitialise avec la bibliotheque du firmware.\n");
  r += F("   A OBSERVER pendant "); r += hold; r += F(" s : 'TEST LCD LIBRAIRIE', puis l'affichage normal.\n");
  if (addr == 0 || swapped || addr != LCD_ADDR || foundNormal == 0)
  {
    r += F("   (rien d'attendu ici : l'ecran ne repond pas a l'adresse et sur les broches du firmware)\n");
  }
  delay(hold * 1000);

  sleepMode      = 0;
  sleepModeTimer = 0;
  screenDefault(page);

  server.send(200, "text/plain", r);

  String messageToLog = "lcdtest: D2="; messageToLog += levelD2; messageToLog += " D1="; messageToLog += levelD1;
  messageToLog += " normal:"; messageToLog += listNormal; messageToLog += " inverse:"; messageToLog += listSwap;
  logger(messageToLog);
}

// --------------------------------
// Update
// --------------------------------
void updateCheck(bool displayScreen)
{
    

    if (displayScreen)
    {
      lcd.setCursor(1, 1);
      lcd.print(F("check update       "));
      delay(1000);
    }
  
    // save power. Only at boot : do not touch the backlight for periodic check (sleep mode)
    if (displayScreen)
    {
      lcd.noBacklight();
    }

    String updateUrl = UPDATE_URL;
    Serial.println(F("Check for new update at : ")); Serial.println(updateUrl);
    ESPhttpUpdate.rebootOnUpdate(1);
    t_httpUpdate_return ret = ESPhttpUpdate.update(updateUrl, SOFT_VERSION);
    //t_httpUpdate_return ret = ESPhttpUpdate.update(updateUrl, ESP.getSketchMD5() );

    Serial.print(F("return : ")); Serial.println(ret);
    switch (ret) {
      case HTTP_UPDATE_FAILED:
        Serial.printf("HTTP_UPDATE_FAILED Error (%d): %s\n", ESPhttpUpdate.getLastError(), ESPhttpUpdate.getLastErrorString().c_str());
        break;

      case HTTP_UPDATE_NO_UPDATES:
        Serial.println(F("HTTP_UPDATE_NO_UPDATES"));
        break;

      case HTTP_UPDATE_OK:
        Serial.println(F("HTTP_UPDATE_OK"));
        break;

      default:
        Serial.print(F("Undefined HTTP_UPDATE Code: ")); Serial.println(ret);
    }

    if (displayScreen)
    {
      lcd.setCursor(1, 1);
      lcd.print(F("update done  "));
      lcd.backlight();
    }

}








// -------------------------------
// Logger function
// -------------------------------
String urlencode(String str)
{
  String encodedString = "";
  char c;
  char code0;
  char code1;
  for (int i = 0; i < str.length(); i++)
  {
    c = str.charAt(i);
    if (c == ' ')
    {
      encodedString += '+';
    }
    else if (isalnum(c))
    {
      encodedString += c;
    }
    else
    {
      code1 = (c & 0xf) + '0';
      if ((c & 0xf) > 9)
      {
        code1 = (c & 0xf) - 10 + 'A';
      }
      c = (c >> 4) & 0xf;
      code0 = c + '0';
      if (c > 9)
      {
        code0 = c - 10 + 'A';
      }
      encodedString += '%';
      encodedString += code0;
      encodedString += code1;
    }
  }

  return encodedString;
}


void logger(String message)
{
  if (internetConnection)
  {
    HTTPClient httpClientPost;
    String urlTemp = BASE_URL;
    urlTemp       += F("log.php");
    String data    = "message=";
    data          += urlencode(message);

    httpClientPost.begin(urlTemp);
    httpClientPost.addHeader("Content-Type", "application/x-www-form-urlencoded");
    httpClientPost.POST(data);
    httpClientPost.end();

  }
}


void setup()
{

  Serial.begin(115200);
  delay(100);
  node.begin(9600);  // Modbus RTU
  delay(100);

  Serial.println(F(""));
  Serial.print(F("Welcome to bicoqueEVSE - ")); Serial.println(SOFT_VERSION);

  // Scan for wifi network
  WiFi.scanNetworks(true,true);



  // relay Init
  if (relayOutput)
  {
    pinMode(relayOutput, OUTPUT);
    digitalWrite(relayOutput, LOW);
  }



  // Screen Init
  lcd.init();
  lcd.backlight();
  uint8_t bell[8]  = {0x4, 0xe, 0xe, 0xe, 0x1f, 0x0, 0x4};
  uint8_t note[8]  = {0x2, 0x3, 0x2, 0xe, 0x1e, 0xc, 0x0};
  uint8_t clock[8] = {0x0, 0xe, 0x15, 0x17, 0x11, 0xe, 0x0};
  uint8_t heart[8] = {0x0, 0xa, 0x1f, 0x1f, 0xe, 0x4, 0x0};
  uint8_t duck[8]  = {0x0, 0xc, 0x1d, 0xf, 0xf, 0x6, 0x0};
  uint8_t check[8] = {0x0, 0x1 , 0x3, 0x16, 0x1c, 0x8, 0x0};
  uint8_t cross[8] = {0x0, 0x1b, 0xe, 0x4, 0xe, 0x1b, 0x0};
  uint8_t retarrow[8] = {  0x1, 0x1, 0x5, 0x9, 0x1f, 0x8, 0x4};
  uint8_t arrow[8] = { 0x0, 0x4, 0x2, 0x1f, 0x2, 0x4 };
  lcd.createChar(0, arrow );
  //lcd.createChar(0, bell);
  lcd.createChar(1, note);
  lcd.createChar(2, clock);
  lcd.createChar(3, heart);
  lcd.createChar(4, duck);
  lcd.createChar(5, check);
  lcd.createChar(6, cross);
  lcd.createChar(7, retarrow);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Booting..."));
  lcd.setCursor(11, 3);
  lcd.print(F("v")); lcd.print(SOFT_VERSION);



  // FileSystem
  if (SPIFFS.begin())
  {
    delay(1000);

    if (DEBUG)
    {
      Serial.println(F("Content of spif FS :"));
      Dir dir = SPIFFS.openDir("/");
      while (dir.next())
      {
        File f = dir.openFile("r");
	Serial.print(dir.fileName());  Serial.print(F(" : ")); Serial.print(f.size()); Serial.println(F("o"));
        f.close();
      }
    }


    // Finish or cancel a write interrupted by a power loss
    storageRecover("/config.json");
    storageRecover("/consumption.json");

    boolean configFileToCreate = 0;
    // check if we have et config file
    if (SPIFFS.exists("/config.json"))
    {
      Serial.println(F("Config.json found. read data"));
      configRead(softConfig, "/config.json" );


      if (softConfig.softName != SOFT_NAME)
      {
        Serial.println(F("Not the same softname"));
        Serial.print(F("Name from configFile : ")); Serial.println(softConfig.softName);
        Serial.print(F("Name from code       : ")); Serial.println(SOFT_NAME);

        // Create a new config file for this new Soft
        configFileToCreate = 1;
      }
      else
      {
 	// For update modifications
	if (softConfig.softVersion < "1.5.07")
 	{
		// Change wifi config. Need to set it them in list
		softConfig.wifi.prefered         = 0;
		softConfig.wifi.nextRecord       = 1;
		softConfig.softVersion           = SOFT_VERSION;
      		for (int i=1; i < WIFINUMBER ; i++)
      		{
        		softConfig.wifi.list[i].ssid     = "";
        		softConfig.wifi.list[i].password = "";
      		}
		configSave();
	}
        else if (softConfig.softVersion != SOFT_VERSION)
 	{
		softConfig.softVersion     = SOFT_VERSION;
		configSave();
	}
      }
    }
    else
    {
      Serial.println(F("Config.json not found."));
      configFileToCreate = 1;
    }


    if (configFileToCreate == 1)
    {
      // No config found.
      // Start in AP mode to configure
      // debug create object here
      Serial.println(F("Create new config File"));
      
      softConfig.wifi.enable     = 1;
      softConfig.wifi.prefered   = 0;
      softConfig.wifi.nextRecord = 0;
      softConfig.evse.autoStart  = 1;
      softConfig.alreadyStart    = 0;
      softConfig.softName        = SOFT_NAME;
      softConfig.softVersion     = SOFT_VERSION;

      for (int i=0; i < WIFINUMBER ; i++)
      {
        softConfig.wifi.list[i].ssid     = "";
        softConfig.wifi.list[i].password = "";
      }

      Serial.println(F("Config.json : load save function"));
      configSave();
    }


    if (SPIFFS.exists("/consumption.json"))
    {
      Serial.println(F("Consumption file found. Read data"));
      dataJsonConsumption = storageRead("/consumption.json");
      DeserializationError jsonError = deserializeJson(jsonConsumption, dataJsonConsumption);
      if (jsonError)
      {
        // Getting error when deserialise... I don know what to do here...
      }

      consumptionLastCharge = jsonConsumption["lastCharge"];
      consumptionTotal      = jsonConsumption["total"];
    }
    else
    {
      Serial.println(F("No consumption file found. Create a new one"));
      consumptionLastCharge  = 0;
      consumptionTotal       = 0;

      jsonConsumption["lastCharge"] = consumptionLastCharge;
      jsonConsumption["total"]      = consumptionTotal;

      consumptionSave();
    }
  }

  if (DEBUG)
  {
    configDump(softConfig);
  }


  if (softConfig.alreadyStart == 0 && softConfig.wifi.enable == 0)
  {
    softConfig.wifi.enable = 1;
  }


  // Define Pins for button
  pinMode(inPin, INPUT_PULLUP);

  //
  // W I F I  part
  //
  // Start wifi config  
  wifiSetup();
  Serial.println(F("End of wifi config"));


  // Start the server
  lcd.setCursor(1, 1);
  lcd.print(F("load webserver"));
  lcd.setCursor(1, 2);
  lcd.print(F("                 "));

  //server.on("/", webRoot);
  server.on("/", web_index);
  server.on("/config", web_config);
  server.on("/reload", webReload);
  server.on("/write", webWrite);
  server.on("/debug", webDebug);
  server.on("/reboot", webReboot);
  server.on("/lcdtest", webLcdTest);
  server.on("/jsonInfo", webJsonInfo);
  server.on("/api/status", webApiStatus);
  server.on("/api/power", webApiPower);
  server.on("/api/config", webApiConfig);

  server.on("/wifi", webInitRoot);
  server.on("/setting", webInitSetting);

  //-- debug / help programming
  server.on("/fs/dir", webFsDir);
  server.on("/fs/read", webFsRead);
  server.on("/fs/del", webFsDel);
  server.on("/fs/download", webFsDownload);
  server.on("/fs/webupdate", webFsWebUpdate);

  server.serveStatic("/web/", SPIFFS, "/web/");

//  server.serveStatic("/", SPIFFS, "/web/index.html");
//  server.serveStatic("/config", SPIFFS, "/web/config.html");

//  server.serveStatic("/web/bootstrap-3.4.1.min.css", SPIFFS, "/web/bootstrap-3.4.1.min.css");
//  server.serveStatic("/web/bootstrap-3.4.1.min.js", SPIFFS, "/web/bootstrap-3.4.1.min.js");
//  server.serveStatic("/web/fontawesome-v5.7.2-all.css", SPIFFS, "/web/fontawesome-v5.7.2-all.css");
//  server.serveStatic("/web/highcharts.js", SPIFFS, "/web/highcharts.js");
//  server.serveStatic("/web/jquery-3.5.1.min.js", SPIFFS, "/web/jquery-3.5.1.min.js");

  server.serveStatic("/fs/config", SPIFFS, "/config.json");



  server.onNotFound(webNotFound);
  server.begin();

  if (DEBUG)
  {
    Serial.print(F("Http: Server started at http://"));
    Serial.print(ip);
    Serial.println(F("/"));
    Serial.print(F("Status : "));
    Serial.println(WiFi.RSSI());
  }


  if (internetConnection)
  {
    if (DEBUG)
    {
      Serial.print(F("Internet Connection is UP : "));
      Serial.println(internetConnection);
    }

    // check update
    updateCheck(1);

    // get time();
    timeClient.begin();

    logger("Starting bicoqueEvse");
    String messageToLog = "ConsoTotalg : "; messageToLog += consumptionTotal; messageToLog += F(" - "); messageToLog += SOFT_VERSION ; messageToLog += F(" "); messageToLog += SOFT_DATE;
    logger(messageToLog);
  }

  lcd.setCursor(1, 1);
  lcd.print(F("init EVSE     "));

  // Read EVSE info
  evseWrite("minAmpsValue", 0);
  evseWrite("modbus", 1);
  evseReload();


  // Screen
  screenDefault(page);

  if (softConfig.alreadyStart == 0)
  {
    softConfig.alreadyStart = 1;
    configSave();
  }


  // Force activating EVSE if autostart is on
  if (softConfig.evse.autoStart == 1)
  {
    evseWrite("evseStatus", EVSE_ACTIVE);
  }

  // Start loop() with the current status : no change to handle at boot
  evseStatusLast = evseStatus;

}


void loop()
{
  // put your main code here, to run repeatedly:
  int timeNow = timeClient.getEpochTime();

  // Check if wifi is not up
  wifiCheck();

  // If we are in menu
  if (internalMode == 1)
  {
    // Menu
    Serial.println(F("Enter Menu"));
    getMenu(0);

    buttonCounter = 0;
    internalMode = 2;
    delay(1000);
    return;
  }
  else if (internalMode == 2)
  {
    int pressButton = 0;
    pressButton = checkButton();
    if (pressButton == 1 || pressButton == 2)
    {
      Serial.print(F("Check button : "));
      Serial.println(pressButton);
      menuTimerIdle = 0;
      getMenu(pressButton);
      if ( pressButton == 2 )
      {
        delay(300);
      }
    }
    else if (pressButton == 0)
    {
      menuTimerIdle++;
      if (menuTimerIdle > 600) // 60 sec
      {
        Serial.println(F("Exit menu from idle"));
        internalMode = 3;
      }
      delay(100);
    }

    return;
  }
  else if (internalMode == 3)
  {
    Serial.println(F("Clear screen"));
    internalMode = 0;
    menuTimerIdle = 0;
    sleepModeTimer = 0;

    screenDefault(page);

    return;
  }


  // if we are not in menu

  // Check Button
  int pressButton;
  pressButton = checkButton();
  if (pressButton > 0)
  {
    if (sleepMode == 1)
    {
      Serial.println(F("Set backlight to on"));
      lcd.backlight();
      sleepMode = 0;
      return;
    }

    if (pressButton == 2)
    {
      if (page == 0)
      {
        if (evseStatus <= 1)
        {
          if (softConfig.evse.autoStart == 1) // We are into autostart mode
          {
            // Go to the menu
            internalMode = 1;
          }
          else // In manuel mode
          {
            // so in long pressed button, need to launch the start
            evseWrite("evseStatus", EVSE_ACTIVE);
          }
        }
        else if (evseStatus == 2) // EV present
        {
          // never be in this case with the firmware we have. but if long press, set current to launch charging
          evseWrite("evseStatus", EVSE_ACTIVE);
        }
        else if (evseStatus >= 3) // Charging
        {
          // Need to stop charging.
          evseWrite("evseStatus", EVSE_INACTIVE);
        }
      }
      else if (page == 2)
      {
        internalMode = 1;
      }

      return;
    }
    else if (pressButton == 1)
    {
      page++;
      if (page >= 3) {
        page = 0;
      }
      screenDefault(page);
    }
  }



  // Compare with the last status handled here, and not with the current one :
  // evseWrite() (button, menu, web) reload evseStatus, and the change must not be lost
  int evseStatusBackup = evseStatusLast;
  // Check EVSE
  if ( evseStatusCounter < 1 )
  {
    evseStatusCheck();
    evseStatusCounter = 20;

    // maybe a connection error
    if (evseStatus == 0)
    {
      //logger("EvseStatus%20is%20set%20to%200");
      // If this the first time we have a problem give 1 chance for next time
      // Maybe we can upgrade to more than 1 try
      if (evseStatusBackup != 0 and evseConnectionProblem < 5)
      {
        evseStatus = evseStatusBackup;
        evseConnectionProblem++;
      }
      else
      {
        evseStatusCounter = 200;
      }
    }
    else
    {
      evseConnectionProblem = 0;
    }
  }
  else
  {
    evseStatusCounter--;
  }

  // check web client connections
  if (networkEnable)
  {
    // check web client connections
    server.handleClient();
  }


  // get stats for power consumption
  if (evseStatus >= 3)
  {

    if (consumptionLastTime == 0)
    {
      // need to decale all int
      // Use millis() and not NTP time : NTP time can jump when wifi come back
      consumptionLastTime = millis();
      if (consumptionLastTime == 0) { consumptionLastTime = 1; }
      statsLastWrite      = consumptionLastTime;
    }
    else
    {
      consumptionActual   = evseCurrentLimit * AC_POWER ;

      unsigned long timestamp = millis(); // We work in milliseconds
      if (timestamp == 0) { timestamp = 1; }
      float consumptionInterval = consumptionActual * (float)( timestamp - consumptionLastTime ) / 3600000.0;

      // To always display the last charge consumption
      if (consumptionLastChargeRunning == 0)
      {
        consumptionLastChargeRunning  = 1;
        consumptionLastCharge         = 0;
      }
      consumptionCounter           += consumptionInterval;
      int consumptionToAdd          = int(consumptionInterval + consumptionTotalTemp);
      consumptionTotalTemp          = consumptionInterval + consumptionTotalTemp - consumptionToAdd;
      consumptionTotal             += consumptionToAdd;
      consumptionLastCharge        += consumptionToAdd;

      // do not write to often. Life of EEPROM is 100K commit.
      // Write every 10mins
      if ( (timestamp - statsLastWrite) > 600000UL )
      {
        // long consumptionToWrite      = int(consumptionTotal/1000);
        // long consumptionToWriteCents = consumptionTotal - (consumptionToWrite * 1000);

        jsonConsumption["lastCharge"] = consumptionLastCharge;
        jsonConsumption["total"]      = consumptionTotal;
        consumptionSave();

        statsLastWrite = timestamp;

        if (DEBUG)
        {
          String messageToLog = "Write.In.Memory.periodic : "; messageToLog += consumptionTotal; messageToLog += F("Wh");
          logger(messageToLog);
        }
      }

      consumptionLastTime = timestamp;
    }
  }
  else
  {
    // EVSE Stop charging
    if (evseStatusBackup >= 3)
    {
      consumptionActual   = evseCurrentLimit * AC_POWER ;

      float consumptionInterval = 0;
      if (consumptionLastTime != 0)
      {
        consumptionInterval = consumptionActual * (float)( millis() - consumptionLastTime ) / 3600000.0;
      }

      consumptionTotal    += int(consumptionInterval + consumptionTotalTemp);
      consumptionCounter   = 0;
      consumptionActual    = 0;
      consumptionLastTime  = 0;
      statsLastWrite       = 0;
      consumptionTotalTemp = 0;

      jsonConsumption["lastCharge"] = consumptionLastCharge;
      jsonConsumption["total"]      = consumptionTotal;
      consumptionSave();

      // long consumptionToWrite      = int(consumptionTotal/1000);
      // long consumptionToWriteCents = consumptionTotal - (consumptionToWrite * 1000);

      String messageToLog = "Write.In.Memory.stop.charging : "; messageToLog += consumptionTotal; messageToLog += F("Wh ");
      logger(messageToLog);
    }
  }




  // From here, this status is handled. If it change below (evseWrite), it will be seen on next loop
  evseStatusLast = evseStatus;

  if (evseStatusBackup != evseStatus)
  {

    // if connection with evse was down
    if (evseStatusBackup == 0)
    {
      evseConnectionProblem = 0;
    }

    String messageToLog = "Changing state from ";
    messageToLog += evseStatusBackup;
    messageToLog += F(" to ");
    messageToLog += evseStatus;
    logger(messageToLog);

    // only remove the power from cable if we unplug the cable.
    // We need it if the car got a programming function to heater or cold the car.
    if (evseStatus == 1)
    {
      consumptionLastChargeRunning = 0;
      if (softConfig.evse.autoStart == 1)
      {
        if (evseEnable == 0)
        {
          evseWrite("evseStatus", EVSE_ACTIVE);
        }
      }
      else
      {
        evseWrite("evseStatus", EVSE_INACTIVE);
      }
    }

    screenDefault(0);

    // awake from sleep mode
    if (sleepMode == 1)
    {
      sleepMode = 0;
      lcd.backlight();
    }
  }




  if (sleepMode == 0)
  {
    sleepModeTimer++;
    if (sleepModeTimer > 1200) // 120 sec
    {
      Serial.println(F("shutdown light on screen"));
      logger("shutdown light on screen");
      lcd.noBacklight();
      sleepModeTimer = 0;
      sleepMode = 1;

    }
  }


  // Web files : download them if they are missing or from another version
  if (webFilesCheckPending && internetConnection)
  {
    webFilesCheckPending = false;
    webFilesUpdate(false);
  }


  //-- To do every hour
  if ( internetConnection and ((timerPerHourLast + 3600) < timeNow) )
  {
    // No update (and reboot) during a charge. Will be done on a next hour
    if (evseStatus < 3)
    {
      updateCheck(0);
    }
    timeClient.update();
    timerPerHourLast = timeNow;
    webFilesCheckPending = true;

    // String messageToLog = "Datalog: temp int: "; messageToLog += temperature; messageToLog += F(" / Temp ext : "); messageToLog += Meteo.temp;
    // logger(messageToLog);
  }



  delay(100); // Wait 1 sec if we are not in sleepMode

}
