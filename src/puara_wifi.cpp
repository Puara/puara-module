#include "puara_wifi.hpp"

#include "puara_config.hpp"
#include "puara_logger.hpp"
#include "puara_storage.hpp"
#include "puara_utils.hpp"

#include <esp_idf_version.h>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <sstream>

namespace PuaraAPI
{

static constexpr short int max_connection = 5;
static constexpr short int wifi_maximum_retry = 5;
static constexpr int wifiScanSize = 20;
// Time between two connection attempts after the first wifi_maximum_retry attempts. An
// attempt takes about 3 seconds, and slows down the device network during this time.
static constexpr uint64_t reconnect_interval_us = 10 * 1000 * 1000;

// ESP-IDF 6 removed the WIFI_BW_HT20 name (Arduino core 4.0)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
static constexpr wifi_bandwidth_t bandwidth_20mhz = WIFI_BW20;
#else
static constexpr wifi_bandwidth_t bandwidth_20mhz = WIFI_BW_HT20;
#endif

namespace
{
// Copies a value to a field of the WiFi driver, which needs no terminating null when the
// value fills the field
template <std::size_t N>
void set_driver_field(uint8_t (&field)[N], const std::string& value, const char* name)
{
  if(value.size() > N)
  {
    ESP_LOGW(PUARA_WIFI_TAG,"start_wifi: the %s is longer than %u bytes, using only its start", name, (unsigned)N);
  }
  std::memset(field, 0, N);
  std::memcpy(field, value.data(), std::min(value.size(), N));
}
}

void WiFi::wifi_init()
{
  this->s_wifi_event_group = xEventGroupCreate();

  ESP_ERROR_CHECK(esp_netif_init());

  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_t* sta_netif = esp_netif_create_default_wifi_sta();
  esp_netif_t* ap_netif = esp_netif_create_default_wifi_ap(); // saving pointer to
                                                              // retrieve AP ip later

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));

  esp_wifi_set_bandwidth(WIFI_IF_STA, PuaraAPI::bandwidth_20mhz);
  esp_wifi_set_bandwidth(WIFI_IF_AP, PuaraAPI::bandwidth_20mhz);

  // Set the device hostname on both interfaces. The station interface sends it to the
  // DHCP server of the external network, which otherwise sees the lwIP default name.
  for(esp_netif_t* netif : {sta_netif, ap_netif})
  {
    esp_err_t setname = esp_netif_set_hostname(netif, config.dmiName.c_str());
    if(setname != ESP_OK)
    {
      ESP_LOGE(PUARA_WIFI_TAG,"wifi_init: failed to set the %s hostname: %s", esp_netif_get_desc(netif), config.dmiName.c_str());
    }
    else
    {
      ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: %s hostname: %s", esp_netif_get_desc(netif), config.dmiName.c_str());
    }
  }

  esp_timer_create_args_t timer_args{};
  timer_args.callback = &WiFi::reconnect;
  timer_args.arg = this;
  timer_args.name = "puara_wifi";
  ESP_ERROR_CHECK(esp_timer_create(&timer_args, &this->reconnect_timer));

  // The handlers stay registered, because the connection can be lost at any time
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      WIFI_EVENT, ESP_EVENT_ANY_ID, &WiFi::sta_event_handler, this, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      IP_EVENT, IP_EVENT_STA_GOT_IP, &WiFi::sta_event_handler, this, nullptr));

  ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: setting wifi mode");
  if(config.persistentAP)
  {
    ESP_LOGI(PUARA_WIFI_TAG,"wifi_init:     AP-STA mode");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: loading AP config");
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &this->wifi_config_ap));
  }
  else
  {
    ESP_LOGI(PUARA_WIFI_TAG,"wifi_init:     STA mode");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  }
  ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: loading STA config");
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &this->wifi_config_sta));
  ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: esp_wifi_start");
  ESP_ERROR_CHECK(esp_wifi_start());

  ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: wifi_init finished.");

  /* Waiting until either the connection is established (this->wifi_connected_bit)
   * or connection failed for the maximum number of re-tries (this->wifi_fail_bit).
   * The bits are set by event_handler() (see above) */
  EventBits_t bits = xEventGroupWaitBits(
      this->s_wifi_event_group, this->wifi_connected_bit | this->wifi_fail_bit, pdFALSE,
      pdFALSE, portMAX_DELAY);

  /* xEventGroupWaitBits() returns the bits before the call returned, hence we
   * can test which event actually happened. */
  if(bits & this->wifi_connected_bit)
  {
    ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: Connected to SSID: %s", config.wifiSSID.c_str());
  }
  else if(bits & this->wifi_fail_bit)
  {
    ESP_LOGW(PUARA_WIFI_TAG,"wifi_init: Failed to connect to SSID: %s", config.wifiSSID.c_str());
    if(!config.persistentAP)
    {
      ESP_LOGI(PUARA_WIFI_TAG,"Switching to AP/STA mode");
      this->fallback_ap = true;
      ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
      ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: loading AP config");
      ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &this->wifi_config_ap));
      ESP_ERROR_CHECK(esp_wifi_start());
    }
  }
  else
  {
    ESP_LOGE(PUARA_WIFI_TAG,"wifi_init: UNEXPECTED EVENT");
  }

  // getting extra info
  unsigned char temp_info[6] = {0};
  esp_wifi_get_mac(WIFI_IF_STA, temp_info);
  this->currentSTA_MAC = format_mac(temp_info);
  esp_wifi_get_mac(WIFI_IF_AP, temp_info);
  this->currentAP_MAC = format_mac(temp_info);

  esp_netif_ip_info_t ip_temp_info;
  esp_netif_get_ip_info(ap_netif, &ip_temp_info);
  std::ostringstream tempBuf;
  tempBuf << std::dec << esp_ip4_addr1_16(&ip_temp_info.ip) << ".";
  tempBuf << std::dec << esp_ip4_addr2_16(&ip_temp_info.ip) << ".";
  tempBuf << std::dec << esp_ip4_addr3_16(&ip_temp_info.ip) << ".";
  tempBuf << std::dec << esp_ip4_addr4_16(&ip_temp_info.ip);
  this->currentAP_IP = tempBuf.str();
}

