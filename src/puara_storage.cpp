#include "puara_storage.hpp"

#include "puara_logger.hpp"

#include <nvs.h>
#include <nvs_flash.h>

namespace PuaraAPI
{
namespace
{
constexpr const char* storage_namespace = "puara";
constexpr const char* puara_partition = "puara";
const char* storage_partition = NVS_DEFAULT_PART_NAME;
bool initialized = false;

// The sketch can read or save its settings before start()
void init_once()
{
  if(!initialized)
    PuaraStorage::init();
}

// start() and start_wifi() both call init(), and the partition is reported once
void use_partition(const char* label)
{
  static const char* reported = nullptr;
  storage_partition = label;
  if(reported != label)
  {
    ESP_LOGI(PUARA_CONFIG_TAG, "NVS: saving in the \"%s\" partition", label);
    reported = label;
  }
}

const char* key_of(PuaraStorage::Document document)
{
  return document == PuaraStorage::Document::config ? "config" : "settings";
}
}

esp_err_t PuaraStorage::init()
{
  initialized = true;
  esp_err_t ret = nvs_flash_init();
  if(ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
  {
    // The partition is full or has an older layout. Erasing it also removes the values
    // saved there, and the device falls back to its defaults.
    ESP_LOGW(PUARA_CONFIG_TAG, "NVS: %s, erasing the \"%s\" partition and the saved values",
             esp_err_to_name(ret), NVS_DEFAULT_PART_NAME);
    ret = nvs_flash_erase();
    if(ret == ESP_OK)
      ret = nvs_flash_init();
  }
  if(ret != ESP_OK)
  {
    ESP_LOGE(PUARA_CONFIG_TAG, "NVS: could not initialize the \"%s\" partition: %s",
             NVS_DEFAULT_PART_NAME, esp_err_to_name(ret));
  }

  esp_err_t puara_ret = nvs_flash_init_partition(puara_partition);
  if(puara_ret == ESP_ERR_NVS_NO_FREE_PAGES || puara_ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
  {
    ESP_LOGW(PUARA_CONFIG_TAG, "NVS: %s, erasing the \"%s\" partition and the saved values",
             esp_err_to_name(puara_ret), puara_partition);
    puara_ret = nvs_flash_erase_partition(puara_partition);
    if(puara_ret == ESP_OK)
      puara_ret = nvs_flash_init_partition(puara_partition);
  }
  if(puara_ret == ESP_OK)
  {
    use_partition(puara_partition);
    return ESP_OK;
  }
  if(puara_ret != ESP_ERR_NOT_FOUND)
  {
    ESP_LOGE(PUARA_CONFIG_TAG, "NVS: could not initialize the \"%s\" partition: %s",
             puara_partition, esp_err_to_name(puara_ret));
  }
  use_partition(NVS_DEFAULT_PART_NAME);
  return ret;
}

const char* PuaraStorage::partition()
{
  return storage_partition;
}

std::string PuaraStorage::load(Document document)
{
  init_once();
  const char* key = key_of(document);
  nvs_handle_t handle;
  esp_err_t ret = nvs_open_from_partition(storage_partition, storage_namespace, NVS_READONLY, &handle);
  if(ret == ESP_ERR_NVS_NOT_FOUND)
  {
    // the namespace exists only after the first save
    return {};
  }
  if(ret != ESP_OK)
  {
    ESP_LOGE(PUARA_CONFIG_TAG, "NVS: could not open \"%s\": %s", storage_namespace, esp_err_to_name(ret));
    return {};
  }

  std::string contents;
  size_t size = 0;
  ret = nvs_get_blob(handle, key, nullptr, &size);
  if(ret == ESP_OK && size > 0)
  {
    contents.resize(size);
    ret = nvs_get_blob(handle, key, contents.data(), &size);
    contents.resize(ret == ESP_OK ? size : 0);
  }
  nvs_close(handle);

  if(ret != ESP_OK && ret != ESP_ERR_NVS_NOT_FOUND)
  {
    ESP_LOGE(PUARA_CONFIG_TAG, "NVS: could not read \"%s\": %s", key, esp_err_to_name(ret));
  }
  return contents;
}

bool PuaraStorage::save(Document document, const std::string& contents)
{
  init_once();
  const char* key = key_of(document);
  nvs_handle_t handle;
  esp_err_t ret = nvs_open_from_partition(storage_partition, storage_namespace, NVS_READWRITE, &handle);
  if(ret == ESP_OK)
  {
    ret = nvs_set_blob(handle, key, contents.data(), contents.size());
    if(ret == ESP_OK)
      ret = nvs_commit(handle);
    nvs_close(handle);
  }
  if(ret != ESP_OK)
  {
    ESP_LOGE(PUARA_CONFIG_TAG, "NVS: could not save \"%s\": %s", key, esp_err_to_name(ret));
    return false;
  }
  ESP_LOGI(PUARA_CONFIG_TAG, "NVS: saved \"%s\" (%u bytes)", key, static_cast<unsigned>(contents.size()));
  return true;
}

bool PuaraStorage::erase()
{
  init_once();
  nvs_handle_t handle;
  esp_err_t ret = nvs_open_from_partition(storage_partition, storage_namespace, NVS_READWRITE, &handle);
  if(ret == ESP_OK)
  {
    ret = nvs_erase_all(handle);
    if(ret == ESP_OK)
      ret = nvs_commit(handle);
    nvs_close(handle);
  }
  if(ret != ESP_OK)
  {
    ESP_LOGE(PUARA_CONFIG_TAG, "NVS: could not erase \"%s\": %s", storage_namespace, esp_err_to_name(ret));
    return false;
  }
  ESP_LOGI(PUARA_CONFIG_TAG, "NVS: erased the saved configuration and settings");
  return true;
}
}
