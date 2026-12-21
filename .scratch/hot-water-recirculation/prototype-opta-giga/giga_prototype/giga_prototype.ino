#include <WiFi.h>
#include <Arduino_H7_Video.h>
#include <ArduinoGraphics.h>

// Bench prototype only: the displayed pump state is simulated, not feedback.
const char ssid[] = "WaterPump-Bench";
const IPAddress optaIP(192, 168, 42, 1);
Arduino_H7_Video display(800, 480, GigaDisplayShield);
String password;
String state = "UNKNOWN";
String connection = "Starting";
unsigned long lastPoll = 0;

void showStatus() {
  Serial.print("Link: ");
  Serial.print(connection);
  Serial.print("; simulated pump: ");
  Serial.println(state);

  display.beginDraw();
  display.background(15, 25, 30);
  display.clear();
  display.stroke(255, 255, 255);
  display.textFont(Font_5x7);
  display.textSize(3);
  display.text("BENCH PROTOTYPE", 30, 40);
  display.text("Link: " + connection, 30, 110);
  display.text("Simulated pump: " + state, 30, 180);
  display.text("Not real pump feedback", 30, 250);
  display.text("USB serial: O = ON, F = OFF", 30, 320);
  display.endDraw();
}

void exchange(const char *request) {
  WiFiClient client;
  client.setTimeout(8000);
  if (!client.connect(optaIP, 8080)) {
    connection = "Opta unreachable";
    state = "UNKNOWN";
  } else {
    client.println(request);
    String reply = client.readStringUntil('\n');
    reply.trim();
    if (reply == "ON" || reply == "OFF") {
      connection = "Connected";
      state = reply;
    } else {
      connection = "Invalid or no reply";
      state = "UNKNOWN";
    }
    client.stop();
  }
  showStatus();
}

void setup() {
  Serial.begin(115200);
  if (display.begin()) {
    while (!Serial) {}
    Serial.println("ERROR: Display initialization failed.");
    while (true) { delay(1000); }
  }
  showStatus();
  while (!Serial) {}
  Serial.println("BENCH ONLY. Enter the same temporary Wi-Fi password as on Opta:");
  while (password.length() < 8 || password.length() > 63) {
    while (!Serial.available()) {}
    password = Serial.readStringUntil('\n');
    password.trim();
    if (password.length() < 8 || password.length() > 63) {
      Serial.println("Password must contain 8-63 characters. Try again:");
    }
  }
  connection = "Connecting";
  showStatus();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    state = "UNKNOWN";
    connection = "Connecting";
    showStatus();
    if (WiFi.begin(ssid, password.c_str()) != WL_CONNECTED) {
      connection = "Wi-Fi failed";
      showStatus();
      delay(5000);
      return;
    }
    exchange("STATUS");
    lastPoll = millis();
  }

  while (Serial.available()) {
    char command = Serial.read();
    if (command == 'O' || command == 'o') exchange("ON");
    else if (command == 'F' || command == 'f') exchange("OFF");
  }

  if (millis() - lastPoll >= 3000) {
    lastPoll = millis();
    exchange("STATUS");
  }
}
