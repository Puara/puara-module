#include "puara_logger.hpp"
#include "puara_settings.hpp"

#include "puara_config.hpp"
#include "puara_utils.hpp"

#include <cJSON.h>
#include <strings.h>

#include <cerrno>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>

namespace PuaraAPI
{
namespace
{
// The helpers below leave the target unchanged when the key is absent, and log a
// warning when the value has the wrong type (for example "device": 1). They return
// false only in the second case.
bool read_string_field(cJSON* root, const char* key, std::string& target)
{
  cJSON* item = cJSON_GetObjectItem(root, key);
  if(item == nullptr)
    return true;
  if(!cJSON_IsString(item) || item->valuestring == nullptr)
  {
    ESP_LOGW(PUARA_CONFIG_TAG,"json: \"%s\" must be a string, keeping the current value", key);
    return false;
  }
  target = item->valuestring;
  return true;
}

bool read_unsigned_field(cJSON* root, const char* key, unsigned int& target)
{
  cJSON* item = cJSON_GetObjectItem(root, key);
  if(item == nullptr)
    return true;
  if(!cJSON_IsNumber(item) || item->valuedouble < 0
     || item->valuedouble > std::numeric_limits<unsigned int>::max())
  {
    ESP_LOGW(PUARA_CONFIG_TAG,"json: \"%s\" must be a number between 0 and %u, keeping the current value", key, std::numeric_limits<unsigned int>::max());
    return false;
  }
  target = static_cast<unsigned int>(item->valuedouble);
  return true;
}

bool read_bool_field(cJSON* root, const char* key, bool& target)
{
  cJSON* item = cJSON_GetObjectItem(root, key);
  if(item == nullptr)
    return true;
  if(cJSON_IsBool(item))
  {
    target = cJSON_IsTrue(item);
  }
  else if(cJSON_IsNumber(item))
  {
    target = item->valueint != 0;
  }
  else
  {
    ESP_LOGW(PUARA_CONFIG_TAG,"json: \"%s\" must be a boolean or a number, keeping the current value", key);
    return false;
  }
  return true;
}

// Keys of the configuration. cJSON_GetObjectItem ignores case, so the comparison does too.
constexpr const char* config_keys[] = {"device",   "id",       "author",  "institution",
                                       "APpasswd", "wifiSSID", "wifiPSK", "persistentAP"};

bool is_config_key(const char* key)
{
  for(const char* config_key : config_keys)
  {
    if(strcasecmp(config_key, key) == 0)
      return true;
  }
  return false;
}

// cJSON_Print allocates the returned buffer, which must be released with cJSON_free.
std::string print_json(cJSON* root, bool indent)
{
  char* printed = indent ? cJSON_Print(root) : cJSON_PrintUnformatted(root);
  if(printed == nullptr)
    return {};
  std::string contents{printed};
  cJSON_free(printed);
  return contents;
}
}

//// CONFIG ////

const settingsVariables* JSONSettings::find_variable(const std::string& varName) const
{
  auto it = variables_fields.find(varName);
  if(it == variables_fields.end() || it->second < 0
     || static_cast<std::size_t>(it->second) >= variables.size())
  {
    return nullptr;
  }
  return &variables[it->second];
}

double JSONSettings::getVarNumber(const std::string& varName)
{
  const settingsVariables* var = find_variable(varName);
  if(var == nullptr)
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"getVarNumber: setting \"%s\" not found, returning 0", varName.c_str());
    return 0;
  }
  if(var->type != "number")
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"getVarNumber: setting \"%s\" holds text, returning 0", varName.c_str());
    return 0;
  }
  return var->numberValue;
}

std::string JSONSettings::getVarText(const std::string& varName)
{
  const settingsVariables* var = find_variable(varName);
  if(var == nullptr)
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"getVarText: setting \"%s\" not found, returning an empty string", varName.c_str());
    return {};
  }
  if(var->type != "text")
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"getVarText: setting \"%s\" holds a number, returning an empty string", varName.c_str());
    return {};
  }
  return var->textValue;
}

settingsVariables& JSONSettings::find_or_create_variable(const std::string& varName)
{
  auto it = variables_fields.find(varName);
  if(it != variables_fields.end())
  {
    return variables.at(it->second);
  }
  variables_fields.insert({varName, static_cast<int>(variables.size())});
  variables.push_back(settingsVariables{varName, "number", "", 0});
  return variables.back();
}

void JSONSettings::setVarNumber(const std::string& varName, double value)
{
  if(varName.empty())
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"setVarNumber: the setting name cannot be empty");
    return;
  }
  settingsVariables& var = find_or_create_variable(varName);
  var.type = "number";
  var.textValue.clear();
  var.numberValue = value;
}

