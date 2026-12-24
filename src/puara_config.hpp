#pragma once
#include <string>
#include <string_view>
#include <iostream>
namespace PuaraAPI
{

inline constexpr unsigned short webserver_port = 80;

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