#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <TEA5767.h>
#include <LiquidCrystal_I2C.h>
#include "Gesture.h"
#include <esp_wifi.h>
#include <esp_random.h>

const char *ssid = "Secure_ESP32_Gate";
char generated_password[17];

#define MAX_BANNED_CLIENTS 5
struct BannedClient
{
    uint8_t mac[6];
    unsigned long ban_until;
};
BannedClient blacklist[MAX_BANNED_CLIENTS];

String www_username = "";
String www_password = "";
bool isAuthenticated = false;
bool isConnected = false;

String gesturesList[9] = {"DOWN", "UP", "RIGHT", "LEFT", "PUSH", "POLL", "CLOCKWISE", "ANTICLOCKWISE", "WAVE"};
int gesturesActsIds[9] = {1, 2, 3, 4, 5, 6, 7, 8, 0};
int actsIds[8] = {1, 2, 3, 4, 5, 6, 7, 8};

AsyncWebServer server(80);

LiquidCrystal_I2C lcd(0x27, 16, 2);

byte Dynamic[] = {
    B00000,
    B00110,
    B11010,
    B10011,
    B10011,
    B11010,
    B00110,
    B00000};

#define GES_ENTRY_TIME 600
#define GES_QUIT_TIME 800

TEA5767 radio;

float stationsHZ[9] = {96.0, 98.0, 99.3, 101.2, 103.7, 104.1, 104.6, 106.2, 106.7};
String stationsNames[9] = {"Radio 7", "Radio Shanson", "Radio Dacha", "Russkoe radio", "Radio Kurs", "Evropa plyus", "Radio Energy", "Dorozhnoe radio", "Avtoradio"};
int stationsCount = sizeof(stationsNames) / sizeof(stationsNames);

int stationId;
String radioState = "on";
String screenState = "radio";
String RadioLcdText[2];
String DebugLcdText[2];
String soundStatus;

paj7620 Gesture;
paj7620_gesture_t result;
paj7620_gesture_t resetPasswordCombo[6] = {UP, UP, DOWN, DOWN, LEFT, RIGHT};
int comboSuccess = 0;