void JSONSettings::setVarText(const std::string& varName, const std::string& value)
{
  if(varName.empty())
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"setVarText: the setting name cannot be empty");
    return;
  }
  settingsVariables& var = find_or_create_variable(varName);
  var.type = "text";
  var.textValue = value;
  var.numberValue = 0;
}

bool JSONSettings::removeVar(const std::string& varName)
{
  auto it = variables_fields.find(varName);
  if(it == variables_fields.end())
  {
    ESP_LOGW(PUARA_CONFIG_TAG,"removeVar: setting \"%s\" not found", varName.c_str());
    return false;
  }
  const int index = it->second;
  variables_fields.erase(it);
  variables.erase(variables.begin() + index);
  // the settings after the removed one move down by one position
  for(auto& field : variables_fields)
  {
    if(field.second > index)
    {
      field.second--;
    }
  }
  return true;
}

void JSONSettings::read_config_json()
{
  if(load_config())
    print_config();
  else
    ESP_LOGE(PUARA_CONFIG_TAG,"json: could not apply the configuration");
}

JSONReadResult JSONSettings::read_config_json_internal(std::string& contents)
{
  JSONReadResult result;
  if(apply_config_json(contents, result))
    print_config();
  return result;
}

bool JSONSettings::apply_config_json(const std::string& contents, JSONReadResult& result)
{
  ESP_LOGI(PUARA_CONFIG_TAG,"json: Getting data");
  cJSON* root = cJSON_Parse(contents.c_str());
  if(root == nullptr)
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: could not parse the configuration, keeping the current values");
    result.ok = false;
    result.error = "invalid JSON";
    return false;
  }
  if(!cJSON_IsObject(root))
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: the configuration must be a JSON object, keeping the current values");
    cJSON_Delete(root);
    result.ok = false;
    result.error = "expected a JSON object";
    return false;
  }

  // Keys that do not belong to the configuration, such as the OSC keys that moved to
  // the settings, are reported instead of being dropped silently.
  int applied = 0;
  cJSON* item = nullptr;
  cJSON_ArrayForEach(item, root)
  {
    if(item->string == nullptr)
      continue;
    if(is_config_key(item->string))
    {
      applied++;
    }
    else
    {
      ESP_LOGW(PUARA_CONFIG_TAG,"json: \"%s\" is not a configuration key, ignoring it", item->string);
      result.ignored.push_back(item->string);
    }
  }

  const std::pair<const char*, bool> reads[] = {
      {"device", read_string_field(root, "device", config.device)},
      {"id", read_unsigned_field(root, "id", config.id)},
      {"author", read_string_field(root, "author", config.author)},
      {"institution", read_string_field(root, "institution", config.institution)},
      {"APpasswd", read_string_field(root, "APpasswd", config.APpasswd)},
      {"wifiSSID", read_string_field(root, "wifiSSID", config.wifiSSID)},
      {"wifiPSK", read_string_field(root, "wifiPSK", config.wifiPSK)},
      {"persistentAP", read_bool_field(root, "persistentAP", config.persistentAP)},
  };
  for(const auto& [key, valid] : reads)
  {
    if(!valid)
    {
      applied--;
      result.ignored.push_back(key);
    }
  }
  if(applied <= 0 && !result.ignored.empty())
  {
    result.ok = false;
    result.error = "no valid configuration key";
  }

  cJSON_Delete(root);

  std::stringstream tempBuf;
  tempBuf << config.device << "_" << std::setfill('0') << std::setw(3) << config.id;
  config.dmiName = tempBuf.str();
  return true;
}

bool JSONSettings::load_config()
{
  JSONReadResult result;
  bool loaded = false;
  loaded = apply_config_json(std::string{builtin_config_json}, result);
  if(!default_config_json.empty())
    loaded = apply_config_json(default_config_json, result) || loaded;
  const std::string saved = storage.load(PuaraStorage::Document::config);
  if(!saved.empty())
    loaded = apply_config_json(saved, result) || loaded;
  return loaded;
}

void JSONSettings::print_config() const
{
  std::cout << "device: " << config.device << "\n"
            << "id: " << config.id << "\n"
            << "author: " << config.author << "\n"
            << "institution: " << config.institution << "\n"
            << "APpasswd: " << config.APpasswd << "\n"
            << "wifiSSID: " << config.wifiSSID << "\n"
            << "wifiPSK: " << config.wifiPSK << "\n"
            << "persistentAP: " << config.persistentAP << "\n"
            << std::endl;
  std::cout << "Device unique name defined: " << config.dmiName.c_str() << std::endl;
}

