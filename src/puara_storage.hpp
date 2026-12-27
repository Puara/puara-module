#pragma once

#include <esp_err.h>

#include <string>

namespace PuaraAPI
{
// Saves the configuration and the settings in NVS (the key-value storage of ESP-IDF),
// in the "puara" namespace. Each document is one JSON blob under one key, because NVS
// keys hold at most 15 characters and setting names can be longer.
//
// The partition tables of our templates have an NVS partition labelled "puara" for these
// documents. Other tables (for example the schemes of the Arduino IDE) have only the
// default "nvs" partition, which the WiFi driver also uses, and the documents go there.
class PuaraStorage
{
public:
  enum class Document
  {
    config,
    settings
  };

  // Initializes the default NVS partition, which the WiFi driver uses, and the "puara"
  // partition when the partition table has one. The Arduino core already initializes the
  // default partition before setup(), and a second call returns ESP_OK. The functions below
  // call it when the sketch uses them before Puara::start().
  static esp_err_t init();
  // The label of the partition that holds the documents, known after init()
  static const char* partition();

  // Returns an empty string when nothing is saved for this document
  std::string load(Document document);

  // Returns false when NVS could not save the document
  bool save(Document document, const std::string& contents);
  // Erases both documents. Returns false when NVS could not erase them.
  bool erase();
};
}
