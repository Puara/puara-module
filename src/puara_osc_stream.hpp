#pragma once
#include "puara_config.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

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
struct Control;
struct OSCMessage;

// Executes the OSC messages that arrive on a port as lines of text or as SLIP frames, and
// writes the replies on the same port. Each port has its own OscStream.
struct OscStream
{
  Control& control;
  // Writes one piece of text or one frame on the port. The interpreter task and the tasks of
  // the sketch call it.
  std::function<void(std::string_view data, bool binary)> write;

  // Creates the task that executes the messages
  bool start(const char* task_name);

  // The task that reads the port calls these two functions
  void receive_bytes(const char* data, std::size_t length);
  void check_frame_timeout();

  // Writes a line of text between the marks that separate it from the debug output
  void send_text(std::string_view text);
  // Writes an OSC packet in a frame. Returns false when the data is not an OSC packet.
  bool send_osc_packet(std::string_view packet);

  // private API
  void interpret();
  void handle_packet(const std::string& packet);
  void handle_line(const std::string& line);
  // A reply has the form of its request, binary or text
  void send_message(const OSCMessage& message, bool binary);
  void send_error(const std::string& reason, bool binary);
  void receive_frame_byte(char c);
  void end_frame();
  void emit_line();
  void enqueue(std::string&& data, bool binary);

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
  // Complete messages go from the task that reads the port to the interpreter task through
  // this queue. Each item is a heap-allocated Input* owned by the receiver.
  QueueHandle_t input_queue = nullptr;
};
}
