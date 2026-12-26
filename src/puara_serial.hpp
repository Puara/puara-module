#pragma once
#include "puara_config.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <cstddef>
#include <string>
#include <string_view>

// Size of the buffer used for each read from the serial driver, and of the driver RX
// buffers.
#ifndef PUARA_SERIAL_BUFSIZE
#define PUARA_SERIAL_BUFSIZE 1024
#endif

// Longest line or OSC packet accepted, in bytes, without its line ending or framing. Longer
// messages are discarded with an error message.
#ifndef PUARA_SERIAL_MAX_LINE
#define PUARA_SERIAL_MAX_LINE 4096
#endif

// An OSC frame that receives no byte for this many milliseconds is discarded
#ifndef PUARA_SERIAL_FRAME_TIMEOUT_MS
#define PUARA_SERIAL_FRAME_TIMEOUT_MS 500
#endif

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Control;
struct OSCMessage;

struct Serial
{
  DeviceConfiguration& config;
  Control& control;

  // Set default monitor as UART
  int module_monitor = PuaraAPI::UART_MONITOR;

  // public API
  bool start_serial_listening();
  void send_serial_data(std::string data);
  // Sends an OSC packet in a frame. Returns false when the data is not an OSC packet.
  bool send_osc_packet(std::string_view packet);

  // private API
  void interpret_serial();
  void handle_packet(const std::string& packet);
  void handle_line(const std::string& line);
  // A reply has the form of its request, binary or text
  void send_message(const OSCMessage& message, bool binary);
  void send_frame(std::string_view packet);
  void send_error(const std::string& reason, bool binary);
  void uart_monitor();
  void jtag_monitor();
  void usb_monitor();

  // Line and frame assembly, called by the monitor task only
  void receive_bytes(const char* data, std::size_t length);
  void check_frame_timeout();
  void receive_frame_byte(char c);
  void end_frame();
  void emit_line();
  void enqueue(std::string&& data, bool binary);

  char serial_data[PUARA_SERIAL_BUFSIZE];
  std::string line_buffer;
  bool line_overflow = false;
  // An OSC frame uses line_buffer too, from its first end byte to its last one
  bool in_frame = false;
  bool frame_escape = false;
  TickType_t last_byte_tick = 0;

  struct Input
  {
    std::string data;
    // data is an OSC packet, or a line of text
    bool binary;
  };
  // Complete messages go from the monitor task to the interpreter task through this
  // queue. Each item is a heap-allocated Input* owned by the receiver.
  QueueHandle_t input_queue = nullptr;
  bool listening = false;
};
}
