#pragma once

#include "puara_storage.hpp"

#include <esp_err.h>

#include <functional>
#include <unordered_map>
#include <vector>
#include <string>


namespace PuaraAPI
{
struct DeviceConfiguration;
struct Webserver;

// FIXME std::variant<std::string, double> instead
struct settingsVariables
{
  std::string name;
  std::string type;
  std::string textValue;
  double numberValue;
};
struct JSONSettings
{
  DeviceConfiguration& config;
  PuaraStorage& storage;

  // JSON documents of the sketch, in the format of config_to_json() and settings_to_json().
  // Empty when the sketch sets no default.
  std::string default_config_json;
  std::string default_settings_json;

  // public API:
  // Apply the defaults (built-in, then those of the sketch), then the values saved in NVS.
  void read_config_json();
  // Save in NVS. Return false when the values could not be serialized or saved.
  bool write_config_json();
  void read_settings_json();
  bool write_settings_json();
  // Erase the saved configuration and settings, then apply the defaults. Return false,
  // and change nothing, when NVS could not erase them.
  bool factory_reset();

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

  // Private API used by puara_web
  std::vector<settingsVariables> variables;
  std::unordered_map<std::string, int> variables_fields;
  std::function<void()> on_settings_changed;

  // Return false, and change nothing, when the document is not valid JSON of the expected
  // shape. A key or an entry that is not valid is skipped with a warning.
  bool apply_config_json(const std::string& contents);
  bool apply_settings_json(const std::string& contents, bool merge);
  // Apply the defaults, then the values saved in NVS. Return false
  // when neither could be applied.
  bool load_config();
  bool load_settings();
  void print_config() const;
  void print_settings() const;
  // NVS gets compact JSON. On a TinyPico, the 64 KB "puara" partition of our templates
  // can rewrite a settings document of about 29 KB, and a 20 KB default partition (for
  // example in the schemes of the Arduino IDE) about 4.7 KB.
  std::string config_to_json() const;
  std::string settings_to_json() const;
};
}
