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

const char *ssid = "Secure_ESP32";
char generated_password[9];

String www_username = "";
String www_password = "";
String wifi_ssid = "";
String wifi_password = "";
String connectionType = "";
bool isAuthenticated = false;

int gesturesActsIds[9] = {1, 2, 3, 4, 5, 6, 7, 8, 0};
int actsIds[8] = {1, 2, 3, 4, 5, 6, 7, 8};

AsyncWebServer server(80);

int lastRequestTime;
const int maxRequestTimeGap = 200;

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
    if (LittleFS.exists("/WWWPassword.json"))
    {
        File WWWPasswordConfigFile = LittleFS.open("/WWWPassword.json", "r");
        JsonDocument doc;
        deserializeJson(doc, WWWPasswordConfigFile);
        www_username = doc["user"] | "admin";
        www_password = doc["pass"] | "admin";
        WWWPasswordConfigFile.close();
    }
}

void loadWiFiPasswordConfig()
{
    if (LittleFS.exists("/WiFiPassword.json"))
    {
        File WiFiPasswordConfigFile = LittleFS.open("/WiFiPassword.json", "r");
        JsonDocument doc;
        deserializeJson(doc, WiFiPasswordConfigFile);
        wifi_ssid = doc["ssid"] | "admin";
        wifi_password = doc["pass"] | "admin";
        WiFiPasswordConfigFile.close();
    }
}

void loadGesturesConfig()
{
    if (LittleFS.exists("/gesturesConfig.json"))
    {
        File configFile = LittleFS.open("/gesturesConfig.json", "r");
        JsonDocument doc;
        deserializeJson(doc, configFile);
        gesturesActsIds[0] = doc["UP"] | 1;
        gesturesActsIds[1] = doc["DOWN"] | 2;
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
        JsonDocument doc;
        deserializeJson(doc, radioConfigFile);
        stationId = doc["staionId"] | 0;
        soundStatus = doc["soundStatus"] | ")";
        screenState = doc["screenState"] | "radio";
        connectionType = doc["coonectionType"] | "AP";
        radioConfigFile.close();
    }
}

void saveWWWPasswordConfig()
{
    File WWWPasswordConfigFile = LittleFS.open("WWWPassword.json", "w");
    JsonDocument doc;
    doc["user"] = www_username;
    doc["pass"] = www_password;
    serializeJson(doc, WWWPasswordConfigFile);
    WWWPasswordConfigFile.close();
}

void saveWiFiPasswordConfig()
{
    File WiFiPasswordConfigFile = LittleFS.open("WiFiPassword.json", "w");
    JsonDocument doc;
    doc["ssid"] = wifi_ssid;
    doc["pass"] = wifi_password;
    serializeJson(doc, WiFiPasswordConfigFile);
    WiFiPasswordConfigFile.close();
}

void saveGesturesConfig()
{
    File configFile = LittleFS.open("/gesturesConfig.json", "w");
    JsonDocument doc;
    doc["UP"] = gesturesActsIds[0];
    doc["DOWN"] = gesturesActsIds[1];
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
    JsonDocument doc;
    doc["stationId"] = stationId;
    doc["soundStatus"] = soundStatus;
    doc["screenState"] = screenState;
    doc["connectionType"] = connectionType;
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
    if (soundStatus == "x")
    {
        radio.setMute(true);
    }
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
    if (soundStatus == "x")
    {
        radio.setMute(true);
    }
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
        unmuteRadio();
        break;
    case 2:
        muteRadio();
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
    DebugLcdText[0] = "Debug";
    DebugLcdText[1] = "IP 192.168.4.1";
    if (screenState == "debug")
    {
        changeToDebugScreen();
    }
}

void onStationDisconnected(WiFiEvent_t event, WiFiEventInfo_t info)
{
    DebugLcdText[0] = ssid;
    DebugLcdText[1] = generated_password;
    if (screenState == "debug")
    {
        changeToDebugScreen();
    }
}

void setup_secure_ap()
{
    WiFi.mode(WIFI_AP);

    generate_secure_password(generated_password, 9);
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
    // иESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    WiFi.softAP(ssid, generated_password, 1, 1, 4);
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    esp_wifi_start();
}