std::string JSONSettings::saved_config_json()
{
  DeviceConfiguration saved_config{};
  JSONSettings saved{saved_config, storage, default_config_json, default_settings_json};
  if(!saved.load_config())
    return {};
  return saved.config_to_json(true);
}

void JSONSettings::read_settings_json()
{
  if(load_settings())
    print_settings();
  else
    ESP_LOGI(PUARA_CONFIG_TAG,"json: no settings (the sketch sets no default and NVS has none)");
}

JSONReadResult JSONSettings::read_settings_json_internal(std::string& contents, bool merge)
{
  JSONReadResult result;
  if(apply_settings_json(contents, merge, result))
    print_settings();
  return result;
}

bool JSONSettings::apply_settings_json(const std::string& contents, bool merge, JSONReadResult& result)
{
  // Now parse the JSON
  ESP_LOGI(PUARA_CONFIG_TAG,"json: Getting data");
  cJSON* root = cJSON_Parse(contents.c_str());
  if(root == nullptr)
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: could not parse the settings, keeping the current values");
    result.ok = false;
    result.error = "invalid JSON";
    return false;
  }

  ESP_LOGI(PUARA_CONFIG_TAG,"json: Parse settings information");
  cJSON* settings = cJSON_GetObjectItemCaseSensitive(root, "settings");
  if(!cJSON_IsArray(settings))
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: \"settings\" must be an array, keeping the current values");
    cJSON_Delete(root);
    result.ok = false;
    result.error = "expected a \"settings\" array";
    return false;
  }

  if(!merge)
  {
    // variables_fields stores indices into variables, so both are cleared together.
    // A stale index would point past the end of the vector.
    variables.clear();
    variables_fields.clear();
  }
  ESP_LOGI(PUARA_CONFIG_TAG,"json: Extract info");
  cJSON* setting = nullptr;
  int entry_index = -1;
  cJSON_ArrayForEach(setting, settings)
  {
    entry_index++;
    cJSON* name = cJSON_GetObjectItemCaseSensitive(setting, "name");
    cJSON* value = cJSON_GetObjectItemCaseSensitive(setting, "value");
    if(!cJSON_IsString(name) || name->valuestring == nullptr)
    {
      ESP_LOGW(PUARA_CONFIG_TAG,"json: skipping a setting without a string \"name\"");
      // entries without a name are reported by their position in the array
      result.ignored.push_back("#" + std::to_string(entry_index));
      continue;
    }

    settingsVariables temp;
    temp.name = name->valuestring;
    if(cJSON_IsNumber(value))
    {
      temp.type = "number";
      temp.numberValue = value->valuedouble;
    }
    else if(cJSON_IsString(value) && value->valuestring != nullptr)
    {
      temp.type = "text";
      temp.textValue = value->valuestring;
      temp.numberValue = 0;
    }
    else
    {
      ESP_LOGW(PUARA_CONFIG_TAG,"json: skipping setting \"%s\" (the value must be a number or a string)", temp.name.c_str());
      result.ignored.push_back(temp.name);
      continue;
    }

    if(variables_fields.find(temp.name) == variables_fields.end())
    {
      variables_fields.insert({temp.name, variables.size()});
      variables.push_back(temp);
    }
    else
    {
      int variable_index = variables_fields.at(temp.name);
      variables.at(variable_index) = temp;
    }
  }

  cJSON_Delete(root);
  return true;
}

bool JSONSettings::load_settings()
{
  JSONReadResult result;
  bool loaded = false;
  if(!default_settings_json.empty())
    loaded = apply_settings_json(default_settings_json, false, result);
  // The saved settings replace the defaults with the same name and keep the others,
  // so a setting added to the defaults of the sketch appears after a firmware update.
  const std::string saved = storage.load(PuaraStorage::Document::settings);
  if(!saved.empty())
    loaded = apply_settings_json(saved, loaded, result) || loaded;
  return loaded;
}

void JSONSettings::print_settings() const
{
  std::cout << "\nModule-specific settings:\n\n";
  for(const auto& it : variables)
  {
    std::cout << it.name << ": ";
    if(it.type == "text")
    {
      std::cout << it.textValue << "\n";
    }
    else if(it.type == "number")
    {
      std::cout << it.numberValue << "\n";
    }
  }
  std::cout << std::endl;
}

std::string JSONSettings::saved_settings_json()
{
  DeviceConfiguration unused{};
  JSONSettings saved{unused, storage, default_config_json, default_settings_json};
  if(!saved.load_settings())
    return {};
  return saved.settings_to_json(true);
}

