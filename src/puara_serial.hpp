#pragma once
#include "puara_config.hpp"
#include "puara_filesystem.hpp"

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

// Longest command accepted, in bytes, without its line ending. Longer commands are
// discarded with an error message.
#ifndef PUARA_SERIAL_MAX_LINE
#define PUARA_SERIAL_MAX_LINE 4096
#endif

// A command ends at "\n" or "\r". It also ends when no byte arrives for this many
// milliseconds, so that host tools sending commands without a line ending (such as
// puara-serial-manager) keep working. Set it to 0 to rely on line endings only.
#ifndef PUARA_SERIAL_IDLE_MS
#define PUARA_SERIAL_IDLE_MS 500
#endif

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Device;
struct SPIFFS;
struct JSONSettings;

struct Serial
{
  DeviceConfiguration& config;
  Device& device;
  PuaraFileSystem fs;
  JSONSettings& settings;

  // Set default monitor as UART
  int module_monitor = PuaraAPI::UART_MONITOR;

  // public API
  bool start_serial_listening();
  void send_serial_data(std::string data);

  // private API
  void interpret_serial();
  void handle_command(const std::string& line);
  // Sends "<<<OK command>>>" or "<<<ERR command: detail>>>". A non-empty detail
  // follows the command after ": " in both cases.
  void send_reply(bool ok, std::string_view command, const std::string& detail = {});
  void send_read_result(std::string_view command, const JSONReadResult& result);
  void uart_monitor();
  void jtag_monitor();
  void usb_monitor();

  // Line assembly, called by the monitor task only
  void receive_bytes(const char* data, std::size_t length);
  void check_idle();
  void emit_line();

  char serial_data[PUARA_SERIAL_BUFSIZE];
  std::string line_buffer;
  bool line_overflow = false;
  TickType_t last_byte_tick = 0;

  // Complete lines go from the monitor task to the interpreter task through this
  // queue. Each item is a heap-allocated std::string* owned by the receiver.
  QueueHandle_t command_queue = nullptr;
  bool listening = false;
};
}