void generate_secure_password(char *buf, size_t len)
{
    const char charset[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!@#$%^&*";
    for (size_t n = 0; n < len - 1; n++)
    {
        uint32_t r = esp_random() % (sizeof(charset) - 1);
        buf[n] = charset[r];
    }
    buf[len - 1] = '\0';
}

void loadWWWPasswordConfig()
{
    if (LittleFS.exists("/WWWPasswordConfig.json"))
    {
        File WWWPasswordConfigFile = LittleFS.open("/WWWPasswordConfig.json", "r");
        StaticJsonDocument<200> doc;
        deserializeJson(doc, WWWPasswordConfigFile);
        www_username = doc["user"] | "admin";
        www_password = doc["pass"] | "admin";
        WWWPasswordConfigFile.close();
    }
}

void loadGesturesConfig()
{
    if (LittleFS.exists("/gesturesConfig.json"))
    {
        File configFile = LittleFS.open("/gesturesConfig.json", "r");
        StaticJsonDocument<500> doc;
        deserializeJson(doc, configFile);
        gesturesActsIds[0] = doc["DOWN"] | 1;
        gesturesActsIds[1] = doc["UP"] | 2;
        gesturesActsIds[2] = doc["RIGHT"] | 3;
        gesturesActsIds[3] = doc["LEFT"] | 4;
        gesturesActsIds[4] = doc["PUSH"] | 5;
        gesturesActsIds[5] = doc["POLL"] | 6;
        gesturesActsIds[6] = doc["CLOCKWISE"] | 7;
        gesturesActsIds[7] = doc["ANTICLOCKWISE"] | 8;
        gesturesActsIds[8] = doc["WAVE"] | 0;
        configFile.close();
    }
}

void loadRadioConfig()
{
    if (LittleFS.exists("/radioConfig.json"))
    {
        File radioConfigFile = LittleFS.open("/radioConfig.json", "r");
        StaticJsonDocument<200> doc;
        deserializeJson(doc, radioConfigFile);
        stationId = doc["staionId"] | 0;
        soundStatus = doc["soundStatus"] | ")";
        screenState = doc["screenState"] | "radio";
        radioConfigFile.close();
    }
}

void saveWWWPasswordConfig()
{
    File WWWPasswordConfigFile = LittleFS.open("/WWWPasswordConfig.json", "w");
    StaticJsonDocument<200> doc;
    doc["user"] = www_username;
    doc["pass"] = www_password;
    serializeJson(doc, WWWPasswordConfigFile);
    WWWPasswordConfigFile.close();
}

void saveGesturesConfig()
{
    File configFile = LittleFS.open("/gesturesConfig.json", "w");
    StaticJsonDocument<500> doc;
    doc["DOWN"] = gesturesActsIds[0];
    doc["UP"] = gesturesActsIds[1];
    doc["RIGHT"] = gesturesActsIds[2];
    doc["LEFT"] = gesturesActsIds[3];
    doc["PUSH"] = gesturesActsIds[4];
    doc["POLL"] = gesturesActsIds[5];
    doc["CLOCKWISE"] = gesturesActsIds[6];
    doc["ANTICLOCKWISE"] = gesturesActsIds[7];
    doc["WAVE"] = gesturesActsIds[8];
    serializeJson(doc, configFile);
    configFile.close();
}

void saveRadioConfig()
{
    File radioConfigFile = LittleFS.open("/radioConfig.json", "w");
    StaticJsonDocument<200> doc;
    doc["stationId"] = stationId;
    doc["soundStatus"] = soundStatus;
    doc["screenState"] = screenState;
    serializeJson(doc, radioConfigFile);
    radioConfigFile.close();
}

bool checkAuth(AsyncWebServerRequest *request)
{
    if (!isAuthenticated)
    {
        request->redirect("/login.html");
        return false;
    }
    return true;
}

void changeToRadioScreen()
{
    screenState = "radio";
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(RadioLcdText[0]);
    lcd.setCursor(10, 0);
    lcd.write(0);
    lcd.print(soundStatus + " " + "FM");
    lcd.setCursor(0, 1);
    lcd.print(RadioLcdText[1]);
}

void changeToDebugScreen()
{
    screenState = "debug";
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(DebugLcdText[0]);
    lcd.setCursor(0, 1);
    lcd.print(DebugLcdText[1]);
}

void powerOnRadio()
{
    radioState = "on";
    saveRadioConfig();
    if (soundStatus == ")")
    {
        radio.setMute(false);
    }
    lcd.backlight();
    if (screenState == "radio")
    {
        changeToRadioScreen();
    }
    else if (screenState == "debug")
    {
        changeToDebugScreen();
    }
}

void powerOffRadio()
{
    radioState = "off";
    saveRadioConfig();
    radio.setMute(true);
    lcd.clear();
    lcd.noBacklight();
}

void chooseRightStation()
{
    stationId = (stationId + 1) % 7;
    saveRadioConfig();
    RadioLcdText[0] = stationsHZ[stationId];
    RadioLcdText[1] = stationsNames[stationId];
    if (screenState == "radio")
    {
        changeToRadioScreen();
    }
    radio.setFrequency(stationsHZ[stationId] * 100);
}

void chooseLeftStation()
{
    stationId = stationId - 1;
    if (stationId == -1)
        stationId = 6;
    saveRadioConfig();

    RadioLcdText[0] = stationsHZ[stationId];
    RadioLcdText[1] = stationsNames[stationId];
    if (screenState == "radio")
    {
        changeToRadioScreen();
    }
    radio.setFrequency(stationsHZ[stationId] * 100);
}

void muteRadio()
{
    soundStatus = "x";
    saveRadioConfig();
    radio.setMute(true);
    if (screenState == "radio")
    {
        lcd.setCursor(11, 0);
        lcd.print(soundStatus);
    }
}

void unmuteRadio()
{
    soundStatus = ")";
    saveRadioConfig();
    radio.setMute(false);
    if (screenState == "radio")
    {
        lcd.setCursor(11, 0);
        lcd.print(soundStatus);
    }
}

void runAct(int actId)
{
    switch (actId)
    {
    case 1:
        muteRadio();
        break;
    case 2:
        unmuteRadio();
        break;
    case 3:
        chooseRightStation();
        break;
    case 4:
        chooseLeftStation();
        break;
    case 5:
        powerOnRadio();
        break;
    case 6:
        powerOffRadio();
        break;
    case 7:
        changeToDebugScreen();
        break;
    case 8:
        changeToRadioScreen();
        break;
    default:
        break;
    }
}

void onStationConnected(WiFiEvent_t event, WiFiEventInfo_t info)
{
    uint8_t *mac = info.wifi_ap_staconnected.mac;
    uint8_t aid = info.wifi_ap_staconnected.aid;

    for (int i = 0; i < MAX_BANNED_CLIENTS; i++)
    {
        if (memcmp(blacklist[i].mac, mac, 6) == 0 && millis() < blacklist[i].ban_until)
        {
            esp_wifi_deauth_sta(aid);
            return;
        }
    }
    DebugLcdText[0] = "Debug";
    DebugLcdText[1] = "IP 192.168.4.1";
    if (screenState == "debug")
    {
        changeToDebugScreen();
    }
}

void setup_secure_ap()
{
    WiFi.mode(WIFI_AP);

    generate_secure_password(generated_password, 17);
    DebugLcdText[0] = ssid;
    DebugLcdText[1] = generated_password;
    if (screenState == "debug")
    {
        changeToDebugScreen();
    }

    wifi_config_t ap_config = {};

    memcpy(ap_config.ap.ssid, ssid, strlen(ssid));
    memcpy(ap_config.ap.password, generated_password, strlen(generated_password));
    ap_config.ap.ssid_len = strlen(ssid);
    ap_config.ap.channel = 1;
    ap_config.ap.max_connection = 1;
    ap_config.ap.authmode = WIFI_AUTH_WPA3_PSK;
    ap_config.ap.ssid_hidden = 1;
    // ap_config.ap.pmf_cfg.capable = true;
    // ap_config.ap.pmf_cfg.required = true;
    // ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    WiFi.softAP(ssid, generated_password, 1, 1, 4);

    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    esp_wifi_start();
}

void checkGestureCombo()
{
    String saveLcdText = DebugLcdText[1];
    if (result == resetPasswordCombo[comboSuccess])
    {
        comboSuccess++;
        if (screenState == "debug")
        {
            DebugLcdText[1] = "Reset " + String(comboSuccess) + "/6 steps";
            changeToDebugScreen();
            delay(1000);
            DebugLcdText[1] = saveLcdText;
            changeToDebugScreen();
        }
    }
    else
    {
        comboSuccess = 0;
    }
    if (comboSuccess == 6)
    {
        comboSuccess = 0;

        www_username = "admin";
        www_password = "admin";
        saveWWWPasswordConfig();

        stationId = 0;
        soundStatus = ")";
        screenState = "radio";
        saveRadioConfig();

        gesturesActsIds[0] = 1;
        gesturesActsIds[1] = 2;
        gesturesActsIds[2] = 3;
        gesturesActsIds[3] = 4;
        gesturesActsIds[4] = 5;
        gesturesActsIds[5] = 6;
        gesturesActsIds[6] = 7;
        gesturesActsIds[7] = 8;
        gesturesActsIds[8] = 0;
        saveGesturesConfig();

        WiFi.softAPdisconnect(true);
        setup_secure_ap();

        if (screenState == "debug")
        {
            DebugLcdText[1] = "Radio reset";
            changeToDebugScreen();
            delay(1000);
            DebugLcdText[1] = saveLcdText;
            changeToDebugScreen();
        }
    }
}

void setup()
{

    Serial.begin(115200);

    if (!LittleFS.begin(true))
    {
        return;
    }

    loadWWWPasswordConfig();
    loadGesturesConfig();
    loadRadioConfig();

    lcd.init();
    lcd.backlight();
    lcd.createChar(0, Dynamic);

    radio.init();

    radio.setFrequency(stationsHZ[stationId] * 100);
    if (soundStatus == "x")
    {
        radio.setMute(true);
    }

    RadioLcdText[0] = stationsHZ[stationId];
    RadioLcdText[1] = stationsNames[stationId];

    if (screenState == "radio")
    {
        changeToRadioScreen();
    }
    else if (screenState == "debug")
    {
        changeToDebugScreen();
    }
    delay(100);

    WiFi.onEvent(onStationConnected, WiFiEvent_t::ARDUINO_EVENT_WIFI_AP_STACONNECTED);
    setup_secure_ap();

    server.serveStatic("/", LittleFS, "/");

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(!isAuthenticated) request->redirect("/login.html");
        else request->redirect("/menu.html"); });

    server.on("/menu.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(checkAuth(request)) request->send(LittleFS, "/menu.html", "text/html"); });

    server.on("/config.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(checkAuth(request)) request->send(LittleFS, "/config.html", "text/html"); });

    server.on("/actions.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(checkAuth(request)) request->send(LittleFS, "/actions.html", "text/html"); });

    server.on("/password.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(checkAuth(request)) request->send(LittleFS, "/password.html", "text/html"); });

    server.on("/login", HTTP_POST, [](AsyncWebServerRequest *request)
              {
        if(request->hasParam("user", true) && request->hasParam("pass", true)){
            if(request->getParam("user", true)->value() == www_username && 
               request->getParam("pass", true)->value() == www_password){
                isAuthenticated = true;
                request->redirect("/menu.html");
                return;
            }
        }
        request->redirect("/login.html?error=1"); });

    server.on("/logout", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        isAuthenticated = false;
        request->redirect("/login.html"); });

    server.on("/update_cfg", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(!isAuthenticated) { request->send(401); return; }
        for(int i=1; i<=9; i++) {
            String p = "s" + String(i);
            if(request->hasParam(p)) {
                String resultString = request->getParam(p)->value().c_str();
                int resultInt = 0;
                if (resultString == "0") {resultInt = 0;}
                else if (resultString == "1") {resultInt = 1;}
                else if (resultString == "2") {resultInt = 2;}
                else if (resultString == "3") {resultInt = 3;}
                else if (resultString == "4") {resultInt = 4;}
                else if (resultString == "5") {resultInt = 5;}
                else if (resultString == "6") {resultInt = 6;}
                else if (resultString == "7") {resultInt = 7;}
                else if (resultString == "8") {resultInt = 8;}
                gesturesActsIds[i-1] = resultInt;
            }
        }
        saveGesturesConfig();
        if (screenState == "debug") {
          DebugLcdText[1] = "Config saved";
          changeToDebugScreen();  
        }
        
        request->send(200, "text/plain", "OK"); });

    server.on("/run", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if(!isAuthenticated) { request->send(401); return; }
        if(request->hasParam("id")) {
            int actionId = request->getParam("id")->value().toInt();
            runAct(actionId);
            if (screenState == "debug") {
                DebugLcdText[1] = "Act completed";
                changeToDebugScreen();
            }
        }
        request->send(200, "text/plain", "OK"); });

    server.on("/set_pass", HTTP_POST, [](AsyncWebServerRequest *request)
              {
        if(!isAuthenticated) { request->send(401); return; }
        if(request->hasParam("new_user", true) && request->hasParam("new_pass", true)){
            www_username = request->getParam("new_user", true)->value();
            www_password = request->getParam("new_pass", true)->value();
            saveWWWPasswordConfig();
            isAuthenticated = false;
            request->redirect("/login.html?changed=1");
        } });

    server.begin();
}

