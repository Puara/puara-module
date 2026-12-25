/*

Puara Module Manager
Metalab - Société des Arts Technologiques (SAT)
Input Devices and Music Interaction Laboratory (IDMIL), McGill University
Edu Meneses (2022) - https://www.edumeneses.com

- event_handler, wifi_init_sta, and start_wifi were modified from
  https://github.com/espressif/esp-idf/tree/master/examples/wifi/getting_started/station

*/

#include "puara_config.hpp"
#include "puara_control.hpp"
#include "puara_device.hpp"
#include "puara_logger.hpp"
#include "puara_ftm.hpp"
#include "puara_settings.hpp"
#include "puara_mdns.hpp"
#include "puara_serial.hpp"
#include "puara_web.hpp"
#include "puara_wifi.hpp"
#include <memory>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <puara.h>

#include <iostream>
#include <optional>

struct PuaraGlobal
{
  PuaraAPI::DeviceConfiguration config;
  PuaraAPI::Device device;
  PuaraAPI::PuaraStorage storage;
  PuaraAPI::JSONSettings settings{config, storage};
  PuaraAPI::WiFi wifi{config};
  PuaraAPI::Control control{config, device, settings, wifi};
  PuaraAPI::Serial serial{config, control};
  PuaraAPI::Webserver webserver{config, device, settings, wifi};
  PuaraAPI::MDNSService mdns;
  PuaraAPI::FTM ftm;

  PuaraGlobal() { 
    wifi.ftm = &ftm;
 }

  void start(PuaraAPI::Monitors monitor, esp_log_level_t debug_level)
  {
    // Defaults to ESP_LOG_WARNING so that only warnings and errors are printed.
    for(const char* tag : PuaraAPI::PUARA_LOG_TAGS)
    {
      esp_log_level_set(tag, debug_level);
    }
    std::cout << "\n"
              << "Puara Module Manager                                   \n"
              << "Innovation - Société des Arts Technologiques (SAT)     \n"
              << "Input Devices and Music Interaction Laboratory (IDMIL) \n"
              << std::endl;

    // NVS holds the saved configuration and settings
    PuaraAPI::PuaraStorage::init();
    settings.read_config_json();
    settings.read_settings_json();
    wifi.start_wifi();
    webserver.start_webserver();
    const bool mdns_started = mdns.start(config.dmiName, config.dmiName);
    wifi.wifi_scan();
    print_addresses(mdns_started);

    serial.module_monitor = monitor;

    // some delay added as start listening blocks the hw monitor
    ESP_LOGI(PuaraAPI::PUARA_TAG,"Starting serial monitor...");
    vTaskDelay(50 / portTICK_RATE_MS);
    if(serial.start_serial_listening()){ // ??
      };
    vTaskDelay(50 / portTICK_RATE_MS);
    ESP_LOGI(PuaraAPI::PUARA_TAG,"serial listening ready");

    std::cout << "Puara Start Done!\n\n  Type /*/info in the serial monitor to see the state of "
                 "the device, or /*/reboot to restart it.\n\n";
  }

  void print_addresses(bool mdns_started)
  {
    const bool sta_connected = wifi.get_StaIsConnected();
    std::cout << "Open the configuration pages in a browser with one of these addresses:\n";
    // without persistentAP, the device opens its own network only when the external one fails
    if(config.persistentAP || !sta_connected)
      std::cout << "  http://" << wifi.currentAP_IP << "/ on the device network " << config.dmiName << "\n";
    if(sta_connected)
      std::cout << "  http://" << wifi.currentSTA_IP << "/ on the network " << wifi.currentSSID << "\n";
    if(mdns_started)
      std::cout << "  http://" << config.dmiName << ".local/ where the computer resolves .local names\n";
    if(webserver.password_required)
      std::cout << "The pages ask for the access point password (any user name works)\n";
    std::cout << std::endl;
  }

};

static PuaraGlobal g_puara;

// Defining static members
void Puara::start(PuaraAPI::Monitors monitor, esp_log_level_t debug_level)
{
  g_puara.start(monitor, debug_level);
}