void WiFi::wifi_scan(void)
{
  uint16_t number = PuaraAPI::wifiScanSize;
  wifi_ap_record_t ap_info[PuaraAPI::wifiScanSize];
  uint16_t ap_count = 0;
  memset(ap_info, 0, sizeof(ap_info));

  // The driver refuses to scan during a connection attempt, so wait for its end. No new
  // attempt starts while scanning is true.
  this->scanning = true;
  esp_err_t err = esp_wifi_scan_start(NULL, true);
  for(int i = 0; i < 50 && err == ESP_ERR_WIFI_STATE; i++)
  {
    vTaskDelay(pdMS_TO_TICKS(100));
    err = esp_wifi_scan_start(NULL, true);
  }
  if(err != ESP_OK)
  {
    this->scanning = false;
    ESP_LOGE(PUARA_WIFI_TAG,"wifi_scan: failed to scan: %s", esp_err_to_name(err));
    scan_results.clear();
    return;
  }
  ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));
  ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&number, ap_info));
  this->scanning = false;
  ESP_LOGI(PUARA_WIFI_TAG,"wifi_scan: Total APs scanned = %d", ap_count);
  scan_results.clear();
  for(int i = 0; i < number; i++)
  {
    scan_results.push_back(
        {reinterpret_cast<const char*>(ap_info[i].ssid), ap_info[i].rssi,
         ap_info[i].primary});
  }
}

bool WiFi::start_radio(int channel)
{
  if(ApStarted)
  {
    // the radio already runs, on the channel of the external network or of the access point
    return true;
  }
  esp_err_t err = radio_only ? ESP_OK : start_driver();
  if(err == ESP_OK)
  {
    // a wrong channel does not prevent another call with a valid one
    radio_only = true;
    err = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  }
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_WIFI_TAG,"start_radio: could not start the radio on the channel %d: %s", channel, esp_err_to_name(err));
    return false;
  }
  unsigned char address[6] = {0};
  esp_wifi_get_mac(WIFI_IF_STA, address);
  this->currentSTA_MAC = format_mac(address);
  return true;
}

esp_err_t WiFi::start_driver()
{
  esp_err_t err = PuaraStorage::init();
  if(err == ESP_OK)
    err = esp_netif_init();
  if(err == ESP_OK)
  {
    err = esp_event_loop_create_default();
    // the sketch can have its own use of the event loop
    if(err == ESP_ERR_INVALID_STATE)
      err = ESP_OK;
  }
  if(err == ESP_OK)
  {
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
  }
  // the next start of the device must not find this mode in NVS
  if(err == ESP_OK)
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if(err == ESP_OK)
    err = esp_wifi_set_mode(WIFI_MODE_STA);
  if(err == ESP_OK)
    err = esp_wifi_start();
  return err;
}

