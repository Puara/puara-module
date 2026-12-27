#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <iostream>
namespace PuaraAPI
{

inline constexpr unsigned short webserver_port = 80;

// Channel of the access point, and of the radio of a device that keeps the WiFi off
inline constexpr int default_wifi_channel = 6;

// The configuration of a device whose sketch sets no default. The defaults of the sketch
// (Puara::set_default_config_json) and then the values saved in NVS replace these values.
inline constexpr std::string_view builtin_config_json = R"({
    "device": "Puara",
    "id": 1,
    "author": "",
    "institution": "",
    "APpasswd": "mappings",
    "wifiSSID": "",
    "wifiPSK": "",
    "persistentAP": 1
})";

// The WiFi driver refuses an access point password outside this range (WPA2)
inline bool is_valid_ap_password(std::string_view password)
{
  return password.size() >= 8 && password.size() <= 63;
}

enum Monitors
{
  UART_MONITOR = 0,
  JTAG_MONITOR = 1,
  USB_MONITOR = 2
};

// A packet received with ESP-NOW. The data is valid only during the call of the function
// that receives it.
struct EspNowPacket
{
  // address of the sender, for example "24:0a:c4:00:00:01"
  std::string source;
  // strength of the signal in dBm
  int rssi;
  const uint8_t* data;
  std::size_t size;
};

enum MidiType : uint8_t
{
  MIDI_NOTE_OFF = 0x80,
  MIDI_NOTE_ON = 0x90,
  MIDI_POLY_PRESSURE = 0xA0,
  MIDI_CONTROL_CHANGE = 0xB0,
  MIDI_PROGRAM_CHANGE = 0xC0,
  MIDI_CHANNEL_PRESSURE = 0xD0,
  MIDI_PITCH_BEND = 0xE0
};

struct MidiMessage
{
  MidiType type;
  // 1 to 16
  uint8_t channel;
  // Note and velocity, or controller and value, for example. The values are 0 to 127.
  uint8_t data1;
  uint8_t data2;
};

struct DeviceConfiguration
{
  std::string dmiName;
  std::string device;
  unsigned int id;
  std::string author;
  std::string institution;
  std::string APpasswd;
  std::string wifiSSID;
  std::string wifiPSK;
  bool persistentAP = false;
};
} 