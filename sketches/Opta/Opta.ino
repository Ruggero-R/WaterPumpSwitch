#include <boards/OptaAdapter.h>
#include <boards/NetworkConfig.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>

using namespace water_pump;

namespace {

const uint16_t status_port = 8080;
const uint32_t client_idle_timeout_ms = 5000;

WiFiServer status_server(status_port);
WiFiClient status_client;
RelayCommand opta_relay_command = RelayCommand::off;
uint32_t last_client_activity_ms = 0;
char request_frame[128];
size_t request_length = 0;
bool request_overflow = false;

}

void setup() {
    Serial.begin(115200);
    WiFi.config(network::opta_address, network::opta_netmask, network::opta_address);
    if (WiFi.beginAP(SECRET_SSID, SECRET_PASS) != WL_AP_LISTENING) {
        Serial.println("Failed to start Opta Wi-Fi access point");
        return;
    }
    status_server.begin();
}

void loop() {
    if (!status_client.connected()) {
        status_client = status_server.accept();
        if (!status_client.connected()) {
            return;
        }
        last_client_activity_ms = millis();
        request_length = 0;
        request_overflow = false;
    }

    size_t bytes_read = 0;
    while (status_client.available() && bytes_read < sizeof(request_frame)) {
        const int byte = status_client.read();
        if (byte < 0) {
            break;
        }
        ++bytes_read;
        last_client_activity_ms = millis();

        if (byte == '\n') {
            if (!request_overflow) {
                request_frame[request_length] = '\0';
                String request(request_frame);
                request.trim();
                if (request == "{\"v\":1,\"type\":\"get_status\"}") {
                    if (opta_relay_command == RelayCommand::on) {
                        status_client.println("{\"v\":1,\"relay_command\":\"ON\"}");
                    } else {
                        status_client.println("{\"v\":1,\"relay_command\":\"OFF\"}");
                    }
                }
            }
            request_length = 0;
            request_overflow = false;
        } else if (byte != '\0' && request_length < sizeof(request_frame) - 1) {
            request_frame[request_length++] = static_cast<char>(byte);
        } else {
            request_overflow = true;
        }
    }

    if (millis() - last_client_activity_ms >= client_idle_timeout_ms) {
        status_client.stop();
    }
}
