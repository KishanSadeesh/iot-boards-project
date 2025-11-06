#include <ESP8266WiFi.h>
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// ===== WiFi Credentials =====
const char* ssid = "OnePlus 11R 5G";
const char* password = "00005821";
// ===== Firebase Setup =====
#define API_KEY "AIzaSyBLWO0dPA-gaOPw9mbeYxozpceLb6Ot8sk"
#define DATABASE_URL "https://wearable-sub-project-default-rtdb.firebaseio.com"
#define DEVICE_ID "aq-01"

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

bool signupOK = false;

// ===== Sensor Pin =====
#define MQ135_PIN A0

// ===== Variables =====
float airQuality = 0;
float co_ppm = 0;
float lpg_ppm = 0;
float smoke_index = 0;
String severity;
bool toxicAlert = false;

unsigned long lastSend = 0;
const unsigned long INTERVAL = 5000; // 5 sec

// ===== Setup =====
void setup() {
  Serial.begin(115200);
  WiFi.begin(ssid, password);
  Serial.print("Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n✅ WiFi Connected");

  // Firebase setup
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;

  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("✅ Firebase Auth Success");
    signupOK = true;
  } else {
    Serial.printf("❌ Firebase signup failed: %s\n", config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
}

// ===== Loop =====
void loop() {
  if (Firebase.ready() && signupOK && (millis() - lastSend > INTERVAL)) {
    lastSend = millis();
    uploadAirData();
  }
}

// ===== Upload Air Data =====
void uploadAirData() {
  int analogValue = analogRead(MQ135_PIN); // 0-1023
  airQuality = map(analogValue, 0, 1023, 50, 400);
  co_ppm = map(analogValue, 0, 1023, 1, 20);
  lpg_ppm = map(analogValue, 0, 1023, 0, 5);
  smoke_index = map(analogValue, 0, 1023, 0, 10);

  // ===== Determine severity =====
  if (airQuality > 150 || co_ppm > 10 || smoke_index > 6) {
    severity = "HIGH";
    toxicAlert = true;
  } else if (airQuality > 100 || co_ppm > 6) {
    severity = "MODERATE";
    toxicAlert = false;
  } else {
    severity = "LOW";
    toxicAlert = false;
  }

  Serial.println("===== Air Quality Readings =====");
  Serial.printf("AQI: %.1f | CO: %.1f | LPG: %.1f | Smoke: %.1f | Severity: %s\n",
                airQuality, co_ppm, lpg_ppm, smoke_index, severity.c_str());

  FirebaseJson air;
  air.set("aqi", airQuality);
  air.set("co_ppm", co_ppm);
  air.set("lpg_ppm", lpg_ppm);
  air.set("smoke_idx", smoke_index);
  air.set("severity", severity);
  air.set("toxic_alert", toxicAlert);
  air.set("timestamp", millis());

  String path = "/devices/" + String(DEVICE_ID) + "/air";

  if (Firebase.RTDB.setJSON(&fbdo, path.c_str(), &air)) {
    Serial.println("✅ Data Uploaded to Firebase");
  } else {
    Serial.println("❌ Upload Failed: " + fbdo.errorReason());
  }

  // Optional serial alert
  if (toxicAlert) {
    Serial.println("🚨 TOXIC ALERT! Unsafe air detected!");
  }
}