void WiFi::start_wifi()
{
  if(radio_only)
  {
    ESP_LOGE(PUARA_WIFI_TAG,"start_wifi: the radio already runs without the WiFi");
    return;
  }
  this->ApStarted = false;

  // Check if wifiSSID is empty and wifiPSK have less than 8 characteres
  if(config.dmiName.empty())
  {
    ESP_LOGW(PUARA_WIFI_TAG,"start_wifi: Module name unpopulated. Using default name: Puara");
    config.dmiName = "Puara";
  }
  if(!is_valid_ap_password(config.APpasswd) || config.APpasswd == "password")
  {
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi: AP password error. Possible causes:");
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi:   - no AP password");
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi:   - password is less than 8 characters long");
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi:   - password is more than 63 characters long");
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi:   - password is set to \"password\"");
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi: Using default AP password: password");
    ESP_LOGW(PUARA_WIFI_TAG,"startWifi: It is strongly recommended to change the password");
    config.APpasswd = "password";
  }
  if(config.wifiSSID.empty())
  {
    ESP_LOGW(PUARA_WIFI_TAG,"start_wifi: No blank SSID allowed. Using default name: Puara");
    config.wifiSSID = "Puara";
  }

  set_driver_field(this->wifi_config_sta.sta.ssid, config.wifiSSID, "network name");
  set_driver_field(this->wifi_config_sta.sta.password, config.wifiPSK, "network password");
  set_driver_field(this->wifi_config_ap.ap.ssid, config.dmiName, "device name");
  this->wifi_config_ap.ap.ssid_len
      = std::min(config.dmiName.length(), sizeof(this->wifi_config_ap.ap.ssid));
  this->wifi_config_ap.ap.channel = PuaraAPI::default_wifi_channel;
  set_driver_field(this->wifi_config_ap.ap.password, config.APpasswd, "access point password");
  this->wifi_config_ap.ap.max_connection = PuaraAPI::max_connection;
  this->wifi_config_ap.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;

  // The WiFi driver keeps its configuration in NVS
  ESP_ERROR_CHECK(PuaraStorage::init());

  ESP_LOGI(PUARA_WIFI_TAG,"startWifi: Starting WiFi config");
  this->connect_counter = 0;
  wifi_init();
  this->ApStarted = true;
}

