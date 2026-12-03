// Libraries 
#include <Arduino.h>
#include <SPI.h> 
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <MFRC522.h> 
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_BMP280.h>
#include <ArduinoJson.h>
#include <SD.h>


//pinout (inspired by labs)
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

//OLED size(from lab 8)
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64

//Masks (From lab 2)
#define MASK_OCCUPIED  0b00000001
#define MASK_TOO_HOT   0b00000010
#define MASK_HELP      0b00000100


// Global vriables  
byte statusByte = 0b00000000; // the one byte holding the whole system state, all bits start at 0
byte lastStatus = 0b11111111; // starts different from statusByte so the first print happens at startup 

//========== From Lab 6 ===========
Adafruit_BMP280 bmp; // object that talks to the BMP280 temperature sensor over I2C

//=====From Lab 8 ======
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RESET, OLED_CS); // OLED object using the SPI bus; DC/RESET/CS are its own pins


//======== From Lab 9 ===============  
MFRC522 rfid(RFID_SS, RFID_RST);  // RFID reader object; SS = chip select, RST = reset pin                   
String authorizedUIDs[] = {"85 EF 2C 06"}; // list of allowed card UIDs written as text
int numAuthorized = 1; // how many UIDs are in the list above
String lastUID = ""; // the last card read, used to ignore repeat scans
unsigned long lastScanTime = 0; // time the buzzer was turned on
unsigned long buzzerStart = 0; // how long it must stay on
unsigned long buzzerTime = 0; // true while the buzzer is sounding
bool buzzerOn = false;

//======From lab 10 ===========================
const unsigned long BLINK_TIME = 150; // time between red LED toggles; const is there so it never changes
unsigned long lastBlink = 0; // time of the last red LED toggle
int blinkToggles = 0; // how many on or off changes are still to do
bool redState = false; // current state of the red LED
volatile bool helpFlag = false; // volatile = changed inside the interrupt, so the compiler must always re-read it
volatile unsigned long lastInterruptHelp = 0; // time of the last button press, used for debouncing


const unsigned long SENSOR_TIME = 2000; // read the temperature every 2000 ms       
unsigned long lastSensor = 0; // time of the last temperature reading
const unsigned long DISPLAY_TIME = 250; // refresh the OLED every 250 ms
unsigned long lastDisplay = 0; // time of the last OLED refresh

//======== From lab 11 ============

const int NUM_SAMPLES = 10;   // size of the temperature array (last 10 readings)                        
float temps[NUM_SAMPLES]; // array that stores the readings
int sampleIndex = 0; // next slot to write in the array
int sampleCount = 0;// how many slots hold real readings (0 to 10) 
float avgTemp = 0.0; // average of the stored readings

float setPoint = 24.0; // target temperature, changed by the potentiometer

//==== from lab 12 & 2 ======= 

const unsigned long POT_TIME = 100; // read the potentiometer every 100 ms
unsigned long lastPot = 0; // tim of the last potentiometer read

const int PWM_FREQ = 5000; // PWM speed: 5000 pulses per second
const int PWM_RES = 8; // 8-bit PWM (so duty goes from 0 to 255)
const int FAN_MIN_DUTY = 90; // lowest duty used, so the fan can start "turning"

// Wi-Fi ssid and password 
const char* ssid = "IOT-PBL-AC";
const char* password = "password123";

// WebServer object
WebServer server(80);

// SD configuration
const char* LOG_FILE = "/log.csv"; // log file on SD card
bool sdCardInitialized = false; // before SD card is initialized (card is not ready yet)

// Room state variables
int fanDuty = 0; // fan duty cycle

// functions 


