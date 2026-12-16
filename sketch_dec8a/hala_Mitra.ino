#include <Wire.h>
#include <SoftwareSerial.h>
#include <TinyGPS++.h>
#include <DHT.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <RTClib.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>

// ========================================
// WIFI & FIREBASE CONFIGURATION
// ========================================
#define WIFI_SSID       "Benny"
#define WIFI_PASSWORD   "01012006"

#define FIREBASE_HOST   "https://church-wifi-prank-default-rtdb.firebaseio.com"
#define FIREBASE_SECRET "23MrxOme4HPkDLFHaUZeiPBsgVR8jchyzlFXwBrJ"
#define DEVICE_ID       "node_1"

// ========================================
// PIN CONFIGURATION
// ========================================

// GPS
#define GPS_RX 14       // GPIO14 (D5) <- GPS TX
#define GPS_TX 12       // GPIO12 (D6) -> GPS RX

// DHT22
#define DHT_PIN 2       // GPIO2 (D4)
#define DHT_TYPE DHT22

// Vibration sensor
#define VIBRATION_PIN 13  // GPIO13 (D7)
#define VIBRATION_ACTIVE LOW

// OLED
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_ADDRESS 0x3C

// I2C
#define SDA_PIN 4       // GPIO4 (D2)
#define SCL_PIN 5       // GPIO5 (D1)

// MPU6050 address
#define MPU_ADDRESS 0x69

// ========================================
// OBJECTS
// ========================================

SoftwareSerial gpsSerial(GPS_RX, GPS_TX);
TinyGPSPlus gps;

DHT dht(DHT_PIN, DHT_TYPE);

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  OLED_RESET
);

Adafruit_MPU6050 mpu;
RTC_DS3231 rtc;

// ========================================
// VARIABLES
// ========================================

float temperature = NAN;
float humidity = NAN;

float ax = 0, ay = 0, az = 0;
float gx = 0, gy = 0, gz = 0;

bool vibrationDetected = false;
bool mpuReady = false;
bool rtcReady = false;
bool oledReady = false;

unsigned long lastDHTRead = 0;
unsigned long lastSerialPrint = 0;
unsigned long lastOLEDUpdate = 0;
unsigned long lastFirebaseSync = 0;

unsigned long pageStart = 0;

const unsigned long PAGE_INTERVAL = 3000;
const unsigned long FIREBASE_INTERVAL = 3000;

int currentPage = 0;
const int TOTAL_PAGES = 5;

// ========================================
// WIFI INITIALIZATION
// ========================================

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 15000) {
    delay(400);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi Connected! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi connection timeout (will retry automatically).");
  }
}

// ========================================
// SETUP
// ========================================

void setup() {

  Serial.begin(115200);

  gpsSerial.begin(9600);

  pinMode(VIBRATION_PIN, INPUT);

  Wire.begin(SDA_PIN, SCL_PIN);

  dht.begin();

  Serial.println();
  Serial.println("================================");
  Serial.println("ESP8266 MULTI SENSOR SYSTEM");
  Serial.println("================================");

  // OLED initialization
  oledReady = display.begin(
    SSD1306_SWITCHCAPVCC,
    OLED_ADDRESS
  );

  if (oledReady) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("SYSTEM STARTING...");
    display.display();
  } else {
    Serial.println("OLED initialization FAILED!");
  }

  // MPU6050 initialization
  mpuReady = mpu.begin(MPU_ADDRESS, &Wire);

  if (mpuReady) {
    Serial.println("MPU6050: CONNECTED");

    mpu.setAccelerometerRange(
      MPU6050_RANGE_8_G
    );

    mpu.setGyroRange(
      MPU6050_RANGE_500_DEG
    );

    mpu.setFilterBandwidth(
      MPU6050_BAND_21_HZ
    );

  } else {
    Serial.println("MPU6050: NOT FOUND");
  }

  // RTC initialization
  rtcReady = rtc.begin();

  if (rtcReady) {

    Serial.println("RTC: CONNECTED");

    if (rtc.lostPower()) {
      Serial.println("RTC lost power. Setting compile time.");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }

  } else {
    Serial.println("RTC: NOT FOUND");
  }

  Serial.println("DHT22: INITIALIZED");
  Serial.println("GPS: WAITING FOR FIX");
  Serial.println("VIBRATION SENSOR: INITIALIZED");

  connectWiFi();

  Serial.println("================================");

  pageStart = millis();
}

