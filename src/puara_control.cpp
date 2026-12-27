#include "puara_control.hpp"

#include "puara_config.hpp"
#include "puara_device.hpp"
#include "puara_settings.hpp"
#include "puara_utils.hpp"
#include "puara_wifi.hpp"

#include <cJSON.h>

#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>

namespace PuaraAPI
{
namespace
{
constexpr unsigned int max_id = std::numeric_limits<unsigned int>::max();

using JSONDocument = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

OSCArgument argument_of(const cJSON* item)
{
  if(cJSON_IsString(item))
  {
    return std::string{item->valuestring};
  }
  return item->valuedouble;
}

OSCArgument argument_of(const settingsVariables& variable)
{
  if(variable.type == "text")
  {
    return variable.textValue;
  }
  return variable.numberValue;
}

// Returns an empty string when the new value can replace the current one
std::string type_error(const OSCArgument& current, const OSCArgument& value)
{
  if(std::holds_alternative<std::string>(current))
  {
    return std::holds_alternative<std::string>(value) ? "" : "expected a text value";
  }
  const double* number = std::get_if<double>(&value);
  return number != nullptr && std::isfinite(*number) ? "" : "expected a number";
}

// Returns an empty string when the configuration can hold the value. The WiFi driver refuses
// or cuts the texts outside these limits.
std::string limit_error(const std::string& key, const OSCArgument& value)
{
  if(const double* number = std::get_if<double>(&value))
  {
    const bool valid = key != "id" || (*number >= 0 && *number <= max_id);
    return valid ? "" : "expected a number between 0 and " + std::to_string(max_id);
  }
  const std::string& text = std::get<std::string>(value);
  if(key == "APpasswd" && !is_valid_ap_password(text))
  {
    return "expected 8 to 63 characters";
  }
  if(key == "wifiSSID" && text.size() > 32)
  {
    return "expected at most 32 characters";
  }
  if(key == "wifiPSK" && text.size() > 64)
  {
    return "expected at most 64 characters";
  }
  return {};
}
}

std::string Control::address_of(std::string_view path) const
{
  return "/" + name + "/" + std::string{path};
}

void Control::reply_error(
    const std::string& address, const std::string& reason, const Reply& reply) const
{
  reply({address_of("error"), {address, reason}});
}

std::optional<std::string> Control::command_path(std::string_view address) const
{
  // the name can contain a slash, so the exact name comes before the wildcards
  const std::string prefix = address_of("");
  if(address.substr(0, prefix.size()) == prefix)
  {
    return std::string{address.substr(prefix.size())};
  }
  const std::size_t slash = address.find('/', 1);
  if(slash == std::string_view::npos
     || !matches_osc_pattern(address.substr(1, slash - 1), name))
  {
    return std::nullopt;
  }
  return std::string{address.substr(slash + 1)};
}

void Control::handle(const OSCMessage& request, const Reply& reply)
{
  const auto path = command_path(request.address);
  if(!path)
  {
    return;
  }
  std::lock_guard<std::mutex> lock{mutex};
  const std::string address = address_of(*path);
  const std::size_t slash = path->find('/');
  const std::string command = path->substr(0, slash);
  const std::string item = slash == std::string::npos ? "" : path->substr(slash + 1);

  if(command == "config" || command == "settings")
  {
    if(request.arguments.empty())
    {
      if(command == "config")
        read_config(item, reply);
      else
        read_settings(item, reply);
    }
    else if(item.empty() || request.arguments.size() > 1)
    {
      reply_error(address, "expected one value at the address of one item", reply);
    }
    else if(command == "config")
    {
      write_config(item, request.arguments.front(), reply);
    }
    else
    {
      write_setting(item, request.arguments.front(), reply);
    }
    return;
  }
  if(command == "info")
  {
    info(item, reply);
    return;
  }
  if(!item.empty())
  {
    reply_error(address, "unknown command", reply);
    return;
  }

  if(command == "ping")
  {
    ping(reply);
  }
  else if(command == "scan")
  {
    scan(reply);
  }
  else if(command == "writeconfig")
  {
    if(settings.write_config_json())
      reply({address, {}});
    else
      reply_error(address, "could not save the configuration", reply);
  }
  else if(command == "writesettings")
  {
    if(settings.write_settings_json())
      reply({address, {}});
    else
      reply_error(address, "could not save the settings", reply);
  }
  else if(command == "factoryreset")
  {
    if(settings.factory_reset())
    {
      reply({address, {}});
      reboot();
    }
    else
    {
      reply_error(address, "could not erase the saved values", reply);
    }
  }
  else if(command == "reboot")
  {
    reply({address, {}});
    reboot();
  }
  else
  {
    reply_error(address, "unknown command", reply);
  }
}

void Control::reboot()
{
  createTask<&Device::reboot_with_delay>(&device, "reboot_with_delay", 1024);
}

void Control::ping(const Reply& reply)
{
  reply({address_of("ping"), {name}});
}

void Control::info(const std::string& item, const Reply& reply)
{
  const std::pair<const char*, OSCArgument> items[] = {
      {"name", name},
      {"id", static_cast<double>(config.id)},
      {"author", config.author},
      {"institution", config.institution},
      {"connected", wifi.StaIsConnected ? 1.0 : 0.0},
      {"currentSSID", wifi.get_currentSSID()},
      {"savedSSID", config.wifiSSID},
      {"staIP", wifi.get_currentSTA_IP()},
      {"staMAC", wifi.currentSTA_MAC},
      {"apIP", wifi.currentAP_IP},
      {"apMAC", wifi.currentAP_MAC},
  };
  double count = 0;
  for(const auto& [key, value] : items)
  {
    if(item.empty() || item == key)
    {
      reply({address_of("info/") + key, {value}});
      count++;
    }
  }
  if(item.empty())
  {
    reply({address_of("info"), {count}});
  }
  else if(count == 0)
  {
    reply_error(address_of("info/" + item), "unknown item", reply);
  }
}

void Control::scan(const Reply& reply)
{
  if(!wifi.ApStarted)
  {
    reply_error(address_of("scan"), "the WiFi is off", reply);
    return;
  }
  // the scan page of the web server uses the same results
  std::lock_guard<std::mutex> lock{wifi.scan_mutex};
  wifi.wifi_scan();
  double count = 0;
  for(const auto& network : wifi.scan_results)
  {
    if(network.ssid.empty())
    {
      continue;
    }
    reply({address_of("scan/network"),
           {network.ssid, static_cast<double>(network.rssi), static_cast<double>(network.channel)}});
    count++;
  }
  reply({address_of("scan"), {count}});
}

void Control::read_config(const std::string& key, const Reply& reply)
{
  const JSONDocument root{cJSON_Parse(settings.config_to_json().c_str()), cJSON_Delete};
  if(!key.empty())
  {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(root.get(), key.c_str());
    if(item == nullptr)
      reply_error(address_of("config/" + key), "unknown configuration key", reply);
    else
      reply({address_of("config/" + key), {argument_of(item)}});
    return;
  }
  double count = 0;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, root.get())
  {
    reply({address_of("config/") + item->string, {argument_of(item)}});
    count++;
  }
  reply({address_of("config"), {count}});
}

