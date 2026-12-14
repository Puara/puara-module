#include "puara_littlefs.hpp"
#include "puara_config.hpp"
#include "puara_logger.hpp"

#if !defined(PUARA_SPIFFS)

namespace PuaraAPI
{
void PuaraFileSystem::mount()
{
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"LittleFS: mounting FS");
  if(!LittleFS.begin(true))
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"LittleFS: mount failed");
    return;
  }
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"LittleFS: mount successful");
}

void PuaraFileSystem::unmount()
{
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"LittleFS: unmounting FS");
  LittleFS.end();
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"LittleFS: unmounted");
}

std::string PuaraFileSystem::read_file(std::string_view path)
{
  mount();
  // path_s must outlive every use of path_c
  const std::string path_s{path};
  const char* path_c = path_s.c_str();
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"LittleFS: reading file: %s", path_c);
  if(!LittleFS.exists(path_c))
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"LittleFS: file not found: %s", path_c);
    unmount();
    return "";
  }

  File file = LittleFS.open(path_c, "r"); //open file
  std::string contents;

  if(!file)
  {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"LittleFS: failed to open file: %s", path_c);
    unmount();
    return "";
  }

  while(file.available())
  {
    contents += (char)file.read();
  }

  file.close();
  unmount();
  return contents;
}

bool PuaraFileSystem::write_file(const std::string& path, const std::string& contents) {
  mount();
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"littleFS: Writing file %s", path.c_str());

  File file = LittleFS.open(path.c_str(), FILE_WRITE);
  if (!file) {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"LittleFS: failed to open file: %s", path.c_str());
    unmount();
    return false;
  }
  const bool written = file.print(contents.c_str()) == contents.size();
  if (written) {
    ESP_LOGI(PUARA_FILESYSTEM_TAG,"LittleFS: wrote %s", path.c_str());
  } else {
    ESP_LOGE(PUARA_FILESYSTEM_TAG,"LittleFS: failed to write %s", path.c_str());
  }
  ESP_LOGI(PUARA_FILESYSTEM_TAG,"closing");
  file.close();
  unmount();
  return written;
}
}
#endif