// ========================================
// GPS DATA PROCESSING
// ========================================

void readGPS() {

  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }
}

// ========================================
// DHT22 READING
// ========================================

void readDHT() {

  if (millis() - lastDHTRead >= 2000) {

    lastDHTRead = millis();

    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (!isnan(t) && !isnan(h)) {
      temperature = t;
      humidity = h;
    }
  }
}

// ========================================
// MPU6050 READING
// ========================================

void readMPU() {

  if (mpuReady) {

    sensors_event_t a, g, temp;

    mpu.getEvent(&a, &g, &temp);

    ax = a.acceleration.x;
    ay = a.acceleration.y;
    az = a.acceleration.z;

    gx = g.gyro.x * 57.2958;
    gy = g.gyro.y * 57.2958;
    gz = g.gyro.z * 57.2958;
  }
}

// ========================================
// VIBRATION READING
// ========================================

void readVibration() {

  vibrationDetected =
    (digitalRead(VIBRATION_PIN) == VIBRATION_ACTIVE);
}

// ========================================
// SEND SENSOR DATA TO FIREBASE RTDB
// ========================================

void sendToFirebase() {
  if (millis() - lastFirebaseSync < FIREBASE_INTERVAL) {
    return;
  }
  lastFirebaseSync = millis();

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.reconnect();
    return;
  }

  // 1. Format RTC Date & Time
  char dateStr[16] = "--/--/----";
  char timeStr[16] = "--:--:--";
  if (rtcReady) {
    DateTime now = rtc.now();
    snprintf(dateStr, sizeof(dateStr), "%02d/%02d/%04d", now.day(), now.month(), now.year());
    snprintf(timeStr, sizeof(timeStr), "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  }

  // 2. Format DHT22
  char tempStr[16] = "null";
  char humStr[16] = "null";
  if (!isnan(temperature) && !isnan(humidity)) {
    snprintf(tempStr, sizeof(tempStr), "%.1f", temperature);
    snprintf(humStr, sizeof(humStr), "%.1f", humidity);
  }

  // 3. Format GPS
  bool hasGpsFix = gps.location.isValid() && (gps.location.age() < 5000);
  char latStr[20] = "null";
  char lngStr[20] = "null";
  char mapsStr[80] = "";
  int sats = gps.satellites.isValid() ? (int)gps.satellites.value() : 0;

  if (hasGpsFix) {
    snprintf(latStr, sizeof(latStr), "%.6f", gps.location.lat());
    snprintf(lngStr, sizeof(lngStr), "%.6f", gps.location.lng());
    snprintf(mapsStr, sizeof(mapsStr), "https://www.google.com/maps?q=%.6f,%.6f", gps.location.lat(), gps.location.lng());
  }

  // 4. Determine Motion State from MPU6050 & Vibration
  const char* motionStr = "NOT CONNECTED";
  if (mpuReady) {
    bool isMoving = vibrationDetected || (abs(gx) > 5.0) || (abs(gy) > 5.0) || (abs(gz) > 5.0);
    motionStr = isMoving ? "WORKING / ACTIVE" : "STABLE";
  }

  // 5. Build JSON Payload
  char payload[640];
  snprintf(
    payload,
    sizeof(payload),
    "{"
      "\"deviceId\":\"%s\","
      "\"date\":\"%s\","
      "\"time\":\"%s\","
      "\"rtcReady\":%s,"
      "\"temperature\":%s,"
      "\"humidity\":%s,"
      "\"gpsFix\":%s,"
      "\"latitude\":%s,"
      "\"longitude\":%s,"
      "\"satellites\":%d,"
      "\"mapsUrl\":\"%s\","
      "\"vibration\":%s,"
      "\"vibrationText\":\"%s\","
      "\"mpuReady\":%s,"
      "\"ax\":%.2f,"
      "\"ay\":%.2f,"
      "\"az\":%.2f,"
      "\"gx\":%.2f,"
      "\"gy\":%.2f,"
      "\"gz\":%.2f,"
      "\"motion\":\"%s\","
      "\"uptimeMs\":%lu"
    "}",
    DEVICE_ID,
    dateStr,
    timeStr,
    rtcReady ? "true" : "false",
    tempStr,
    humStr,
    hasGpsFix ? "true" : "false",
    latStr,
    lngStr,
    sats,
    mapsStr,
    vibrationDetected ? "true" : "false",
    vibrationDetected ? "VIBRATION DETECTED" : "NO VIBRATION",
    mpuReady ? "true" : "false",
    ax, ay, az,
    gx, gy, gz,
    motionStr,
    millis()
  );

  // 6. HTTP PUT to Firebase Realtime Database
  std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure);
  client->setInsecure();
  client->setBufferSizes(1024, 1024);

  HTTPClient https;
  https.setTimeout(4000);

  char url[180];
  snprintf(url, sizeof(url), "%s/telemetry/%s.json?auth=%s", FIREBASE_HOST, DEVICE_ID, FIREBASE_SECRET);

  if (https.begin(*client, url)) {
    https.addHeader("Content-Type", "application/json");
    int httpCode = https.PUT(payload);
    if (httpCode > 0) {
      Serial.print("[Firebase] Sync OK (HTTP ");
      Serial.print(httpCode);
      Serial.println(")");
    } else {
      Serial.print("[Firebase] Sync Error: ");
      Serial.println(https.errorToString(httpCode));
    }
    https.end();
  }
}

