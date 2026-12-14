
#if defined(PUARA_SPIFFS)

#include "puara_spiffs.hpp"
#include "puara_config.hpp"
#include "puara_logger.hpp"

#include <cstdint>
#include <fstream>

namespace PuaraAPI
{
static constexpr uint8_t spiffs_max_files = 10;
static constexpr bool spiffs_format_if_mount_failed = false;

void PuaraFileSystem::mount()
{
  if(!esp_spiffs_mounted(spiffs_config.partition_label))
  {
    ESP_LOGI(PUARA_FILESYSTEM_TAG,"spiffs: Initializing SPIFFS");

    spiffs_config.base_path = this->spiffs_base_path.c_str();
    spiffs_config.max_files = PuaraAPI::spiffs_max_files;
    spiffs_config.partition_label = NULL;
    spiffs_config.format_if_mount_failed = PuaraAPI::spiffs_format_if_mount_failed;

    // Use settings defined above to initialize and mount SPIFFS filesystem.
    // Note: esp_vfs_spiffs_register is an all-in-one convenience function.
    esp_err_t ret = esp_vfs_spiffs_register(&spiffs_config);

    if(ret != ESP_OK)
    {
      if(ret == ESP_FAIL)
      {
        ESP_LOGE(PUARA_FILESYSTEM_TAG,"spiffs: Failed to mount or format filesystem");
      }
      else if(ret == ESP_ERR_NOT_FOUND)
      {
        ESP_LOGE(PUARA_FILESYSTEM_TAG,"spiffs: Failed to find SPIFFS partition");
      }
      else
      {
        ESP_LOGE(PUARA_FILESYSTEM_TAG,"spiffs: Failed to initialize SPIFFS. Error code: %d", ret);
      }
      return;
    }

    size_t total = 0, used = 0;
    ret = esp_spiffs_info(spiffs_config.partition_label, &total, &used);
    if(ret != ESP_OK)
    {
      ESP_LOGE(PUARA_FILESYSTEM_TAG,"spiffs: Failed to get SPIFFS partition information. Error code: %d", ret);
    }
    else
    {

      ESP_LOGD(PUARA_FILESYSTEM_TAG,"spiffs: Partition size: total: %d", total);
      ESP_LOGD(PUARA_FILESYSTEM_TAG,"used: %d", used);
    }
  }
  else
  {
    ESP_LOGW(PUARA_FILESYSTEM_TAG,"spiffs: SPIFFS already initialized");
  }
}

void PuaraFileSystem::unmount()
{
  // All done, unmount partition and disable SPIFFS
  if(esp_spiffs_mounted(spiffs_config.partition_label))
  {
    esp_vfs_spiffs_unregister(spiffs_config.partition_label);
    ESP_LOGI(PUARA_FILESYSTEM_TAG,"spiffs: SPIFFS unmounted");
  }
  else
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"spiffs: SPIFFS not found");
  }
}

std::string PuaraFileSystem::read_file(std::string_view path)
{
  mount();
  std::string full_path = spiffs_base_path;
  full_path.append(path);
  std::ifstream in(full_path);
  if(!in)
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"spiffs: Failed to open %s", full_path.c_str());
    unmount();
    return "";
  }
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"spiffs: Reading %s", full_path.c_str());
  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  unmount();
  return content;
}

// TODO: the body is the body of read_file.
bool PuaraFileSystem::write_file(const std::string& path, const std::string& contents)
{
  mount();
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"SPIFFS: Opening %s", path.c_str());
  FILE* f = fopen((spiffs_base_path + path).c_str(), "w");
  if(!f)
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"SPIFFS: Failed to open %s", path.c_str());
    unmount();
    return false;
  }

  const bool written = fputs(contents.c_str(), f) >= 0;
  const bool closed = fclose(f) == 0;
  if(written && closed)
  {
    ESP_LOGI(PUARA_FILESYSTEM_TAG,"SPIFFS: wrote %s", path.c_str());
  }
  else
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"SPIFFS: failed to write %s", path.c_str());
  }
  unmount();
  return written && closed;
}
}
#endif
