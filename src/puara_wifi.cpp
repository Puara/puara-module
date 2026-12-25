
#include "puara_config.hpp"
#include "puara_ftm.hpp"
#include "puara_logger.hpp"
#include "puara_storage.hpp"
#include "puara_wifi.hpp"

#include <esp_idf_version.h>

#include <algorithm>
#include <cstring>
#include <iomanip>
#include <iostream>

namespace PuaraAPI
{

static constexpr short int channel = 6;
static constexpr short int max_connection = 5;
static constexpr short int wifi_maximum_retry = 5;
static constexpr int wifiScanSize = 20;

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
// Set device as FTM responder capable
  this->wifi_config_ap.ap.ftm_responder = true;
//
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

  esp_event_handler_instance_t instance_any_id;
  esp_event_handler_instance_t instance_got_ip;
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      WIFI_EVENT, ESP_EVENT_ANY_ID, &WiFi::sta_event_handler, this, &instance_any_id));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      IP_EVENT, IP_EVENT_STA_GOT_IP, &WiFi::sta_event_handler, this, &instance_got_ip));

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
    currentSSID = config.wifiSSID;
    this->StaIsConnected = true;
  }
  else if(bits & this->wifi_fail_bit)
  {
    ESP_LOGW(PUARA_WIFI_TAG,"wifi_init: Failed to connect to SSID: %s", config.wifiSSID.c_str());
    if(!config.persistentAP)
    {
      ESP_LOGW(PUARA_WIFI_TAG,"wifi_init: Failed to connect to SSID: %s", config.wifiSSID.c_str());
      ESP_LOGI(PUARA_WIFI_TAG,"Switching to AP/STA mode");
      ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
      ESP_LOGI(PUARA_WIFI_TAG,"wifi_init: loading AP config");
      ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &this->wifi_config_ap));
      ESP_LOGW(PUARA_WIFI_TAG,"wifi_init: Trying to connect one more time to SSID before giving up.");
      ESP_ERROR_CHECK(esp_wifi_start());
    }
    else
    {
      this->StaIsConnected = false;
    }
  }
  else
  {
    ESP_LOGE(PUARA_WIFI_TAG,"wifi_init: UNEXPECTED EVENT");
  }

  // Unregister IP and WIFI event handlers as system is "configured"
  ESP_ERROR_CHECK(esp_event_handler_instance_unregister(
      IP_EVENT, IP_EVENT_STA_GOT_IP, instance_got_ip));
  ESP_ERROR_CHECK(esp_event_handler_instance_unregister(
      WIFI_EVENT, ESP_EVENT_ANY_ID, instance_any_id));
  // Small delay to ensure any in-flight event handlers complete before deleting the event group
  vTaskDelay(pdMS_TO_TICKS(100));
  vEventGroupDelete(this->s_wifi_event_group);
  this->s_wifi_event_group = NULL;

  // Register handler for FTM report events, which can come in at any time after
  // connection to an AP is established, and will be used to populate FTM report 
  // data in the FTM struct for retrieval by users of the API
  esp_event_handler_instance_t instance_got_ftm_report;
  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      WIFI_EVENT, WIFI_EVENT_FTM_REPORT, &WiFi::sta_event_handler, this, 
      &instance_got_ftm_report));

  // getting extra info
  unsigned char temp_info[6] = {0};
  esp_wifi_get_mac(WIFI_IF_STA, temp_info);
  std::ostringstream tempBuf;
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[0] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[1] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[2] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[3] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[4] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[5];
  this->currentSTA_MAC = tempBuf.str();
  tempBuf.clear();            // preparing the ostringstream
  tempBuf.str(std::string()); // buffer for reuse
  esp_wifi_get_mac(WIFI_IF_AP, temp_info);
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[0] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[1] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[2] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[3] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[4] << ":";
  tempBuf << std::setfill('0') << std::setw(2) << std::hex << (int)temp_info[5];
  this->currentAP_MAC = tempBuf.str();

  esp_netif_ip_info_t ip_temp_info;
  esp_netif_get_ip_info(ap_netif, &ip_temp_info);
  tempBuf.clear();
  tempBuf.str(std::string());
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

  esp_err_t err = esp_wifi_scan_start(NULL, true);
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_WIFI_TAG,"wifi_scan: failed to start the scan: %s", esp_err_to_name(err));
    return;
  }
  err = esp_wifi_scan_get_ap_num(&ap_count);
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_WIFI_TAG,"wifi_scan: failed to get the number of APs: %s", esp_err_to_name(err));
  }
  err = esp_wifi_scan_get_ap_records(&number, ap_info);
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_WIFI_TAG,"wifi_scan: failed to get the list of APs: %s", esp_err_to_name(err));
    number = 0;
  }
  ESP_LOGI(PUARA_WIFI_TAG,"wifi_scan: Total APs scanned = %d", ap_count);
  scan_results.clear();
  ftm->scanned_responder_aps.clear();
  for(int i = 0; i < number; i++)
  {
    scan_results.push_back(
        {reinterpret_cast<const char*>(ap_info[i].ssid), ap_info[i].rssi,
         ap_info[i].primary});
    if(ap_info[i].ftm_responder)
    {
      FTM::scanned_responder_ap_info ap;
      ap.ssid = reinterpret_cast<const char*>(ap_info[i].ssid);
      std::copy(std::begin(ap_info[i].bssid), std::end(ap_info[i].bssid), std::begin(ap.bssid));
      ap.rssi = ap_info[i].rssi;
      ap.primary_channel = ap_info[i].primary;
      ftm->scanned_responder_aps.push_back(ap);

      ESP_LOGD(PUARA_WIFI_TAG,"wifi_scan: AP %u is an FTM responder. SSID: %s, BSSID: %02x:%02x:%02x:%02x:%02x:%02x, RSSI: %d, Channel: %d",
          (unsigned)ftm->scanned_responder_aps.size() - 1, ap.ssid.c_str(),
          ap.bssid[0], ap.bssid[1], ap.bssid[2], ap.bssid[3], ap.bssid[4], ap.bssid[5],
          ap.rssi, ap.primary_channel);
    }
  }
}

