//****************************************************************************//
// Puara Module Manager - WiFi, web pages and settings                        //
// Metalab - Société des Arts Technologiques (SAT)                            //
// Input Devices and Music Interaction Laboratory (IDMIL), McGill University  //
// Edu Meneses (2022) - https://www.edumeneses.com                            //
//****************************************************************************//

#ifndef PUARA_H
#define PUARA_H


#include "puara_config.hpp"
#include "puara_ftm.hpp"

// the wifi type definitions (esp_wifi.h) are required for
// wifi_second_chan_t and the WIFI_SECOND_CHAN_* constants.
#include <esp_wifi.h>

#include <string>
#include <string_view>
#include <functional>

typedef void* httpd_handle_t;
class Puara
{
public:
  void start(PuaraAPI::Monitors monitor = PuaraAPI::UART_MONITOR, esp_log_level_t debug_level=ESP_LOG_WARN);

  httpd_handle_t start_webserver(void);
  void stop_webserver(void);
  /**
   * Ask for the access point password (APpasswd) before showing the web pages. The browser
   * also asks for a user name, and any name works. Off by default. Call it before start().
   */
  void require_web_password(bool required = true);

  std::string dmi_name();
  [[deprecated("puara-module no longer stores a firmware version. version() returns 0 "
               "and will be removed in a future release.")]]
  unsigned int version();
  [[deprecated("puara-module no longer stores a firmware version. set_version() does "
               "nothing and will be removed in a future release.")]]
  void set_version(unsigned int user_version);

  [[deprecated("puara-module no longer uses a filesystem. mount() does nothing and will "
               "be removed in a future release.")]]
  void mount();
  [[deprecated("puara-module no longer uses a filesystem. unmount() does nothing and will "
               "be removed in a future release.")]]
  void unmount();

  /**
   * Set the default configuration or settings of the sketch, as JSON (see "Configuration
   * and Settings" in the book). Call them before start(). A configuration can give only
   * some keys, and the others keep their built-in value.
   */
  void set_default_config_json(std::string_view json);
  void set_default_settings_json(std::string_view json);
  /**
   * The read functions apply the defaults, then the values saved in NVS. The write
   * functions save in NVS.
   */
  void read_config_json();
  void write_config_json();
  void read_settings_json();
  void write_settings_json();
  /**
   * Erase the configuration and the settings saved in NVS, and apply the defaults. The
   * WiFi keeps its current network until the next reboot. Returns false, and changes
   * nothing, when NVS could not erase them.
   */
  bool factory_reset();

  void set_settings_changed_handler(std::function<void()>);

  bool start_serial_listening();
  void send_serial_data(std::string data);

  void start_mdns_service(std::string_view device_name, std::string_view instance_name);

  void start_wifi();
  void wifi_scan();
  bool get_StaIsConnected();

   // returns current IP address on external wifi access point
  std::string staIP();

// FTM related functions
  int get_num_responder_aps();
  bool ftm_report_available();
  const std::map<std::string, wifi_ftm_initiator_cfg_t> get_map_of_responder_configs(
    uint8_t frame_count, uint16_t burst_period, const std::vector<std::string>& returned_ssids); 

  // retrieve the latest FTM report all at once (fast, no per-field calls)
  const PuaraAPI::FTM::ftm_report_info& get_last_ftm_report();

  // retrieve a report by reference, returns true if available (flag not cleared)
  bool get_ftm_report(PuaraAPI::FTM::ftm_report_info &out);

  void set_ftm_report_as_consumed();
        
  
  double getVarNumber(std::string varName);
  std::string getVarText(std::string varName);

  /**
   * Create a setting, or replace its value. Call write_settings_json() to save the
   * change.
   */
  void setVarNumber(std::string varName, double value);
  void setVarText(std::string varName, std::string value);

  /**
   * Remove a setting. Returns false when no setting has this name. Call
   * write_settings_json() to save the change. A setting of set_default_settings_json()
   * comes back with its default value at the next boot.
   */
  bool removeVar(std::string varName);

  bool set_wifi_tx_power(int8_t max_tx_power);
  bool set_wifi_channel(int8_t primary);
  int8_t get_wifi_channel();
};

#endif
