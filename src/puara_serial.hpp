#pragma once
#include "puara_config.hpp"
#include "puara_osc_stream.hpp"

#include <string>
#include <string_view>

// Size of the buffer used for each read from the serial driver, and of the driver RX
// buffers.
#ifndef PUARA_SERIAL_BUFSIZE
#define PUARA_SERIAL_BUFSIZE 1024
#endif

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Control;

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
  void write_text(std::string_view text);
  void write_frame(std::string_view frame);
  void uart_monitor();
  void jtag_monitor();
  void usb_monitor();

  OscStream stream{control, [this](std::string_view data, bool binary) {
                     if(binary)
                       write_frame(data);
                     else
                       write_text(data);
                   }};
  char serial_data[PUARA_SERIAL_BUFSIZE];
  bool listening = false;
};
}
