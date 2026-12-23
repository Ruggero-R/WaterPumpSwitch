#include "src/boards/GigaAdapter.h"
#include "src/boards/OptaAdapter.h"
#include "arduino_secrets.h"

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>

using namespace water_pump;

namespace {

const uint16_t status_port = 8080;
const uint32_t poll_interval_ms = 1000;

IPAddress opta_address(192, 168, 4, 1);

#if defined(ARDUINO_OPTA)
WiFiServer status_server(status_port);
RelayCommand opta_relay_command = RelayCommand::off;

void setupOpta() {
    Serial.begin(115200);
    WiFi.beginAP(SECRET_SSID, SECRET_PASS);
    status_server.begin();
}

void loopOpta() {
    WiFiClient client = status_server.accept();
    if (!client) {
        return;
    }

    while (client.connected()) {
        if (!client.available()) {
            delay(1);
            continue;
        }

        String request = client.readStringUntil('\n');
        request.trim();
        if (request != "{\"v\":1,\"type\":\"get_status\"}") {
            continue;
        }

        if (opta_relay_command == RelayCommand::on) {
            client.println("{\"v\":1,\"relay_command\":\"ON\"}");
        } else {
            client.println("{\"v\":1,\"relay_command\":\"OFF\"}");
        }
    }
    client.stop();
}
#endif

#if defined(ARDUINO_GIGA)
WiFiClient status_client;
water_pump::GigaStatusState giga_status;
uint32_t last_poll_ms = 0;
uint32_t next_reconnect_ms = 0;
uint8_t reconnect_failures = 0;
CommunicationStatus displayed_status = CommunicationStatus::unknown;

void printGigaStatus(CommunicationStatus status) {
    Serial.print("Relay command: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else if (giga_status.relay_command == RelayCommand::on) {
        Serial.println("ON");
    } else {
        Serial.println("OFF");
    }

    Serial.print("Communication: ");
    if (status == CommunicationStatus::live) {
        Serial.println("Live");
    } else if (status == CommunicationStatus::stale) {
        Serial.println("Stale");
    } else {
        Serial.println("Unknown");
    }
}

void setupGiga() {
    Serial.begin(115200);
    printGigaStatus(CommunicationStatus::unknown);
    WiFi.begin(SECRET_SSID, SECRET_PASS);
}

void reconnectGiga(uint32_t now_ms) {
    if (status_client.connected()) {
        status_client.stop();
    }
    if (now_ms < next_reconnect_ms) {
        return;
    }

    const uint8_t next_failure =
        reconnect_failures == 255 ? 255 : reconnect_failures + 1;
    next_reconnect_ms =
        now_ms + reconnectBackoffMs(next_failure);
    status_client.connect(opta_address, status_port);
    if (status_client.connected()) {
        reconnect_failures = 0;
    } else {
        reconnect_failures = next_failure;
    }
}

void loopGiga() {
    const uint32_t now_ms = millis();
    CommunicationStatus status = refreshGigaStatus(giga_status, now_ms);

    if (!status_client.connected()) {
        reconnectGiga(now_ms);
    } else if (now_ms - last_poll_ms >= poll_interval_ms) {
        last_poll_ms = now_ms;
        status_client.println("{\"v\":1,\"type\":\"get_status\"}");
    }

    if (status_client.available()) {
        String frame = status_client.readStringUntil('\n');
        frame.trim();
        RelayCommand command = RelayCommand::off;
        char frame_buffer[128];
        frame.toCharArray(frame_buffer, sizeof(frame_buffer));
        if (parseStatusResponse(
                frame_buffer,
                (uint16_t)frame.length(),
                command)) {
            acknowledgeGigaStatus(giga_status, command, now_ms);
            status = CommunicationStatus::live;
        }
    }

    status = refreshGigaStatus(giga_status, now_ms);
    if (status == CommunicationStatus::stale &&
        status_client.connected()) {
        status_client.stop();
        reconnect_failures = 0;
        next_reconnect_ms =
            now_ms + reconnectBackoffMs(1);
    }

    if (status != displayed_status) {
        displayed_status = status;
        printGigaStatus(status);
    }
}
#endif

}

void setup() {
#if defined(ARDUINO_OPTA)
    setupOpta();
#elif defined(ARDUINO_GIGA)
    setupGiga();
#endif
}

void loop() {
#if defined(ARDUINO_OPTA)
    loopOpta();
#elif defined(ARDUINO_GIGA)
    loopGiga();
#endif
}
