// libraries
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <MFRC522.h> 
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_BMP280.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <SPI.h>

// pinouts inspired by previous labs 
#define RFID_SS      5
#define RFID_RST     4
#define OLED_DC      16
#define OLED_RESET   17
#define OLED_CS      14
#define GREEN_LED    25
#define RED_LED      26
#define BUZZER       27
#define HELP_BUTTON  33
#define POT_PIN      34
#define FAN_PIN      13
#define SD_CS        15 // SD card chip select pin

// OLED size (from lab 8)
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64

// Masks (From lab 2)
#define MASK_OCCUPIED  0b00000001
#define MASK_TOO_HOT   0b00000010
#define MASK_HELP      0b00000100

// Wi-Fi ssid and password and WebServer object
const char* ssid = "IOT-PBL-AC";
const char* password = "password123";
WebServer server(80);

// SD configuration
const char* LOG_FILE = "/log.csv"; 
bool sdCardInitialized = false; // before SD card is initialized (card is not ready yet)

// Global variables
int sensorValue = 0; // potentiometer value

unsigned long currentTime = 0; // current time in seconds

byte statusByte = 0b00000000; // status byte to keep track of the room's state

float avgTemp = 0.0; // average temperature
int fanDuty = 0; // fan duty cycle

void logEvent(const char* event, const String& uid = ""){
  unsigned long timestamp = millis() / 1000; // current time in seconds
  File logFile = SD.open(LOG_FILE, FILE_WRITE);
  if (logFile) {
}

void setup(){

 }

void loop(){

  // Handles client requests
   server.handleClient();
   
}