std::string JSONSettings::config_to_json(bool indent) const
{
  cJSON* root = cJSON_CreateObject();
  cJSON_AddItemToObject(root, "device", cJSON_CreateString(config.device.c_str()));
  cJSON_AddItemToObject(root, "id", cJSON_CreateNumber(config.id));
  cJSON_AddItemToObject(root, "author", cJSON_CreateString(config.author.c_str()));
  cJSON_AddItemToObject(root, "institution", cJSON_CreateString(config.institution.c_str()));
  cJSON_AddItemToObject(root, "APpasswd", cJSON_CreateString(config.APpasswd.c_str()));
  cJSON_AddItemToObject(root, "wifiSSID", cJSON_CreateString(config.wifiSSID.c_str()));
  cJSON_AddItemToObject(root, "wifiPSK", cJSON_CreateString(config.wifiPSK.c_str()));
  cJSON_AddItemToObject(root, "persistentAP", cJSON_CreateNumber(config.persistentAP));
  std::string contents = print_json(root, indent);
  cJSON_Delete(root);
  return contents;
}

std::string JSONSettings::settings_to_json(bool indent) const
{
  cJSON* root = cJSON_CreateObject();
  cJSON* settings = cJSON_CreateArray();
  cJSON_AddItemToObject(root, "settings", settings);
  for(const auto& it : variables)
  {
    cJSON* setting = cJSON_CreateObject();
    cJSON_AddItemToArray(settings, setting);
    cJSON_AddItemToObject(setting, "name", cJSON_CreateString(it.name.c_str()));
    if(it.type == "text")
      cJSON_AddItemToObject(setting, "value", cJSON_CreateString(it.textValue.c_str()));
    else
      cJSON_AddItemToObject(setting, "value", cJSON_CreateNumber(it.numberValue));
  }
  std::string contents = print_json(root, indent);
  cJSON_Delete(root);
  return contents;
}

bool JSONSettings::write_config_json()
{
  std::cout << "\njson: Data stored:\n"
            << "\ndevice: " << config.device << "\n"
            << "id: " << config.id << "\n"
            << "author: " << config.author << "\n"
            << "institution: " << config.institution << "\n"
            << "APpasswd: " << config.APpasswd << "\n"
            << "wifiSSID: " << config.wifiSSID << "\n"
            << "wifiPSK: " << config.wifiPSK << "\n"
            << "persistentAP: " << config.persistentAP << "\n"
            << std::endl;

  ESP_LOGI(PUARA_CONFIG_TAG,"write_config_json: Serializing json");
  const std::string contents = config_to_json();
  if(contents.empty())
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"write_config_json: could not serialize the configuration");
    return false;
  }
  return storage.save(PuaraStorage::Document::config, contents);
}

bool JSONSettings::factory_reset()
{
  if(!storage.erase())
    return false;
  config = DeviceConfiguration{};
  variables.clear();
  variables_fields.clear();
  load_config();
  load_settings();
  if(this->on_settings_changed)
    this->on_settings_changed();
  return true;
}

bool JSONSettings::write_settings_json()
{
  ESP_LOGI(PUARA_CONFIG_TAG,"write_settings_json: Serializing json");
  const std::string contents = settings_to_json();
  if(contents.empty())
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"write_settings_json: could not serialize the settings");
    return false;
  }

  if(!storage.save(PuaraStorage::Document::settings, contents))
  {
    return false;
  }

  if(this->on_settings_changed)
    this->on_settings_changed();
  return true;
}

void JSONSettings::set_settings_changed_handler(std::function<void()> func)
{
  this->on_settings_changed = std::move(func);
}

void JSONSettings::update_variable_from_string(const std::string& field, const std::string& str_token)
{
  auto it = variables_fields.find(field);
  if(it == variables_fields.end())
  {
    ESP_LOGW(PUARA_CONFIG_TAG,"Field not found in settings: %s", field.c_str());
    return;
  }

  const int field_index = it->second;
  if(field_index < 0 || field_index >= variables.size())
  {
    ESP_LOGW(PUARA_CONFIG_TAG,"Field %d not in range %d", field_index, variables.size());
    return;
  }

  auto& var = variables[field_index];
  if(var.type == "text")
  {
    var.textValue = urlDecode(str_token);
  }
  else if(var.type == "number")
  {
    // A cleared number field arrives empty. Text with anything after the number, or a number
    // out of range, keeps the stored value.
    const std::string text = urlDecode(str_token);
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text.c_str(), &end);
    if(text.empty() || end != text.c_str() + text.size() || errno == ERANGE)
    {
      ESP_LOGW(PUARA_CONFIG_TAG,"Setting %s: \"%s\" is not a number, keeping %g", field.c_str(), text.c_str(), var.numberValue);
      return;
    }
    var.numberValue = value;
  }
}
}
