#pragma once

#include <esp_err.h>

#include <string>

namespace PuaraAPI
{
// Saves the configuration and the settings in NVS (the key-value storage of ESP-IDF),
// in the "puara" namespace. Each document is one JSON blob under one key, because NVS
// keys hold at most 15 characters and setting names can be longer.
class PuaraStorage
{
public:
  enum class Document
  {
    config,
    settings
  };

  // Initializes the default NVS partition, which the WiFi driver also uses. The Arduino
  // core already initializes it before setup(), and a second call returns ESP_OK.
  static esp_err_t init();

  // Returns an empty string when nothing is saved for this document
  std::string load(Document document);

  // Returns false when NVS could not save the document
  bool save(Document document, const std::string& contents);
  // Erases both documents. Returns false when NVS could not erase them.
  bool erase();
};
}
