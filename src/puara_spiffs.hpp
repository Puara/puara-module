#pragma once
#include <esp_spiffs.h>

#include <fstream>
#include <string>

namespace PuaraAPI
{
class PuaraFileSystem
{
public:
  void mount();
  void unmount();
  std::string read_file(std::string_view path);
  // Returns false when the file could not be written
  bool write_file(const std::string& path, const std::string& content);

private:
  esp_vfs_spiffs_conf_t spiffs_config;
  std::string spiffs_base_path = "/spiffs";
};
}