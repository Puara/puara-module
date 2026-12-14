#pragma once

#if defined(PUARA_SPIFFS)
#include "puara_spiffs.hpp"
#else
#include "puara_littlefs.hpp"
#endif

#include <esp_err.h>

#include <functional>
#include <unordered_map>
#include <vector>
#include <string>


namespace PuaraAPI
{
struct DeviceConfiguration;
struct Serial;
struct Webserver;

// FIXME std::variant<std::string, double> instead
struct settingsVariables
{
  std::string name;
  std::string type;
  std::string textValue;
  double numberValue;
};
// Outcome of reading a configuration or settings payload
struct JSONReadResult
{
  // false when the payload was not applied at all
  bool ok = true;
  // reason, when ok is false
  std::string error;
  // keys (config) or entries (settings) that were skipped
  std::vector<std::string> ignored;
};

struct JSONSettings // TODO: remove from puara_filesystem
{
  DeviceConfiguration& config;
  PuaraFileSystem& fs;

  // public API:
  void read_config_json();
  // Return false when the file could not be serialized or written
  bool write_config_json();
  void read_settings_json();
  bool write_settings_json();

  void set_settings_changed_handler(std::function<void()>);

  // Updates a variable from a string obtained from a web request
  void update_variable_from_string(const std::string& field, const std::string& str_token);

  // Return 0 or an empty string, and log an error, when the setting does not exist
  // or has the other type.
  double getVarNumber(const std::string& varName);
  std::string getVarText(const std::string& varName);

  // Returns nullptr when the setting does not exist
  const settingsVariables* find_variable(const std::string& varName) const;

  // Create the setting if needed, or replace its value and type. The change stays in
  // memory until write_settings_json() saves it.
  void setVarNumber(const std::string& varName, double value);
  void setVarText(const std::string& varName, const std::string& value);
  // Returns false when no setting has this name
  bool removeVar(const std::string& varName);
  settingsVariables& find_or_create_variable(const std::string& varName);

  friend class Webserver;
  friend class Serial;

  // Private API used by puara_web
  std::vector<settingsVariables> variables;
  std::unordered_map<std::string, int> variables_fields;
  std::function<void()> on_settings_changed;

  // Private API used by puara_serial
  JSONReadResult read_settings_json_internal(std::string& contents, bool merge = false);
  JSONReadResult read_config_json_internal(std::string& contents);
  void merge_settings_json(std::string& new_contents);
};
}
