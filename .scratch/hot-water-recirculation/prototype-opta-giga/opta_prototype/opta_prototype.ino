#include <WiFi.h>

// Bench prototype only: no relay or pump outputs are used.
const char ssid[] = "WaterPump-Bench";
WiFiServer server(8080);
bool simulatedPumpOn = false;

void setup() {
  Serial.begin(115200);
  while (!Serial) {}
  Serial.println("BENCH ONLY. Enter a temporary Wi-Fi password (8-63 characters):");
  String password;
  while (password.length() < 8 || password.length() > 63) {
    while (!Serial.available()) {}
    password = Serial.readStringUntil('\n');
    password.trim();
    if (password.length() < 8 || password.length() > 63) {
      Serial.println("Password must contain 8-63 characters. Try again:");
    }
  }

  WiFi.config(IPAddress(192, 168, 42, 1));
  if (WiFi.beginAP(ssid, password.c_str()) != WL_AP_LISTENING) {
    Serial.println("ERROR: Could not start access point. Reset to retry.");
    while (true) { delay(1000); }
  }
  server.begin();
  Serial.println("Access point ready at 192.168.42.1:8080; simulated pump OFF");
}

void loop() {
  WiFiClient client = server.accept();
  if (!client) return;

  unsigned long lastByte = millis();
  String request;
  bool complete = false;
  while (millis() - lastByte < 5000) {
    int byteRead = client.read();
    if (byteRead < 0) {
      // Let the Mbed socket reader run while waiting for data.
      delay(1);
      continue;
    }
    lastByte = millis();
    if (byteRead == '\n') {
      complete = true;
      break;
    }
    if (request.length() >= 16) break;
    request += static_cast<char>(byteRead);
  }
  request.trim();
  if (complete && request == "ON") simulatedPumpOn = true;
  else if (complete && request == "OFF") simulatedPumpOn = false;
  else if (!complete || request != "STATUS") {
    client.println("ERROR");
    client.stop();
    Serial.println("Invalid request");
    return;
  }

  client.println(simulatedPumpOn ? "ON" : "OFF");
  Serial.print("Request: ");
  Serial.print(request);
  Serial.print("; simulated pump: ");
  Serial.println(simulatedPumpOn ? "ON" : "OFF");
  client.stop();
}
