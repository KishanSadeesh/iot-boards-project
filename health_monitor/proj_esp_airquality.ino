#include <Wire.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include <Adafruit_MPU6050.h>
#include "MAX30105.h"
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// ===== Sensors =====
Adafruit_MPU6050 mpu;
MAX30105 particleSensor;

// ===== WiFi & Server =====
const char* ssid = "OnePlus 11R 5G";
const char* password = "00005821";
const char* serverUrl = "http://172.17.11.39:5000/predict";

// ===== Firebase RTDB =====
#define API_KEY "AIzaSyBLWO0dPA-gaOPw9mbeYxozpceLb6Ot8sk"
#define DATABASE_URL "https://wearable-sub-project-default-rtdb.firebaseio.com"
#define WEARABLE_ID "wearable-01"
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// ===== Variables =====
float ax, ay, az, gx, gy, gz;
int heartRate = 0;
unsigned long lastSendTime = 0;
const unsigned long interval = 5000;
String lastAlertMsg = "";

void setup() {
  Serial.begin(115200);        // UART to Arduino Display
  Serial.println("Booting ESP8266 wearable...");

  Wire.begin();
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.println("Connecting WiFi...");
  }
  Serial.println("WiFi connected.");

  // ===== MPU6050 =====
  if (!mpu.begin()) {
    Serial.println("MPU6050 not found!");
    while (1);
  }

  // ===== MAX30102 =====
  if (!particleSensor.begin(Wire, I2C_SPEED_STANDARD)) {
    Serial.println("MAX30102 not found!");
    while (1);
  }
  particleSensor.setup();

  // ===== Firebase =====
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  auth.user.email = "svc@yourproj.local";
  auth.user.password = "strongpass";
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
}

void loop() {
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  ax = a.acceleration.x;
  ay = a.acceleration.y;
  az = a.acceleration.z;
  gx = g.gyro.x;
  gy = g.gyro.y;
  gz = g.gyro.z;
  heartRate = random(70, 100);

  if (millis() - lastSendTime > interval) {
    sendToServer();        // send motion + HR to Flask
    checkFirebaseAlerts(); // listen for air-quality alerts
    lastSendTime = millis();
  }
  delay(200);
}

// ===== send to Flask for fall & AI =====
void sendToServer() {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    http.begin(client, serverUrl);
    http.addHeader("Content-Type", "application/json");

    StaticJsonDocument<300> doc;
    JsonArray features = doc.createNestedArray("features");
    features.add(ax); features.add(ay); features.add(az);
    features.add(gx); features.add(gy); features.add(gz);
    for (int i = 0; i < 5; i++) features.add(random(-1, 1));
    doc["heart_rate"] = heartRate;
    doc["user_id"] = "user123";
    doc["location"] = "12.9716,77.5946";

    String body;
    serializeJson(doc, body);

    int code = http.POST(body);
    if (code > 0) {
      String response = http.getString();
      StaticJsonDocument<512> resp;
      if (!deserializeJson(resp, response)) {
        String aiSummary = resp["ai_summary"] | "No summary";
        String activity = resp["predicted_activity"] | "unknown";
        sendToArduino("AI: " + aiSummary + " | HR:" + String(heartRate) + " | Act:" + activity);
      }
    } else {
      Serial.println("Error posting to Flask: " + String(code));
    }
    http.end();
  }
}

// ===== poll Firebase for Air Quality Alerts =====
void checkFirebaseAlerts() {
  String path = "/devices/" + String(WEARABLE_ID) + "/display";
  
  if (Firebase.RTDB.getJSON(&fbdo, path.c_str())) {
    FirebaseJson *json = fbdo.to<FirebaseJson *>();
    
    FirebaseJsonData msgData;
    FirebaseJsonData sevData;
    
    // Safely extract values
    json->get(msgData, "message");
    json->get(sevData, "severity");

    String message = msgData.stringValue;
    String severity = sevData.stringValue;

    if (message != lastAlertMsg && message.length() > 0) {
      lastAlertMsg = message;
      sendToArduino("ALERT: " + message + " | SEV:" + severity);
    }
  }
}


// ===== send text to Arduino over Serial =====
void sendToArduino(String msg) {
  Serial.println(msg);  // Send one line to Arduino
}