void setup_secure_sta()
{
    WiFi.softAPdisconnect(true);
    delay(500);
    WiFi.mode(WIFI_STA);

    wifi_config_t ap_config = {};
    ap_config.ap.authmode = WIFI_AUTH_WPA3_PSK;
    // ap_config.ap.pmf_cfg.capable = true;
    // ap_config.ap.pmf_cfg.required = true;
    // иESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    WiFi.begin(wifi_ssid, wifi_password);
    DebugLcdText[0] = "Debug";
    DebugLcdText[1] = "Connecting...";
    if (screenState == "debug")
    {
        changeToDebugScreen();
    }

    for (int i = 0; i <= 5; i++)
    {
        delay(500);

        if (WiFi.status() == WL_CONNECTED)
        {
            DebugLcdText[1] = "IP " + WiFi.localIP().toString();
            if (screenState == "debug")
            {
                changeToDebugScreen();
            }
            return;
        }
    }
    WiFi.disconnect(true);
    setup_secure_ap();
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

        wifi_ssid = "admin";
        wifi_password = "admin";
        saveWiFiPasswordConfig();

        stationId = 0;
        soundStatus = ")";
        screenState = "radio";
        connectionType = "AP";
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
    LittleFS.begin(true);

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

    Gesture.init();
    delay(100);

    WiFi.onEvent(onStationConnected, WiFiEvent_t::ARDUINO_EVENT_WIFI_AP_STACONNECTED);
    WiFi.onEvent(onStationDisconnected, WiFiEvent_t::ARDUINO_EVENT_WIFI_AP_STADISCONNECTED);

    if (connectionType == "AP")
    {
        setup_secure_ap();
    }
    else if (connectionType == "STA")
    {
        setup_secure_sta();
    }

    server.serveStatic("/style.css", LittleFS, "/style.css");
    server.serveStatic("/login.html", LittleFS, "/login.html");

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(!checkAuth(request)) request->redirect("/login.html");
        else request->redirect("/menu.html"); });

    server.on("/menu.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(checkAuth(request)) request->send(LittleFS, "/menu.html", "text/html"); });

    server.on("/config.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(checkAuth(request)) request->send(LittleFS, "/config.html", "text/html"); });

    server.on("/actions.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(checkAuth(request)) request->send(LittleFS, "/actions.html", "text/html"); });

    server.on("/password.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(checkAuth(request)) request->send(LittleFS, "/password.html", "text/html"); });

    server.on("/WiFiStation.html", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(checkAuth(request)) request->send(LittleFS, "/WiFiStation.html", "text/html"); });

    server.on("/login", HTTP_POST, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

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
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        isAuthenticated = false;
        request->redirect("/login.html"); });

    server.on("/update_cfg", HTTP_GET, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(!isAuthenticated) { request->send(401); return; }
        for(int i=1; i<=9; i++) {
            String p = "s" + String(i);
            if(request->hasParam(p)) {
                String resultString = request->getParam(p)->value().c_str();
                int resultInt = request->getParam(p)->value().toInt();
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
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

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
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(!isAuthenticated) { request->send(401); return; }
        if(request->hasParam("new_user", true) && request->hasParam("new_pass", true)){
            www_username = request->getParam("new_user", true)->value();
            www_password = request->getParam("new_pass", true)->value();
            saveWWWPasswordConfig();
            isAuthenticated = false;
            request->redirect("/login.html?changed=1");
        } });

    server.on("/set_sta", HTTP_POST, [](AsyncWebServerRequest *request)
              {
        if (millis() - lastRequestTime < maxRequestTimeGap) {
            request->send(429, "text/plain", "Too Many Requests");
            return;
        }
        lastRequestTime = millis();

        if(!isAuthenticated) { request->send(401); return; }
        if(request->hasParam("new_ssid", true) && request->hasParam("new_pass", true)){
            wifi_ssid = request->getParam("new_ssid", true)->value();
            wifi_password = request->getParam("new_pass", true)->value();
            
            isAuthenticated = false;
            saveWiFiPasswordConfig();
            setup_secure_sta();
            
        } });

    server.begin();
}

void loop()
{

    if (Gesture.getResult(result))
    {
        switch (result)
        {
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
                runAct(gesturesActsIds[0]);
                checkGestureCombo();
            }
            break;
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
    delay(100);
}