void Control::write_config(const std::string& key, const OSCArgument& value, const Reply& reply)
{
  const std::string address = address_of("config/" + key);
  const JSONDocument current{cJSON_Parse(settings.config_to_json().c_str()), cJSON_Delete};
  const cJSON* item = cJSON_GetObjectItemCaseSensitive(current.get(), key.c_str());
  if(item == nullptr)
  {
    reply_error(address, "unknown configuration key", reply);
    return;
  }
  std::string error = type_error(argument_of(item), value);
  if(error.empty())
  {
    error = limit_error(key, value);
  }
  if(!error.empty())
  {
    reply_error(address, error, reply);
    return;
  }

  const JSONDocument change{cJSON_CreateObject(), cJSON_Delete};
  if(const auto* text = std::get_if<std::string>(&value))
    cJSON_AddStringToObject(change.get(), key.c_str(), text->c_str());
  else
    cJSON_AddNumberToObject(change.get(), key.c_str(), std::get<double>(value));
  char* printed = cJSON_PrintUnformatted(change.get());
  const bool applied = printed != nullptr && settings.apply_config_json(printed);
  cJSON_free(printed);
  if(!applied)
  {
    reply_error(address, "could not apply the value", reply);
    return;
  }
  read_config(key, reply);
}

void Control::read_settings(const std::string& setting, const Reply& reply)
{
  if(!setting.empty())
  {
    const settingsVariables* variable = settings.find_variable(setting);
    if(variable == nullptr)
      reply_error(address_of("settings/" + setting), "unknown setting", reply);
    else
      reply({address_of("settings/" + setting), {argument_of(*variable)}});
    return;
  }
  for(const auto& variable : settings.variables)
  {
    reply({address_of("settings/" + variable.name), {argument_of(variable)}});
  }
  reply({address_of("settings"), {static_cast<double>(settings.variables.size())}});
}

void Control::write_setting(
    const std::string& setting, const OSCArgument& value, const Reply& reply)
{
  // As on the settings page, a setting must exist and keeps its type
  const settingsVariables* variable = settings.find_variable(setting);
  const std::string error
      = variable == nullptr ? "unknown setting" : type_error(argument_of(*variable), value);
  if(!error.empty())
  {
    reply_error(address_of("settings/" + setting), error, reply);
    return;
  }
  if(const auto* text = std::get_if<std::string>(&value))
    settings.setVarText(setting, *text);
  else
    settings.setVarNumber(setting, std::get<double>(value));
  read_settings(setting, reply);
}
}
