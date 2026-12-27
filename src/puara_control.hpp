#pragma once
#include "puara_osc.hpp"

#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

struct cJSON;

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Device;
struct JSONSettings;
struct WiFi;

// Executes the OSC commands that give access to what the web pages show and change. The
// addresses are /<device name>/<command>, and the book lists the commands.
struct Control
{
  using Reply = std::function<void(const OSCMessage&)>;

  DeviceConfiguration& config;
  Device& device;
  JSONSettings& settings;
  WiFi& wifi;

  // Name in the addresses. config.dmiName can hold a new name that applies only after a
  // reboot, so this keeps the name that the device had when it started.
  std::string name;

  // Ignores a message for another device. Any other request gets a last reply at its own
  // address when it succeeds, or at /<device name>/error.
  void handle(const OSCMessage& request, const Reply& reply);
  void reply_error(const std::string& address, const std::string& reason, const Reply& reply) const;

  // private API
  // The serial port and the Bluetooth serial port can receive messages at the same time
  std::mutex mutex;
  // The part of the address after the device name, when the message is for this device
  std::optional<std::string> command_path(std::string_view address) const;
  std::string address_of(std::string_view path) const;
  void ping(const Reply& reply);
  void info(const std::string& item, const Reply& reply);
  void scan(const Reply& reply);
  void read_config(const std::string& key, const Reply& reply);
  void write_config(const std::string& key, const OSCArgument& value, const Reply& reply);
  void read_settings(const std::string& setting, const Reply& reply);
  void write_setting(const std::string& setting, const OSCArgument& value, const Reply& reply);
  void reboot();
};
}