void WiFi::sta_event_handler(
    void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
  WiFi& self = *static_cast<WiFi*>(arg);
  if(event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
  {
    self.connect();
  }
  else if(event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
  {
    if(self.StaIsConnected)
    {
      ESP_LOGW(PUARA_WIFI_TAG,"Lost the connection to the external network. Reconnecting");
      self.StaIsConnected = false;
      std::lock_guard<std::mutex> lock{self.state_mutex};
      self.currentSSID.clear();
      self.currentSTA_IP.clear();
    }
    if(self.connect_counter < PuaraAPI::wifi_maximum_retry && !self.scanning)
    {
      self.connect_counter++;
      std::cout << "Trying to connect to AP " << self.connect_counter << "/" << PuaraAPI::wifi_maximum_retry << std::endl;
      self.connect();
    }
    else
    {
      if(!(xEventGroupGetBits(self.s_wifi_event_group) & (self.wifi_connected_bit | self.wifi_fail_bit)))
      {
        std::cout << "Connect to external AP failed. Creating own Access Point network\n" << std::endl;
        xEventGroupSetBits(self.s_wifi_event_group, self.wifi_fail_bit);
      }
      self.schedule_reconnect();
    }
  }
  else if(event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
  {
    ip_event_got_ip_t* event = (ip_event_got_ip_t*)event_data;

    std::stringstream tempBuf;
    tempBuf << esp_ip4_addr1_16(&event->ip_info.ip) << ".";
    tempBuf << esp_ip4_addr2_16(&event->ip_info.ip) << ".";
    tempBuf << esp_ip4_addr3_16(&event->ip_info.ip) << ".";
    tempBuf << esp_ip4_addr4_16(&event->ip_info.ip);
    std::cout << "Connected to external AP With ip " << tempBuf.str() << std::endl;
    {
      const char* ssid = reinterpret_cast<const char*>(self.wifi_config_sta.sta.ssid);
      std::lock_guard<std::mutex> lock{self.state_mutex};
      self.currentSSID.assign(ssid, strnlen(ssid, sizeof(self.wifi_config_sta.sta.ssid)));
      self.currentSTA_IP = tempBuf.str();
    }
    self.StaIsConnected = true;
    self.was_connected = true;
    self.connect_counter = 0;
    esp_timer_stop(self.reconnect_timer);
    if(self.fallback_ap.exchange(false))
    {
      ESP_LOGI(PUARA_WIFI_TAG,"Closing the device network, because persistentAP is off");
      esp_wifi_set_mode(WIFI_MODE_STA);
    }
    xEventGroupSetBits(self.s_wifi_event_group, self.wifi_connected_bit);
  }
}

void WiFi::connect()
{
  // A failed attempt sends WIFI_EVENT_STA_DISCONNECTED. An attempt that could not start
  // sends no event.
  if(esp_wifi_connect() != ESP_OK)
  {
    schedule_reconnect();
  }
}

void WiFi::schedule_reconnect()
{
  // returns an error when the timer already runs, which needs no action
  esp_timer_start_once(this->reconnect_timer, PuaraAPI::reconnect_interval_us);
}

void WiFi::reconnect(void* arg)
{
  WiFi& self = *static_cast<WiFi*>(arg);
  if(self.StaIsConnected)
  {
    return;
  }
  // Without any connection since the start, the device may be used only through its own
  // network. In this case, wait until no computer uses it.
  wifi_sta_list_t clients{};
  const bool ap_in_use = !self.was_connected && esp_wifi_ap_get_sta_list(&clients) == ESP_OK
                         && clients.num > 0;
  if(self.scanning || ap_in_use)
  {
    self.schedule_reconnect();
    return;
  }
  ESP_LOGI(PUARA_WIFI_TAG,"Trying to connect to the external network");
  self.connect();
}

bool WiFi::get_StaIsConnected()
{
  return StaIsConnected;
}

std::string WiFi::get_currentSSID()
{
  std::lock_guard<std::mutex> lock{state_mutex};
  return currentSSID;
}

std::string WiFi::get_currentSTA_IP()
{
  std::lock_guard<std::mutex> lock{state_mutex};
  return currentSTA_IP;
}

/*
Set maximum transmitting power after WiFi start.
Value will be mapped to the max_tx_power of the struct wifi_country_t.
Param power unit is 0.25dBm
Range is [8, 84] corresponding to 2dBm - 20dBm.
Mapping Table {Power, max_tx_power} = {
  {8, 2}, {20, 5}, {28, 7}, {34, 8}, {44, 11}, {52, 13}, 
  {56, 14}, {60, 15}, {66, 16}, {72, 18}, {80, 20}   }
*/
bool WiFi::set_wifi_tx_power(int8_t max_tx_power) {
    esp_err_t result = esp_wifi_set_max_tx_power(max_tx_power);
    if(result == ESP_OK) {
        return true;
    } else {
        ESP_LOGE(PUARA_WIFI_TAG,"set_wifi_tx_power: Failed to set WiFi TX power. Error code: %d", result);
        return false;
    }
}

/*
Set primary channel of device. Puara now uses HT20 as default
primary --   for HT20, primary is the channel number  
second --   for HT20, second is ignored, 
The channel info set by this API will not be stored in NVS. 
This function only works in AP mode, when no STAs are connected to it yet.
Must be run at setup() after puara.start().
*/
bool WiFi::set_wifi_channel(int8_t primary) {
    esp_err_t result = esp_wifi_set_channel(primary, WIFI_SECOND_CHAN_NONE);
    if(result == ESP_OK) {
        return true;
    } else {
        ESP_LOGE(PUARA_WIFI_TAG,"set_wifi_channels: Failed to set WiFi channels. Error code: %s", esp_err_to_name(result));
        return false;
    }
}

int8_t WiFi::get_wifi_channel() {
    int8_t primary;
    wifi_second_chan_t second;
    esp_err_t result = esp_wifi_get_channel((uint8_t*)&primary, &second);
    if(result == ESP_OK) {
        return primary;
    } else {
        ESP_LOGE(PUARA_WIFI_TAG,"get_wifi_channels: Failed to get WiFi channels. Error code: %d", result);
        return -1;
    }
}

} // namespace PuaraAPI
