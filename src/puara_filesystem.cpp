#include "puara_logger.hpp"
#include "puara_filesystem.hpp"

#include "puara_config.hpp"
#include "puara_utils.hpp"

#include <cJSON.h>
#include <strings.h>

#include <cerrno>
#include <cstdlib>
#include <fstream>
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

// Keys of config.json. cJSON_GetObjectItem ignores case, so the comparison does too.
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
std::string print_json(cJSON* root)
{
  char* printed = cJSON_Print(root);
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
{ // Deserialize

  std::string contents = fs.read_file("/config.json");
  read_config_json_internal(contents);
}

JSONReadResult JSONSettings::read_config_json_internal(std::string& contents)
{
  JSONReadResult result;
  ESP_LOGI(PUARA_CONFIG_TAG,"json: Getting data");
  cJSON* root = cJSON_Parse(contents.c_str());
  if(root == nullptr)
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: could not parse the configuration, keeping the current values");
    result.ok = false;
    result.error = "invalid JSON";
    return result;
  }
  if(!cJSON_IsObject(root))
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: the configuration must be a JSON object, keeping the current values");
    cJSON_Delete(root);
    result.ok = false;
    result.error = "expected a JSON object";
    return result;
  }

  // Keys that do not belong to config.json, such as the OSC keys that moved to
  // settings.json, are reported instead of being dropped silently.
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

  std::cout << "device: " << config.device << "\n"
            << "id: " << config.id << "\n"
            << "author: " << config.author << "\n"
            << "institution: " << config.institution << "\n"
            << "APpasswd: " << config.APpasswd << "\n"
            << "wifiSSID: " << config.wifiSSID << "\n"
            << "wifiPSK: " << config.wifiPSK << "\n"
            << "persistentAP: " << config.persistentAP << "\n"
            << std::endl;

  cJSON_Delete(root);

  std::stringstream tempBuf;
  tempBuf << config.device << "_" << std::setfill('0') << std::setw(3) << config.id;
  config.dmiName = tempBuf.str();
  std::cout << "Device unique name defined: " << config.dmiName.c_str() << std::endl;
  return result;
}

void JSONSettings::read_settings_json()
{
  std::string contents = fs.read_file("/settings.json");
  read_settings_json_internal(contents);
}

JSONReadResult JSONSettings::read_settings_json_internal(std::string& contents, bool merge)
{
  JSONReadResult result;
  // Now parse the JSON
  ESP_LOGI(PUARA_CONFIG_TAG,"json: Getting data");
  cJSON* root = cJSON_Parse(contents.c_str());
  if(root == nullptr)
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: could not parse the settings, keeping the current values");
    result.ok = false;
    result.error = "invalid JSON";
    return result;
  }

  ESP_LOGI(PUARA_CONFIG_TAG,"json: Parse settings information");
  cJSON* settings = cJSON_GetObjectItemCaseSensitive(root, "settings");
  if(!cJSON_IsArray(settings))
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"json: \"settings\" must be an array, keeping the current values");
    cJSON_Delete(root);
    result.ok = false;
    result.error = "expected a \"settings\" array";
    return result;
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

  // Print acquired data
  std::cout << "\nModule-specific settings:\n\n";
  for(auto it : variables)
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

  cJSON_Delete(root);
  return result;
}

bool JSONSettings::write_config_json()
{

  cJSON* device_json = NULL;
  cJSON* id_json = NULL;
  cJSON* author_json = NULL;
  cJSON* institution_json = NULL;
  cJSON* APpasswd_json = NULL;
  cJSON* wifiSSID_json = NULL;
  cJSON* wifiPSK_json = NULL;
  cJSON* persistentAP_json = NULL;

  cJSON* root = cJSON_CreateObject();

  device_json = cJSON_CreateString(config.device.c_str());
  cJSON_AddItemToObject(root, "device", device_json);

  id_json = cJSON_CreateNumber(config.id);
  cJSON_AddItemToObject(root, "id", id_json);

  author_json = cJSON_CreateString(config.author.c_str());
  cJSON_AddItemToObject(root, "author", author_json);

  institution_json = cJSON_CreateString(config.institution.c_str());
  cJSON_AddItemToObject(root, "institution", institution_json);

  APpasswd_json = cJSON_CreateString(config.APpasswd.c_str());
  cJSON_AddItemToObject(root, "APpasswd", APpasswd_json);

  wifiSSID_json = cJSON_CreateString(config.wifiSSID.c_str());
  cJSON_AddItemToObject(root, "wifiSSID", wifiSSID_json);

  wifiPSK_json = cJSON_CreateString(config.wifiPSK.c_str());
  cJSON_AddItemToObject(root, "wifiPSK", wifiPSK_json);

  persistentAP_json = cJSON_CreateNumber(config.persistentAP);
  cJSON_AddItemToObject(root, "persistentAP", persistentAP_json);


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

  // Save to config.json
  ESP_LOGI(PUARA_CONFIG_TAG,"write_config_json: Serializing json");
  std::string contents = print_json(root);
  ESP_LOGI(PUARA_CONFIG_TAG,"write_config_json: Delete json entity");
  cJSON_Delete(root);
  if(contents.empty())
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"write_config_json: could not serialize the configuration");
    return false;
  }

  return fs.write_file("/config.json", contents);

}

bool JSONSettings::write_settings_json()
{
  cJSON* root = cJSON_CreateObject();
  cJSON* settings = cJSON_CreateArray();
  cJSON* setting = NULL;
  cJSON* data = NULL;
  cJSON_AddItemToObject(root, "settings", settings);

  for(auto it : variables)
  {
    setting = cJSON_CreateObject();
    cJSON_AddItemToArray(settings, setting);
    data = cJSON_CreateString(it.name.c_str());
    cJSON_AddItemToObject(setting, "name", data);
    if(it.type == "text")
    {
      data = cJSON_CreateString(it.textValue.c_str());
    }
    else if(it.type == "number")
    {
      data = cJSON_CreateNumber(it.numberValue);
    }
    cJSON_AddItemToObject(setting, "value", data);
  }

  // Save to settings.json
  ESP_LOGI(PUARA_CONFIG_TAG,"write_settings_json: Serializing json");
  std::string contents = print_json(root);
  ESP_LOGI(PUARA_CONFIG_TAG,"write_settings_json: Delete json entity");
  cJSON_Delete(root);
  if(contents.empty())
  {
    ESP_LOGE(PUARA_CONFIG_TAG,"write_settings_json: could not serialize the settings");
    return false;
  }

  ESP_LOGI(PUARA_CONFIG_TAG,"Filesystem: Saving file");
  if(!fs.write_file("/settings.json", contents))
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
