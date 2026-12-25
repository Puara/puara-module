#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>

#include <esp_wifi.h>

#include <mutex>
#include <string>
#include <vector>

namespace PuaraAPI
{
struct DeviceConfiguration;

struct WiFiNetwork
{
  std::string ssid;
  int rssi;
  int channel;
};
struct FTM;

struct WiFi
{
  DeviceConfiguration& config;
  FTM* ftm = nullptr;

  // Public API
  void start_wifi();
  void wifi_scan(void);
  bool get_StaIsConnected();

  // Private API, accessed by web though
  bool StaIsConnected = false;
  bool ApStarted = false;

  std::string currentSSID;
  std::string currentSTA_IP;
  std::string currentSTA_MAC;
  std::string currentAP_IP;
  std::string currentAP_MAC;

  // Held during a scan and while reading its results, as the web server and the serial
  // port can both ask for a scan
  std::mutex scan_mutex;
  std::vector<WiFiNetwork> scan_results;

  // Internal API      //"sta" in sta_event_handler creates confusion and function name should be cleaned
  static void sta_event_handler(
      void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data);
  void wifi_init();
  bool set_wifi_tx_power(int8_t max_tx_power);
  bool set_wifi_channel(int8_t primary);
  int8_t get_wifi_channel();
  
  const int wifi_connected_bit = BIT0;
  const int wifi_fail_bit = BIT1;
  EventGroupHandle_t s_wifi_event_group = NULL;

  wifi_config_t wifi_config_sta;
  wifi_config_t wifi_config_ap;
  short int connect_counter;

};
} 