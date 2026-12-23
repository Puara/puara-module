#pragma once
#include "puara_config.hpp"
#include "puara_settings.hpp"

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

// Longest command or OSC packet accepted, in bytes, without its line ending or framing.
// Longer commands are discarded with an error message.
#ifndef PUARA_SERIAL_MAX_LINE
#define PUARA_SERIAL_MAX_LINE 4096
#endif

// A command ends at "\n" or "\r". It also ends when no byte arrives for this many
// milliseconds, so that host tools sending commands without a line ending (such as
// puara-serial-manager) keep working. Set it to 0 to rely on line endings only. An OSC
// frame without its end is discarded after the same time.
#ifndef PUARA_SERIAL_IDLE_MS
#define PUARA_SERIAL_IDLE_MS 500
#endif

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Device;
struct JSONSettings;
struct Control;
struct OSCMessage;

struct Serial
{
  DeviceConfiguration& config;
  Device& device;
  JSONSettings& settings;
  Control& control;

  // Set default monitor as UART
  int module_monitor = PuaraAPI::UART_MONITOR;

  // public API
  bool start_serial_listening();
  void send_serial_data(std::string data);

  // private API
  void interpret_serial();
  void handle_command(const std::string& line);
  void handle_osc_packet(const std::string& packet);
  void handle_osc_text(const std::string& line);
  // Sends "<<<OK command>>>" or "<<<ERR command: detail>>>". A non-empty detail
  // follows the command after ": " in both cases.
  void send_reply(bool ok, std::string_view command, const std::string& detail = {});
  void send_osc_frame(const OSCMessage& message);
  void send_osc_error(const std::string& reason);
  void send_read_result(std::string_view command, const JSONReadResult& result);
  void uart_monitor();
  void jtag_monitor();
  void usb_monitor();

  // Line and frame assembly, called by the monitor task only
  void receive_bytes(const char* data, std::size_t length);
  void check_idle();
  void receive_frame_byte(char c);
  void end_frame();
  void emit_line();
  void enqueue(std::string&& data, bool osc_packet);

  char serial_data[PUARA_SERIAL_BUFSIZE];
  std::string line_buffer;
  bool line_overflow = false;
  // An OSC frame uses line_buffer too, from its first end byte to its last one
  bool in_frame = false;
  bool frame_escape = false;
  TickType_t last_byte_tick = 0;

  struct Command
  {
    std::string data;
    // data is a binary OSC packet, or a line of text
    bool osc_packet;
  };
  // Complete commands go from the monitor task to the interpreter task through this
  // queue. Each item is a heap-allocated Command* owned by the receiver.
  QueueHandle_t command_queue = nullptr;
  bool listening = false;
};
}
