#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "MAX30100_PulseOximeter.h"
#include "time.h"
#include "esp_sntp.h"

// ==== WiFi config ====
const char *ssid = "24.";
const char *password = "khongcomatkhau";

// ==== MQTT config ====
const char *mqtt_broker = "broker.hivemq.com";
const char *mqtt_username = "bao";
const char *mqtt_password = "123123123";
const int mqtt_port = 1883;
String userId = "default"; 
String currentTopic = "esp32/" + userId + "/data";

WiFiClient espClient;
PubSubClient client(espClient);

// ==== MAX30100 config ====
#define REPORTING_PERIOD_MS 1000
PulseOximeter pox;
uint32_t tsLastReport = 0;

// ==== NTP config ====
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 7 * 3600;  // GMT+7
const int   daylightOffset_sec = 0;

// ==== Callback khi nhận message từ broker ====
void callback(char *topic, byte *payload, unsigned int length) {
  String message;
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  if (String(topic) == "esp32/setuser") {
    userId = message;
    currentTopic = "esp32/" + userId + "/data";
    Serial.println("Updated user ID to: " + userId);
    Serial.println("New topic: " + currentTopic);
  }
}

// ==== Callback khi phát hiện nhịp tim ====
void onBeatDetected() {
  Serial.println("♥ Beat detected!");
}

// ==== Lấy thời gian hiện tại ====
String getTimeString() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    Serial.println("Failed to obtain time");
    return "unknown";
  }
  char timeString[30];
  strftime(timeString, sizeof(timeString), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(timeString);
}

// ==== Setup ====
void setup() {
  Serial.begin(115200);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("Connected to WiFi");

  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  client.setServer(mqtt_broker, mqtt_port);
  client.setCallback(callback);

  while (!client.connected()) {
    String client_id = "esp32-client-";
    client_id += String(WiFi.macAddress());
    Serial.printf("Connecting as %s ...\n", client_id.c_str());
    if (client.connect(client_id.c_str())) {   // không dùng user/pass
      Serial.println("MQTT connected!");
    } else {
      Serial.print("failed with state ");
      Serial.println(client.state());
      delay(2000);
    }
  }

  client.subscribe("esp32/setuser");

  Serial.print("Initializing MAX30100...");
  if (!pox.begin()) {
    Serial.println("FAILED");
    for (;;);
  } else {
    Serial.println("SUCCESS");
  }

  pox.setIRLedCurrent(MAX30100_LED_CURR_7_6MA);
  pox.setOnBeatDetectedCallback(onBeatDetected);
}

// ==== Loop ====
void loop() {
  client.loop();
  pox.update();

  if (millis() - tsLastReport > REPORTING_PERIOD_MS) {
    float heartRate = pox.getHeartRate();
    float spo2 = pox.getSpO2();

    String status = "Normal";
    if (heartRate < 50) status = "Low HR";
    else if (heartRate > 120) status = "High HR";

    String timestamp = getTimeString();

    Serial.printf("Heart rate: %.2f bpm | SpO2: %.2f %% | Status: %s | Time: %s\n",
                  heartRate, spo2, status.c_str(), timestamp.c_str());

    String payload = "{";
    payload += "\"heart_rate\": " + String(heartRate, 2) + ",";
    payload += "\"spo2\": " + String(spo2, 2) + ",";
    payload += "\"status\": \"" + status + "\",";
    payload += "\"timestamp\": \"" + timestamp + "\"";
    payload += "}";

    client.publish(currentTopic.c_str(), payload.c_str());
    Serial.println("Published to MQTT: " + payload);

    tsLastReport = millis();
  }
}
