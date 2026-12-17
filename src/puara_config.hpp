#pragma once
#include <string>
#include <iostream>
namespace PuaraAPI
{

inline constexpr unsigned short webserver_port = 80;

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