// ========================================
// GPS OLED PAGE
// ========================================

void showGPSPage() {

  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);

  display.println("GPS LOCATION");
  display.println("---------------------");

  if (gps.location.isValid() &&
      gps.location.age() < 5000) {

    display.println("FIX: AVAILABLE");

    display.print("Lat: ");
    display.println(gps.location.lat(), 6);

    display.print("Lon: ");
    display.println(gps.location.lng(), 6);

    display.print("Satellites: ");

    if (gps.satellites.isValid()) {
      display.println(gps.satellites.value());
    } else {
      display.println("--");
    }

  } else {

    display.println("FIX: NOT AVAILABLE");
    display.println("Waiting for GPS...");
    
    display.print("Satellites: ");

    if (gps.satellites.isValid()) {
      display.println(gps.satellites.value());
    } else {
      display.println("--");
    }
  }

  display.display();
}

// ========================================
// RTC OLED PAGE
// ========================================

void showRTCPage() {

  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);

  display.println("RTC DATE & TIME");
  display.println("---------------------");

  if (rtcReady) {

    DateTime now = rtc.now();

    char dateBuffer[20];
    char timeBuffer[20];

    snprintf(
      dateBuffer,
      sizeof(dateBuffer),
      "%02d/%02d/%04d",
      now.day(),
      now.month(),
      now.year()
    );

    snprintf(
      timeBuffer,
      sizeof(timeBuffer),
      "%02d:%02d:%02d",
      now.hour(),
      now.minute(),
      now.second()
    );

    display.println();
    display.print("Date: ");
    display.println(dateBuffer);

    display.println();
    display.setTextSize(2);
    display.println(timeBuffer);

  } else {

    display.println("RTC NOT CONNECTED");
  }

  display.display();
}

// ========================================
// DHT22 OLED PAGE
// ========================================

void showDHTPage() {

  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);

  display.println("DHT22 SENSOR");
  display.println("---------------------");

  if (!isnan(temperature) && !isnan(humidity)) {

    display.println();

    display.print("Temperature: ");
    display.print(temperature, 1);
    display.println(" C");

    display.println();

    display.print("Humidity: ");
    display.print(humidity, 1);
    display.println(" %");

  } else {

    display.println("Sensor reading error");
    display.println("Check DHT22 wiring");
  }

  display.display();
}

// ========================================
// MPU6050 OLED PAGE
// ========================================

void showMPUPage() {

  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);

  display.println("MPU6050 SENSOR");
  display.println("---------------------");

  if (mpuReady) {

    display.println("ACCEL (m/s2)");

    display.print("X:");
    display.print(ax, 1);

    display.print(" Y:");
    display.println(ay, 1);

    display.print("Z:");
    display.println(az, 1);

    display.println("GYRO (deg/s)");

    display.print("X:");
    display.print(gx, 1);

    display.print(" Y:");
    display.println(gy, 1);

    display.print("Z:");
    display.println(gz, 1);

  } else {

    display.println("MPU6050 NOT FOUND");
  }

  display.display();
}

