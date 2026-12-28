#pragma once
#include <cstddef>
namespace rm::limits {
constexpr int MqttPort = 3333, UdpPort = 3334;
constexpr int MaxDatagram = 1400, HeaderSize = 8, MaxPayload = 1392;
constexpr int CustomDownBytes = 60, CustomUpBytes = 300;
constexpr int ControlIntervalMs = 14; // <= 75 Hz, conservative 71.4 Hz
constexpr int EventIntervalMs = 100; // <= 10 Hz
constexpr std::size_t MaxFrameBytes = 8 * 1024 * 1024;
constexpr std::size_t MaxPendingBytes = 16 * 1024 * 1024;
constexpr int MaxPendingFrames = 8;
}

