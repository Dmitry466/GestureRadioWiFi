#include <EEPROM.h>
#include <TEA5767.h>
#include <LiquidCrystal_I2C.h>
#include "Gesture.h"

#define EEPROM_SIZE 10

LiquidCrystal_I2C lcd(0x27, 16, 2);

byte Dynamic[] = {
  B00000,
  B00110,
  B11010,
  B10011,
  B10011,
  B11010,
  B00110,
  B00000
};

#define GES_ENTRY_TIME			600
#define GES_QUIT_TIME			800

TEA5767 radio;

void powerOnRadio(String& State, TEA5767 radio, LiquidCrystal_I2C lcd, String lcdText[2], String soundStatus) {
    State = "on";
    if (soundStatus == ")")
      radio.setMute(false);
    lcd.backlight();
    lcd.setCursor(0, 0);
    lcd.print(lcdText[0]);
    lcd.setCursor(10,0);
    lcd.write(0);
    lcd.print(soundStatus+" "+"FM");
    lcd.setCursor(0, 1);
    lcd.print(lcdText[1]);
}

void powerOffRadio(String& State, TEA5767 radio, LiquidCrystal_I2C lcd) {
  State = "off";
  radio.setMute(true);
  lcd.clear();
  lcd.noBacklight();
} 

void chooseRightStation(int& stationId, float stationsHZ[9], String stationsNames[9], TEA5767 radio, LiquidCrystal_I2C lcd, String lcdText[2], String soundStatus) {
  stationId = (stationId + 1) % 7;
  EEPROM.write(0, stationId);
  lcd.clear();
  lcdText[0] = stationsHZ[stationId];
  lcdText[1] = stationsNames[stationId];
  lcd.setCursor(0, 0);
  lcd.print(lcdText[0]);
  lcd.setCursor(10,0);
  lcd.write(0);
  lcd.print(soundStatus+" "+"FM");
  lcd.setCursor(0, 1);
  lcd.print(lcdText[1]);
  radio.setFrequency(stationsHZ[stationId] * 100);
}

void chooseLeftStation(int& stationId, float stationsHZ[9], String stationsNames[9], TEA5767 radio, LiquidCrystal_I2C lcd, String lcdText[2], String soundStatus) {
  stationId = stationId - 1;
  if (stationId == -1)
    stationId = 6;
  EEPROM.write(0, stationId);
  lcd.clear();
  lcdText[0] = stationsHZ[stationId];
  lcdText[1] = stationsNames[stationId];
  lcd.setCursor(0, 0);
  lcd.print(lcdText[0]);
  lcd.setCursor(10,0);
  lcd.write(0);
  lcd.print(soundStatus+" "+"FM");
  lcd.setCursor(0, 1);
  lcd.print(lcdText[1]);
  radio.setFrequency(stationsHZ[stationId] * 100);
}

void muteRadio(TEA5767 radio, LiquidCrystal_I2C lcd, String& soundStatus) {
  radio.setMute(true);
  EEPROM.write(1, 0);
  lcd.setCursor(11, 0);
  soundStatus = "x";
  lcd.print(soundStatus);
}

void unmuteRadio(TEA5767 radio, LiquidCrystal_I2C lcd, String& soundStatus) {
  EEPROM.write(1, 1);
  radio.setMute(false);
  lcd.setCursor(11,0);
  soundStatus = ")";
  lcd.print(soundStatus);
}

float stationsHZ[9] = { 96.0, 98.0, 99.3, 101.2, 103.7, 104.1, 104.6, 106.2, 106.7};
String stationsNames[9] = {"Radio 7", "Radio Shanson", "Radio Dacha", "Russkoe radio", "Radio Kurs", "Evropa plyus", "Radio Energy", "Dorozhnoe radio", "Avtoradio"};
int stationsCount = sizeof(stationsNames) / sizeof(stationsNames);

int stationId;
String State = "on";
String lcdText[2];
String soundStatus;

paj7620 Gesture;

void setup() {

  lcd.init();
  lcd.backlight();
  lcd.createChar(0, Dynamic);

  radio.init();
  stationId = EEPROM.read(0);
  radio.setFrequency(stationsHZ[stationId] * 100);
  if (EEPROM.read(1) == 1)
    soundStatus = ")";
  else if (EEPROM.read(1) == 0) {
    soundStatus = "x";
    radio.setMute(true);
  }

  
  lcdText[0] = stationsHZ[stationId];
  lcdText[1] = stationsNames[stationId];
  lcd.setCursor(0, 0);
  lcd.print(lcdText[0]);
  lcd.setCursor(10,0);
  lcd.write(0);
  lcd.print(soundStatus+" "+"FM");
  lcd.setCursor(0, 1);
  lcd.print(lcdText[1]);

  delay(100);
}

void loop() {

  paj7620_gesture_t result;

  if (Gesture.init()) {
    if (Gesture.getResult(result)) {
      switch (result)
		{
			case DOWN:
				delay(GES_ENTRY_TIME);
				Gesture.getResult(result);
				if(result == PUSH) 
				{
          powerOnRadio(State, radio, lcd, lcdText, soundStatus);
					delay(GES_QUIT_TIME);
				}
				else if(result == POLL) 
				{
          powerOffRadio(State, radio, lcd);
					delay(GES_QUIT_TIME);
				}
				else if (State == "on")
				{
          muteRadio(radio, lcd, soundStatus);
				}          
				break;
			case UP:
				delay(GES_ENTRY_TIME);
				Gesture.getResult(result);
				if(result == PUSH) 
				{
          powerOnRadio(State, radio, lcd, lcdText, soundStatus);
					delay(GES_QUIT_TIME);
				}
				else if(result == POLL)
				{
          powerOffRadio(State, radio, lcd);
					delay(GES_QUIT_TIME);
				}
				else if (State == "on")
				{ 
          unmuteRadio(radio, lcd, soundStatus);
				}          
				break;
			case RIGHT:
				delay(GES_ENTRY_TIME);
				Gesture.getResult(result);
				if(result == PUSH) 
				{
          powerOnRadio(State, radio, lcd, lcdText, soundStatus);
					delay(GES_QUIT_TIME);
				}
				else if(result == POLL) 
				{
          powerOffRadio(State, radio, lcd);
					delay(GES_QUIT_TIME);
				}
				else if (State == "on")
				{
          chooseRightStation(stationId, stationsHZ, stationsNames, radio, lcd, lcdText, soundStatus);
				}          
				break;
			case LEFT:
				delay(GES_ENTRY_TIME);
				Gesture.getResult(result);
				if(result == PUSH) 
				{
          powerOnRadio(State, radio, lcd, lcdText, soundStatus);
					delay(GES_QUIT_TIME);
				}
				else if(result == POLL) 
				{
          powerOffRadio(State, radio, lcd);
					delay(GES_QUIT_TIME);
				}
				else if (State == "on")
				{
          chooseLeftStation(stationId, stationsHZ, stationsNames, radio, lcd, lcdText, soundStatus);
				}          
				break;
			case PUSH:
        powerOnRadio(State, radio, lcd, lcdText, soundStatus);
				delay(GES_QUIT_TIME);
				break;
			case POLL:
        powerOffRadio(State, radio, lcd);
				delay(GES_QUIT_TIME);
				break;
      }
    }
  }
  delay(100);
}