// ========================================
// VIBRATION OLED PAGE
// ========================================

void showVibrationPage() {

  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);

  display.println("VIBRATION SENSOR");
  display.println("---------------------");

  display.println();

  if (vibrationDetected) {

    display.setTextSize(2);
    display.println("VIBRATION");

    display.println("DETECTED");

  } else {

    display.setTextSize(2);
    display.println("NO");

    display.println("VIBRATION");
  }

  display.display();
}

// ========================================
// OLED PAGE CONTROL
// ========================================

void updateOLED() {

  if (!oledReady) return;

  if (millis() - pageStart >= PAGE_INTERVAL) {

    pageStart = millis();

    currentPage++;

    if (currentPage >= TOTAL_PAGES) {
      currentPage = 0;
    }
  }

  switch (currentPage) {

    case 0:
      showGPSPage();
      break;

    case 1:
      showRTCPage();
      break;

    case 2:
      showDHTPage();
      break;

    case 3:
      showMPUPage();
      break;

    case 4:
      showVibrationPage();
      break;
  }
}

// ========================================
// SERIAL MONITOR OUTPUT
// ========================================

void printSerialData() {

  if (millis() - lastSerialPrint < 2000) {
    return;
  }

  lastSerialPrint = millis();

  Serial.println();
  Serial.println("========== SENSOR DATA ==========");

  // GPS
  Serial.println("\n--- GPS ---");

  if (gps.location.isValid() &&
      gps.location.age() < 5000) {

    Serial.println("GPS FIX: AVAILABLE");

    Serial.print("Latitude: ");
    Serial.println(gps.location.lat(), 6);

    Serial.print("Longitude: ");
    Serial.println(gps.location.lng(), 6);

    Serial.print("Google Maps: https://maps.google.com/?q=");
    Serial.print(gps.location.lat(), 6);
    Serial.print(",");
    Serial.println(gps.location.lng(), 6);

  } else {

    Serial.println("GPS FIX: NOT AVAILABLE");
  }

  Serial.print("Satellites: ");

  if (gps.satellites.isValid()) {
    Serial.println(gps.satellites.value());
  } else {
    Serial.println("Not available");
  }

  // RTC
  Serial.println("\n--- RTC ---");

  if (rtcReady) {

    DateTime now = rtc.now();

    Serial.print("Date: ");
    Serial.print(now.day());
    Serial.print("/");
    Serial.print(now.month());
    Serial.print("/");
    Serial.println(now.year());

    Serial.print("Time: ");

    if (now.hour() < 10) Serial.print("0");
    Serial.print(now.hour());
    Serial.print(":");

    if (now.minute() < 10) Serial.print("0");
    Serial.print(now.minute());
    Serial.print(":");

    if (now.second() < 10) Serial.print("0");
    Serial.println(now.second());

  } else {

    Serial.println("RTC NOT CONNECTED");
  }

  // DHT22
  Serial.println("\n--- DHT22 ---");

  if (!isnan(temperature) && !isnan(humidity)) {

    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.println(" C");

    Serial.print("Humidity: ");
    Serial.print(humidity);
    Serial.println(" %");

  } else {

    Serial.println("DHT22 reading unavailable");
  }

  // MPU6050
  Serial.println("\n--- MPU6050 ---");

  if (mpuReady) {

    Serial.print("Acceleration X: ");
    Serial.print(ax);

    Serial.print(" Y: ");
    Serial.print(ay);

    Serial.print(" Z: ");
    Serial.println(az);

    Serial.print("Gyroscope X: ");
    Serial.print(gx);

    Serial.print(" Y: ");
    Serial.print(gy);

    Serial.print(" Z: ");
    Serial.println(gz);

  } else {

    Serial.println("MPU6050 NOT CONNECTED");
  }

  // VIBRATION
  Serial.println("\n--- VIBRATION ---");

  if (vibrationDetected) {
    Serial.println("VIBRATION DETECTED");
  } else {
    Serial.println("NO VIBRATION");
  }

  Serial.println("=================================");
}

// ========================================
// MAIN LOOP
// ========================================

void loop() {

  readGPS();

  readDHT();

  readMPU();

  readVibration();

  updateOLED();

  printSerialData();

  sendToFirebase();
}