void loop()
{
    if (Gesture.init())
    {
        if (Gesture.getResult(result))
        {
            switch (result)
            {
            case DOWN:
                delay(GES_ENTRY_TIME);
                Gesture.getResult(result);
                if (result == PUSH)
                {
                    runAct(gesturesActsIds[4]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (result == POLL)
                {
                    runAct(gesturesActsIds[5]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (radioState == "on")
                {
                    runAct(gesturesActsIds[0]);
                    checkGestureCombo();
                }
                break;
            case UP:
                delay(GES_ENTRY_TIME);
                Gesture.getResult(result);
                if (result == PUSH)
                {
                    runAct(gesturesActsIds[4]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (result == POLL)
                {
                    runAct(gesturesActsIds[5]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (radioState == "on")
                {
                    runAct(gesturesActsIds[1]);
                    checkGestureCombo();
                }
                break;
            case RIGHT:
                delay(GES_ENTRY_TIME);
                Gesture.getResult(result);
                if (result == PUSH)
                {
                    runAct(gesturesActsIds[4]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (result == POLL)
                {
                    runAct(gesturesActsIds[5]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (radioState == "on")
                {
                    runAct(gesturesActsIds[2]);
                    checkGestureCombo();
                }
                break;
            case LEFT:
                delay(GES_ENTRY_TIME);
                Gesture.getResult(result);
                if (result == PUSH)
                {
                    runAct(gesturesActsIds[4]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (result == POLL)
                {
                    runAct(gesturesActsIds[5]);
                    checkGestureCombo();
                    delay(GES_QUIT_TIME);
                }
                else if (radioState == "on")
                {
                    runAct(gesturesActsIds[3]);
                    checkGestureCombo();
                }
                break;
            case PUSH:
                runAct(gesturesActsIds[4]);
                checkGestureCombo();
                delay(GES_QUIT_TIME);
                break;
            case POLL:
                runAct(gesturesActsIds[5]);
                checkGestureCombo();
                delay(GES_QUIT_TIME);
                break;
            case CLOCKWISE:
                runAct(gesturesActsIds[6]);
                checkGestureCombo();
                delay(GES_QUIT_TIME);
                break;
            case ANTI_CLOCKWISE:
                runAct(gesturesActsIds[7]);
                checkGestureCombo();
                delay(GES_QUIT_TIME);
                break;
            case WAVE:
                runAct(gesturesActsIds[8]);
                checkGestureCombo();
                delay(GES_QUIT_TIME);
                break;
            default:
                break;
            }
        }
    }
}