httpd_handle_t Puara::start_webserver(void)
{
  return g_puara.webserver.start_webserver();
}
void Puara::stop_webserver(void)
{
  return g_puara.webserver.stop_webserver();
}
void Puara::require_web_password(bool required)
{
  g_puara.webserver.password_required = required;
}

std::string Puara::dmi_name()
{
  return g_puara.config.dmiName;
}
unsigned int Puara::version()
{
  return 0;
}
void Puara::set_version(unsigned int)
{
}

std::string Puara::staIP()
{
  return g_puara.wifi.currentSTA_IP;
}

void Puara::mount() { }
void Puara::unmount() { }

void Puara::set_default_config_json(std::string_view json)
{
  g_puara.settings.default_config_json = json;
}

void Puara::set_default_settings_json(std::string_view json)
{
  g_puara.settings.default_settings_json = json;
}

bool Puara::factory_reset()
{
  return g_puara.settings.factory_reset();
}

void Puara::read_config_json()
{
  return g_puara.settings.read_config_json();
}
void Puara::write_config_json()
{
  g_puara.settings.write_config_json();
}
void Puara::read_settings_json()
{
  return g_puara.settings.read_settings_json();
}
void Puara::write_settings_json()
{
  g_puara.settings.write_settings_json();
}

void Puara::set_settings_changed_handler(std::function<void()> func)
{
  return g_puara.settings.set_settings_changed_handler(std::move(func));
}

double Puara::getVarNumber(std::string varName)
{
  return g_puara.settings.getVarNumber(varName);
}
std::string Puara::getVarText(std::string varName)
{
  return g_puara.settings.getVarText(varName);
}
void Puara::setVarNumber(std::string varName, double value)
{
  return g_puara.settings.setVarNumber(varName, value);
}
void Puara::setVarText(std::string varName, std::string value)
{
  return g_puara.settings.setVarText(varName, value);
}
bool Puara::removeVar(std::string varName)
{
  return g_puara.settings.removeVar(varName);
}

bool Puara::start_serial_listening()
{
  return g_puara.serial.start_serial_listening();
}
void Puara::send_serial_data(std::string data)
{
  return g_puara.serial.send_serial_data(data);
}

void Puara::start_mdns_service(
    std::string_view device_name, std::string_view instance_name)
{
  g_puara.mdns.start(device_name, instance_name);
}

void Puara::start_wifi()
{
  return g_puara.wifi.start_wifi();
}
void Puara::wifi_scan()
{
  return g_puara.wifi.wifi_scan();
}
bool Puara::get_StaIsConnected()
{
  return g_puara.wifi.get_StaIsConnected();
}

bool Puara::set_wifi_tx_power(int8_t max_tx_power)
{
  return g_puara.wifi.set_wifi_tx_power(max_tx_power);
}

bool Puara::set_wifi_channel(int8_t primary)
{
  return g_puara.wifi.set_wifi_channel(primary);
}

int8_t Puara::get_wifi_channel()
{
  return g_puara.wifi.get_wifi_channel();
}
// FTM related functions
int Puara::get_num_responder_aps() {
    return g_puara.ftm.scanned_responder_aps.size();
}
bool Puara::ftm_report_available()
{
  return g_puara.ftm.ftm_report_available; // flag to indicate if FTM report data is available  
}
const std::map<std::string, wifi_ftm_initiator_cfg_t> Puara::get_map_of_responder_configs(
    uint8_t frame_count, uint16_t burst_period, const std::vector<std::string>& returned_ssids)
{
  return g_puara.ftm.get_map_of_responder_configs(frame_count, burst_period, returned_ssids); 
}

const PuaraAPI::FTM::ftm_report_info& Puara::get_last_ftm_report()
{
  return g_puara.ftm.get_last_ftm_report();
}

bool Puara::get_ftm_report(PuaraAPI::FTM::ftm_report_info &out)
{
  return g_puara.ftm.get_ftm_report(out);
}

void Puara::set_ftm_report_as_consumed()
{
  g_puara.ftm.ftm_report_available = false;
}
