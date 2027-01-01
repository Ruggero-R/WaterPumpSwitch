#pragma once

#include <cstdint>

namespace water_pump {
namespace network {

constexpr uint16_t status_port = 8080;
constexpr uint16_t discovery_port = 8081;
constexpr uint32_t announce_interval_ms = 2000;
constexpr char opta_announce[] = "{\"v\":2,\"type\":\"opta_announce\"}";

}
}
