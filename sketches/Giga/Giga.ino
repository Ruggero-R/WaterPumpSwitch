#include <boards/GigaAdapter.h>
#include <boards/NetworkConfig.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>

using namespace water_pump;

namespace {

const uint16_t status_port = 8080;
const uint32_t poll_interval_ms = 1000;
const uint32_t stale_after_ms = 5000;
const uint32_t socket_timeout_ms = 25;
const char status_request[] = "{\"v\":1,\"type\":\"get_status\"}\n";

IPAddress opta_address(network::opta_address);
WiFiClient status_client;
GigaStatusState giga_status;
uint32_t last_poll_ms = 0;
uint32_t last_reconnect_ms = 0;
uint32_t reconnect_delay_ms = 0;
uint32_t last_connection_response_ms = 0;
uint8_t reconnect_failures = 0;
CommunicationStatus displayed_status = CommunicationStatus::unknown;
char response_frame[128];
size_t response_length = 0;
bool response_overflow = false;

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

void scheduleReconnect(uint32_t now_ms) {
    if (reconnect_failures < 255) {
        ++reconnect_failures;
    }
    last_reconnect_ms = now_ms;
    reconnect_delay_ms = reconnectBackoffMs(reconnect_failures);
}

void reconnectGiga(uint32_t now_ms) {
    if (now_ms - last_reconnect_ms < reconnect_delay_ms) {
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        status_client.stop();
        WiFi.begin(SECRET_SSID, SECRET_PASS);
    }

    if (WiFi.status() == WL_CONNECTED) {
        response_length = 0;
        response_overflow = false;
        status_client.connect(opta_address, status_port);
    }

    if (status_client.connected()) {
        last_connection_response_ms = millis();
    } else {
        scheduleReconnect(millis());
    }
}

}

void setup() {
    Serial.begin(115200);
    printGigaStatus(CommunicationStatus::unknown);
    status_client.setSocketTimeout(socket_timeout_ms);
    WiFi.begin(SECRET_SSID, SECRET_PASS);
}

void loop() {
    uint32_t now_ms = millis();
    CommunicationStatus status = refreshGigaStatus(giga_status, now_ms);
    if (status != displayed_status) {
        displayed_status = status;
        printGigaStatus(status);
    }

    if (!status_client.connected()) {
        if (status != CommunicationStatus::live) {
            reconnectGiga(now_ms);
            now_ms = millis();
        }
    } else if (now_ms - last_poll_ms >= poll_interval_ms &&
               (status != CommunicationStatus::live ||
                now_ms - giga_status.last_valid_response_ms <
                    stale_after_ms - socket_timeout_ms)) {
        last_poll_ms = now_ms;
        if (status_client.print(status_request) != sizeof(status_request) - 1) {
            Serial.println("Failed to send status request");
            status_client.stop();
            scheduleReconnect(millis());
        }
    }

    while (status_client.available()) {
        const int byte = status_client.read();
        if (byte < 0) {
            break;
        }
        if (byte == '\n') {
            RelayCommand command = RelayCommand::off;
            if (!response_overflow &&
                parseStatusResponse(response_frame, response_length, command)) {
                now_ms = millis();
                acknowledgeGigaStatus(giga_status, command, now_ms);
                last_connection_response_ms = now_ms;
                reconnect_failures = 0;
                reconnect_delay_ms = 0;
            }
            response_length = 0;
            response_overflow = false;
        } else if (response_length < sizeof(response_frame)) {
            response_frame[response_length++] = static_cast<char>(byte);
        } else {
            response_overflow = true;
        }
    }

    now_ms = millis();
    status = refreshGigaStatus(giga_status, now_ms);
    if (status != displayed_status) {
        displayed_status = status;
        printGigaStatus(status);
    }

    if (status_client.connected() &&
        now_ms - last_connection_response_ms >= stale_after_ms) {
        status_client.stop();
        scheduleReconnect(millis());
    }
}
