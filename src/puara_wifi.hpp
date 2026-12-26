#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>

#include <esp_timer.h>
#include <esp_wifi.h>

#include <atomic>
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

struct WiFi
{
  DeviceConfiguration& config;

  // Public API
  void start_wifi();
  // Starts the radio without any network, on this channel, for a link such as ESP-NOW. Does
  // nothing when the WiFi already runs.
  bool start_radio(int channel);
  void wifi_scan(void);
  bool get_StaIsConnected();

  // Name of the external network and address of the device on it, empty while the device
  // is not connected
  std::string get_currentSSID();
  std::string get_currentSTA_IP();

  // Private API, accessed by web though
  std::atomic<bool> StaIsConnected{false};
  bool ApStarted = false;
  bool radio_only = false;

  std::string currentSTA_MAC;
  std::string currentAP_IP;
  std::string currentAP_MAC;

  // Held during a scan and while reading its results, as the web server and the serial
  // port can both ask for a scan
  std::mutex scan_mutex;
  std::vector<WiFiNetwork> scan_results;

  // Internal API
  static void sta_event_handler(
      void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data);
  static void reconnect(void* arg);
  esp_err_t start_driver();
  void connect();
  void schedule_reconnect();
  void wifi_init();
  bool set_wifi_tx_power(int8_t max_tx_power);
  bool set_wifi_channel(int8_t primary);
  int8_t get_wifi_channel();
  
  const int wifi_connected_bit = BIT0;
  const int wifi_fail_bit = BIT1;
  EventGroupHandle_t s_wifi_event_group = nullptr;

  wifi_config_t wifi_config_sta;
  wifi_config_t wifi_config_ap;
  short int connect_counter;

  // The WiFi events can change these values at any time
  std::mutex state_mutex;
  std::string currentSSID;
  std::string currentSTA_IP;

  esp_timer_handle_t reconnect_timer = nullptr;
  std::atomic<bool> scanning{false};
  // true after the first connection to the external network
  std::atomic<bool> was_connected{false};
  // true while the access point is open only because the external network was not available
  std::atomic<bool> fallback_ap{false};
};
} 