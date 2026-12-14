#pragma once

#include <LittleFS.h>
#include <fstream>

namespace PuaraAPI
{
class PuaraFileSystem {
 public:
  void mount();
  void unmount();
  std::string read_file(std::string_view path);
  // Returns false when the file could not be written
  bool write_file(const std::string& path, const std::string& content);
};
}