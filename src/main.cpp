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

// Wi-Fi ssid and password 
const char* ssid = "IOT-PBL-AC";
const char* password = "password123";

// WebServer object
WebServer server(80);

// SD configuration
const char* LOG_FILE = "/log.csv"; // log file on SD card
bool sdCardInitialized = false; // before SD card is initialized (card is not ready yet)

// Room state variables
byte statusByte = 0b00000000; // status byte to keep track of the room's state
float avgTemp = 0.0; // average temperature
int fanDuty = 0; // fan duty cycle

//set SPI CS pins to inactive state before initializing the SD card
void setInactiveCS() {
  pinMode(SD_CS, OUTPUT);
  pinMode(RFID_SS, OUTPUT);
  pinMode(OLED_CS, OUTPUT);

  digitalWrite(SD_CS, HIGH);
  digitalWrite(RFID_SS, HIGH);
  digitalWrite(OLED_CS, HIGH);
}

//initialize the SD card and create a log file if it doesn't exist
void startSDCard() {
  setInactiveCS();

  if (SD.begin(SD_CS)) {
    sdCardInitialized = true;
    Serial.println("SD card initialized.");

    // Check if the log file exists, if not create it and write the header
    if (!SD.exists(LOG_FILE)) {
      File logFile = SD.open(LOG_FILE, FILE_WRITE);
      if (logFile) {
        logFile.println("timestamp,event,uid");
        logFile.close();
      }
    } 
  }  
    else {
      sdCardInitialized = false;
      Serial.println("SD card initialization failed!");
    }
  }
  
// event logging 
void logEvent(const char* eventName, const String& uid = ""){
  if (!sdCardInitialized) {
    Serial.println("SD card initialization failed!");
    return;
  }

  unsigned long timestamp = millis() / 1000; // current time in seconds

  File logFile = SD.open(LOG_FILE, FILE_WRITE);
    if (!logFile) { //log file could not be opened
      Serial.println("Failed to open log file!"); //add error message to serial monitor
      return;
    }

    // Write the event to the log file
    logFile.print(timestamp);
    logFile.print(",");
    logFile.print(eventName);
    logFile.print(",");
    logFile.println(uid);
    logFile.close();

}

// event logging: check ins 
void logCheckIn(const String& uid){
  logEvent("CHECK_IN", uid);

}

// event logging: check outs
void logCheckOut(const String& uid){
  logEvent("CHECK_OUT", uid);

}

// event logging: help requests
void logHelpRequest(){
  logEvent("HELP_REQUEST");

}

//initialize wifi AP and /data page
void setupWiFiAndServer() {

  // Wi-Fi Access Point setup
  WiFi.softAP(ssid, password);
  Serial.print("Wi-Fi Access Point IP: ");
  Serial.println(WiFi.softAPIP());

  // Web server setup
  server.on("/data", handleData);
  server.begin();
  Serial.println("Web server started");

}

// handle /data requests and return JSON data
void handleData(){
  // Create a JSON document to hold the data
  JsonDocument doc;

  bool occupied = (statusByte & MASK_OCCUPIED) != 0; //to test if the room is occupied
  doc["room_status"] = occupied ? "OCCUPIED" : "FREE"; //document room status
  doc["avg_temp"] = avgTemp; //document the temp
  doc["fan_level"] = fanDuty; //document fan level
  doc["status_byte"] = statusByte;

  // Serialize the JSON document to a string
  String jsonString;
  serializeJson(doc, jsonString);
  server.send(200, "application/json", jsonString);

}

void setup(){
  Serial.begin(115200);
  
  SPI.begin(); // Initialize SPI bus for SD card, RFID, and OLED
  startSDCard(); // Initialize SD card for logging
  
  setupWiFiAndServer(); //wifi and webserver setup

 }

// webserver loop code
void loop(){

  // Handles client requests
   server.handleClient();
   
}
