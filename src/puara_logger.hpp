#pragma once
#define LOG_LOCAL_LEVEL ESP_LOG_VERBOSE
#include "esp_log.h"

namespace PuaraAPI
{
// Top-level tag, used by puara.cpp
inline constexpr const char* PUARA_TAG = "puara-module";

// One tag per module, so that the log level of each module can be set on its own
// (for example esp_log_level_set("puara-wifi", ESP_LOG_DEBUG)).
inline constexpr const char* PUARA_BLUETOOTH_TAG = "puara-bluetooth";
inline constexpr const char* PUARA_CONFIG_TAG = "puara-config";         // configuration, settings and NVS
inline constexpr const char* PUARA_ESPNOW_TAG = "puara-espnow";
inline constexpr const char* PUARA_MDNS_TAG = "puara-mdns";
inline constexpr const char* PUARA_SERIAL_TAG = "puara-serial";
inline constexpr const char* PUARA_UPDATE_TAG = "puara-update";         // updates over the network
inline constexpr const char* PUARA_WEB_TAG = "puara-web";
inline constexpr const char* PUARA_WIFI_TAG = "puara-wifi";

// Puara::start() sets the log level of every tag in this list
inline constexpr const char* PUARA_LOG_TAGS[] = {
    PUARA_TAG,        PUARA_CONFIG_TAG, PUARA_MDNS_TAG, PUARA_SERIAL_TAG,
    PUARA_WEB_TAG,    PUARA_WIFI_TAG,   PUARA_ESPNOW_TAG, PUARA_BLUETOOTH_TAG,
    PUARA_UPDATE_TAG};
}
