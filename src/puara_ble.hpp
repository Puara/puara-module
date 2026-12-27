#pragma once
#include "puara_config.hpp"
#include "puara_midi.hpp"
#include "puara_osc_stream.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string_view>
#include <vector>

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Control;

// Bluetooth Low Energy: a MIDI port, and a serial port that carries the same messages as the
// USB cable. Without Bluetooth on the chip, or without the library NimBLE-Arduino in the
// project, the start functions print the reason and return false.
struct Bluetooth
{
  DeviceConfiguration& config;
  Control& control;

  // Public API
  bool start_midi();
  bool start_serial(int passkey);
  bool send_midi(MidiType type, int channel, int data1, int data2);
  void set_midi_handler(std::function<void(const MidiMessage&)> function);
  // Both functions do nothing when no computer uses the serial port
  void send_serial_data(std::string_view data);
  bool send_osc_packet(std::string_view packet);

  // Internal API
  bool start_device();
  bool start_services();
  void receive_midi(const uint8_t* data, std::size_t size);
  void run_midi_handler();
  void receive_serial(uint16_t connection, const uint8_t* data, std::size_t size);
  void write_serial(std::string_view data);
  void forget_connection(uint16_t connection);

  std::atomic<bool> midi_started{false};
  std::atomic<bool> serial_started{false};

  // Connections that receive the MIDI messages
  std::mutex midi_mutex;
  std::vector<uint16_t> midi_connections;
  BleMidiParser midi_parser;
  std::function<void(const MidiMessage&)> midi_handler;
  // The messages go from the Bluetooth task to the task that runs the handler
  QueueHandle_t midi_queue = nullptr;

  // The connection that uses the serial port, one at a time. It knows the passkey.
  std::atomic<int> serial_connection{-1};
  // The last connection that asked for the data of the serial port
  std::atomic<int> serial_subscriber{-1};
  std::mutex serial_mutex;
  // start_serial() gives the function that writes. Without it, the linker leaves the
  // Bluetooth library out of a firmware that does not use it.
  OscStream stream{control, nullptr};
};
}