// event logging 
void logEvent(const char* eventName, const String& uid = ""){
  if (!sdCardInitialized) {
    Serial.println("SD card initialization failed!");
    return;
  }

  unsigned long timestamp = millis() / 1000; // current time in seconds

  File logFile = SD.open(LOG_FILE, FILE_APPEND);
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

// ============ From Lab 2 ============== 
void printBinary8(byte value) // prints a byte as 8 binary digits, with leading zeros
{
  for (int i = 7; i >= 0; i--)  // goes from bit 7 (from left) down to bit 0 (to right)
  {
    Serial.print((value >> i) & 1); // shift bit i to the right end, then & 1 keeps only that bit (0 or 1)
  }
}

void checkStatusChange() // prints the status byte only when it changed
{
  if (statusByte != lastStatus) // is it different from the last printed value?
  {
    lastStatus = statusByte; // if so remember it so we don't print again
    Serial.print("Status: ");
    printBinary8(statusByte); // print the byte in binary
    Serial.println(); // end the line
  }
} 

//============== From Lab 6 & 8 =====

void updateDisplay() // "draws" everything on the OLED
{
  display.clearDisplay(); // erase the screen buffer (nothing shows until display.display())
  display.setTextColor(SSD1306_WHITE); // OLED is one colour: white pixels on black

  display.setTextSize(2);  // big text fo the room status
  display.setCursor(0, 0); // text starts at the top-left corner (x, y  pixels) 
  if ((statusByte & MASK_OCCUPIED) != 0) // & keeps only bit 0; not 0 means the bit is set
  {
    display.println("OCCUPIED"); 
  }
  else
  {
    display.println("FREE");
  }

  display.setTextSize(1); // small text for the rest
  display.setCursor(0, 24); // move down to y = 24
  display.print("Avg: ");
  if (sampleCount > 0)  // only show a temperature whenwe have a reading
  {
    display.print(avgTemp, 1); // the 1 = one digit after the decimal point
    display.println(" C");
  }
  else
  {
    display.println("--");
  }
  display.print("Set: ");
  display.print(setPoint, 1); // set point with one decimal
  display.println(" C");

  if ((statusByte & MASK_HELP) != 0) // test bit 2 
  {
    display.println("HELP REQUESTED");
  }
  else if ((statusByte & MASK_TOO_HOT) != 0) // test bit 1
  {
    display.println("Fan ON (too hot)");
  }
  else
  {
    display.println("Fan off");
  }
  display.display(); // send the buffer to the screen so it becomes visible
}





//======== from lab 9 ============================ 
String getUID() // turns the card's UID bytes into text like "85 EF 2C 06"
{
  String uid = ""; // start with empty text
  for (byte i = 0; i < rfid.uid.size; i++) // go through every byte of the UID
  {
    if (rfid.uid.uidByte[i] < 0x10) // below 0x10 = only one hex digit
    {
      uid += "0"; // += adds to the end; add a 0 so every byte has 2 digits
    }
    uid += String(rfid.uid.uidByte[i], HEX); // convert the byte to text in hexadecimal and add it
    if (i < rfid.uid.size - 1) // not the last byte? 
    {
      uid += " "; // add a space between bytes
    }
  }
  uid.toUpperCase(); // "ef" becomes "EF" so it matches the list
  return uid; // give the text back to the caller
}

bool isAuthorized(String uid) // happnes if the UID is in the authorized list
{
  for (int i = 0; i < numAuthorized; i++)
  {
    if (uid == authorizedUIDs[i]) // sees each allowed UID
    {
      return true; // found it, stop right away
    }
  }
  return false;  // checked all, no match
}

void startBuzzer(unsigned long duration) // turns the buzzer on and starts its timer
{
  digitalWrite(BUZZER, HIGH);
  buzzerStart = millis(); // save the time now ( since power on)
  buzzerTime = duration; // remember how long it must stay on
  buzzerOn = true; // loop() will turn it off later, no delay() needed
}

void startRedFlash() // beginsthe 3 flashes of the red LED
{
  redState = true; // LED is now on
  digitalWrite(RED_LED, HIGH); // first flash
  lastBlink = millis(); // start the timing for the next toggle
  blinkToggles = 5;  // 5 more toggles: off, on, off, on, off (3 flashes total)
}

void onAccessGranted()
{
  Serial.println("ACCESS GRANTED");
  statusByte ^= MASK_OCCUPIED; // ^= (XOR) flips bit 0: Free <-> Occupied
  statusByte &= ~MASK_HELP; // ~ inverts the mask, &= then clears only bit 2 (help)
  if ((statusByte & MASK_OCCUPIED) != 0)
  {
    logCheckIn(lastUID);
  }
  else
  {
    logCheckOut(lastUID);
  }
}
void onAccessDenied()
{
  Serial.println("ACCESS DENIED");
  startRedFlash(); // flash the red LED
  startBuzzer(1000); // buzzer on for 1000 ms
}


//=======From lab 10 ==========================
void IRAM_ATTR helpButton_ISR() // interrupt routine: runs by itself when the button is pressed; IRAM_ATTR = stored in fast memory

{
  if (millis() - lastInterruptHelp > 200) //ignore buttom presses closer than 200 ms (button bounce)
  {
    lastInterruptHelp = millis(); // remember when last press happened
    helpFlag = true; // just raise a flag; loop() does the work
  }
}

void onCardScanned(String uid)
{
  if (uid == lastUID && millis() - lastScanTime < 2000) // was the same card scanned less than 2 s ago?
  {
    Serial.println("Repeat ignored");
    return; // leave the function without doing anything
  }
  lastUID = uid; // remember this card
  lastScanTime = millis(); // and when it was scanned
  Serial.print("Card UID: ");
  Serial.println(uid);
  if (isAuthorized(uid) == true) // is the card in the list?
  {
    onAccessGranted();
  }
  else
  {
    onAccessDenied();
  }
}

void onHelpPressed()
{
  Serial.println("HELP requested");
  statusByte |= MASK_HELP; // |= (OR) sets bit 2 without touching the other bits
  startBuzzer(1000); // buzzer on for 1000 ms
  logHelpRequest();
}

//======= From lab 11 ====== 

float getAverage() // average of the stored readings
{
  float sum = 0; // running total
  for (int i = 0; i < sampleCount; i++) // only the slots that hold real readings
  {
    sum = sum + temps[i]; // add each reading to the total
  }
  return sum / sampleCount; // total divided by the number of readings
}

void readSetPoint()
{
  int potValue = analogRead(POT_PIN); // read the potentiometer: 0 to 4095
  setPoint = map(potValue, 0, 4095, 180, 320) / 10.0; // map() rescales 0-4095 to 180-320, /10.0 gives 18.0 - 32.0 C
}

void updateFan()
{
  int duty = 0; // 0 = fan off
  if ((statusByte & MASK_TOO_HOT) != 0) // only run the fan if the too-hot bit is set
  {
    int over = (int)((avgTemp - setPoint) * 10);
    if (over > 50)
    {
      over = 50; // limit to 5.0 C above the set point
    }
    if (over < 0)
    {
      over = 0; // never negative
    }
    duty = map(over, 0, 50, FAN_MIN_DUTY, 255); // rescales 0-50 to 90-255, the hotter, the higher the duty
  }
  fanDuty = duty;
  ledcWrite(FAN_PIN, duty); // send the PWM duty (0-255) to the fan pin
}

//===== Other ========= 

void storeSample(float t) // saves a new reading, keeping only the last 10 samples
{
  temps[sampleIndex] = t; // put the reading in the next slot 
  sampleIndex++; // move to the next slot
  if (sampleIndex >= NUM_SAMPLES)
  {
    sampleIndex = 0;
  }
  if (sampleCount < NUM_SAMPLES) // go back to slot 0 and overwrite the oldest
  {
    sampleCount++; // count up to 10 (the number of valid readings)
  }
}

void updateOutputs() // updates the green LED, the too-hot bit and the fan
{
  if ((statusByte & MASK_OCCUPIED) != 0) // green LED follows bit 0
  {
    digitalWrite(GREEN_LED, HIGH);
  }
  else
  {
    digitalWrite(GREEN_LED, LOW);
  }
   if ((statusByte & MASK_OCCUPIED) != 0 && sampleCount > 0 && avgTemp > setPoint) // it occupied AND have a reading AND warmer than set point
  {
    statusByte |= MASK_TOO_HOT; // set bit 1
  }
  else
  {
    statusByte &= ~MASK_TOO_HOT; // clear bit 1
  }
  
  updateFan(); // set the fan speed for the new state

}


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




void setup() { 
 Serial.begin(115200);
 Serial.println("Program Started");
 setInactiveCS();
// Pin modes 
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(HELP_BUTTON, INPUT_PULLUP);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  digitalWrite(BUZZER, LOW);
 
  attachInterrupt(digitalPinToInterrupt(HELP_BUTTON), helpButton_ISR, FALLING);// from lab 10 - run helpButton_ISR when the pin goes HIGH -> LOW (when button pressed)

  //======== RFID code from lab 9 ======
  SPI.begin(); // start the SPI bus                          
  rfid.PCD_Init();   // initialize the RFID reader
  rfid.PCD_DumpVersionToSerial(); // print the reader's firmware version on serial D
  
  // ====== Bmp code from lab 6&7 ======
  Wire.begin(); // start the I2C bus (SDA 21, SCL 22)              
  if (bmp.begin(0x76))    // try the sensor at I2C address 0x76
  {
    Serial.println("BMP280 Found at 0x76");
  }
  else if (bmp.begin(0x77)) // otherwise try the other comon address
  {
    Serial.println("BMP280 Found at 0x77");
  }
  else
  {
    Serial.println("BMP280 Not Found");
  }

  // ============== Lab 8 Oled code =====
  display.begin(SSD1306_SWITCHCAPVCC);
  Serial.println("OLED Started");

  lastSensor = millis() - SENSOR_TIME; // pretend 2 s already passed, so the first reading happens right away

 //========== Lab 12 ============

  analogReadResolution(12); // ADC gives values 0 - 4095   
  analogSetAttenuation(ADC_11db); // lets the ADC measure the full 0 - 3.3 V range
  ledcAttach(FAN_PIN, PWM_FREQ, PWM_RES); // set up PWM on the fan pin: 5000 Hz, 8 bits 
  ledcWrite(FAN_PIN, 0);   // fan off at start

  startSDCard(); // Initialize SD card for logging
  
  setupWiFiAndServer(); //wifi and webserver setup

 


} 

 

void loop() { 

 //======== From Lab 9 =======
  if (rfid.PICC_IsNewCardPresent() == true && rfid.PICC_ReadCardSerial() == true) //RFID, a new card is near AND its UID was read successfully
  {
    String uid = getUID(); // UID as text
    onCardScanned(uid); // decide what to do with it
    rfid.PICC_HaltA();  // tells the card to stop the comunication (so it is not read again and again)
    rfid.PCD_StopCrypto1(); // end the secure session with the card (encritpyion) 
  }

  if (buzzerOn == true && millis() - buzzerStart >= buzzerTime) //Buzzer, time passed
  {
    digitalWrite(BUZZER, LOW);
    buzzerOn = false;
  }

  //======= Frpm Lab 10 ======== 
  if (helpFlag == true)  // did the interrupt raise the flag?
  {
    helpFlag = false;  // lower it so we handle each press once
    onHelpPressed();
  }

  if (blinkToggles > 0 && millis() - lastBlink >= BLINK_TIME) //Red light flash
  {
    lastBlink = millis(); // restart the 150 ms timer
    redState = !redState; // ! flips true <-> false
    digitalWrite(RED_LED, redState); // apply the new state to the LED
    blinkToggles--; // one toggle done ("--" subtracts 1)
  }

  //========= Lab 6&10 =============
  if (millis() - lastSensor >= SENSOR_TIME) // temp measurment time, was it  2 s since the last reading?
  {
    lastSensor = millis();
    storeSample(bmp.readTemperature()); // read the temperature in C and store it in the array
    avgTemp = getAverage(); // recompute the average
  }


  
  if (millis() - lastDisplay >= DISPLAY_TIME) // Oled refresh
  {
    lastDisplay = millis();
    updateDisplay();
  }

  //====== Fan control with pot ========
  if (millis() - lastPot >= POT_TIME)
  {
    lastPot = millis();
    readSetPoint();
  }  

  updateOutputs(); // update green LED, too-hot bit and fan every pass
  checkStatusChange(); // print the status byte if it changed
  server.handleClient(); // Handles client requests
}