void WiFi::start_wifi()
{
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
  this->wifi_config_ap.ap.channel = PuaraAPI::channel;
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
  // int counter = 0;
  if(event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
  {
    esp_wifi_connect();
  }
  else if(event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
  {
    std::cout << "Trying to connect to AP " << self.connect_counter << "/" << PuaraAPI::wifi_maximum_retry << std::endl;
    if(self.connect_counter < PuaraAPI::wifi_maximum_retry)
    {
      self.connect_counter++;
      esp_wifi_connect();
    }
    else
    {
      if(self.s_wifi_event_group != NULL)
      {
        xEventGroupSetBits(self.s_wifi_event_group, self.wifi_fail_bit);
      }
      ESP_LOGW(PUARA_TAG, "Connect to external AP failed. Creating own Access Point network");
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
    self.currentSTA_IP = tempBuf.str();
    ESP_LOGI(PUARA_TAG, "Connected to external AP with IP %s", self.currentSTA_IP.c_str());
    self.connect_counter = 0;
    if(self.s_wifi_event_group != NULL)
    {
      xEventGroupSetBits(self.s_wifi_event_group, self.wifi_connected_bit);
    }
  }
  // Management of FTM event  
  else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_FTM_REPORT){
    wifi_event_ftm_report_t* report = (wifi_event_ftm_report_t*) event_data;

    if(report->status == FTM_STATUS_SUCCESS){
      ESP_LOGV(PUARA_TAG, "FTM Report: RTT: %u ns, Distance: %u cm", report->rtt_est, report->dist_est);
      self.ftm->last_ftm_report.rtt_est = report->rtt_est;
      self.ftm->last_ftm_report.dist_est = report->dist_est;
      // there are multiple ftm_report_data entries, but we will just take the RSSI from the first one for now as an indicator of signal strength of the FTM responder
      self.ftm->last_ftm_report.rssi = report->ftm_report_data[0].rssi;
      self.ftm->ftm_report_available = true;

    }else{
      ESP_LOGW(PUARA_TAG, "FTM Report received with non-success status: %d", report->status);
    }
    // ftm_report_num_entries x sizeof(wifi_ftm_report_entry_t) allocated on heap every cycle to be freed by caller.
    if (report->ftm_report_data != NULL){
      free(report->ftm_report_data);
    }

  }
  else {
    // Debug: print unhandled events
    ESP_LOGD(PUARA_TAG, "Unhandled WiFi event - base: %s, id: %ld", event_base, event_id);
  }
}

bool WiFi::get_StaIsConnected()
{
  return StaIsConnected;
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
