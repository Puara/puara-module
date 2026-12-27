/*

Puara Module Manager
Metalab - Société des Arts Technologiques (SAT)
Input Devices and Music Interaction Laboratory (IDMIL), McGill University
Edu Meneses (2022) - https://www.edumeneses.com

- event_handler, wifi_init_sta, and start_wifi were modified from
  https://github.com/espressif/esp-idf/tree/master/examples/wifi/getting_started/station

*/

#include "puara_ble.hpp"
#include "puara_config.hpp"
#include "puara_control.hpp"
#include "puara_device.hpp"
#include "puara_espnow.hpp"
#include "puara_logger.hpp"
#include "puara_settings.hpp"
#include "puara_mdns.hpp"
#include "puara_serial.hpp"
#include "puara_update.hpp"
#include "puara_web.hpp"
#include "puara_wifi.hpp"
#include <memory>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <puara.h>

#include <cstdio>
#include <optional>

struct PuaraGlobal
{
  PuaraAPI::DeviceConfiguration config;
  PuaraAPI::Device device;
  PuaraAPI::PuaraStorage storage;
  PuaraAPI::JSONSettings settings{config, storage};
  PuaraAPI::WiFi wifi{config};
  PuaraAPI::EspNow espnow{wifi};
  PuaraAPI::Control control{config, device, settings, wifi};
  PuaraAPI::Serial serial{config, control};
  PuaraAPI::Bluetooth bluetooth{config, control};
  PuaraAPI::Webserver webserver{config, device, settings, wifi};
  PuaraAPI::MDNSService mdns;
  // set by the sketch before start()
  bool wifi_enabled = true;
  bool started = false;

  PuaraGlobal() { }

  void start(PuaraAPI::Monitors monitor, esp_log_level_t debug_level)
  {
    // Defaults to ESP_LOG_WARNING so that only warnings and errors are printed.
    for(const char* tag : PuaraAPI::PUARA_LOG_TAGS)
    {
      esp_log_level_set(tag, debug_level);
    }
    std::printf("\n"
                "Puara Module Manager                                   \n"
                "Innovation - Société des Arts Technologiques (SAT)     \n"
                "Input Devices and Music Interaction Laboratory (IDMIL) \n"
                "\n");

    // NVS holds the saved configuration and settings
    PuaraAPI::PuaraStorage::init();
    settings.read_config_json();
    settings.read_settings_json();
    if(wifi_enabled)
    {
      wifi.start_wifi();
      webserver.start_webserver();
      const bool mdns_started = mdns.start(config.dmiName, config.dmiName);
      wifi.wifi_scan();
      print_addresses(mdns_started);
    }
    else
    {
      std::printf("The sketch turns the WiFi off, so the device has no configuration pages\n\n");
    }

    serial.module_monitor = monitor;

    // some delay added as start listening blocks the hw monitor
    ESP_LOGI(PuaraAPI::PUARA_TAG,"Starting serial monitor...");
    vTaskDelay(50 / portTICK_RATE_MS);
    if(serial.start_serial_listening()){ // ??
      };
    vTaskDelay(50 / portTICK_RATE_MS);
    ESP_LOGI(PuaraAPI::PUARA_TAG,"serial listening ready");

    started = true;
    PuaraAPI::confirm_firmware_later();
    std::printf("Puara Start Done!\n\n  Type /*/info in the serial monitor to see the state of "
                "the device, or /*/reboot to restart it.\n\n");
  }

  void print_addresses(bool mdns_started)
  {
    const bool sta_connected = wifi.get_StaIsConnected();
    const char* name = config.dmiName.c_str();
    std::printf("Open the configuration pages in a browser with one of these addresses:\n");
    // without persistentAP, the device opens its own network only when the external one fails
    if(config.persistentAP || !sta_connected)
      std::printf("  http://%s/ on the device network %s\n", wifi.currentAP_IP.c_str(), name);
    if(sta_connected)
      std::printf("  http://%s/ on the network %s\n", wifi.get_currentSTA_IP().c_str(), wifi.get_currentSSID().c_str());
    if(mdns_started)
      std::printf("  http://%s.local/ where the computer resolves .local names\n", name);
    if(webserver.password_required)
      std::printf("The pages ask for the access point password (any user name works)\n");
    std::printf("\n");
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

void Puara::allow_web_updates(bool allow)
{
  g_puara.webserver.add_update_page = allow ? &PuaraAPI::add_update_page : nullptr;
}

void Puara::use_wifi(bool use)
{
  g_puara.wifi_enabled = use;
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
  return g_puara.wifi.get_currentSTA_IP();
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
  g_puara.bluetooth.send_serial_data(data);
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

bool Puara::start_espnow(int channel)
{
  if(!g_puara.started)
  {
    ESP_LOGE(PuaraAPI::PUARA_TAG,"Call start() before start_espnow()");
    return false;
  }
  return g_puara.espnow.start(channel);
}
bool Puara::send_espnow(const void* data, std::size_t size, const std::string& address)
{
  return g_puara.espnow.send(data, size, address);
}
void Puara::set_espnow_handler(std::function<void(const PuaraAPI::EspNowPacket&)> func)
{
  g_puara.espnow.set_handler(std::move(func));
}
bool Puara::send_serial_osc(const void* packet, std::size_t size)
{
  const std::string_view data{static_cast<const char*>(packet), size};
  const bool sent_with_bluetooth = g_puara.bluetooth.send_osc_packet(data);
  return g_puara.serial.send_osc_packet(data) || sent_with_bluetooth;
}

static bool can_start_bluetooth(const char* function)
{
  if(!g_puara.started)
  {
    ESP_LOGE(PuaraAPI::PUARA_TAG,"Call start() before %s()", function);
  }
  return g_puara.started;
}
bool Puara::start_ble_midi()
{
  return can_start_bluetooth("start_ble_midi") && g_puara.bluetooth.start_midi();
}
bool Puara::send_ble_midi(PuaraAPI::MidiType type, int channel, int data1, int data2)
{
  return g_puara.bluetooth.send_midi(type, channel, data1, data2);
}
void Puara::set_ble_midi_handler(std::function<void(const PuaraAPI::MidiMessage&)> func)
{
  g_puara.bluetooth.set_midi_handler(std::move(func));
}
bool Puara::start_ble_serial(int passkey)
{
  return can_start_bluetooth("start_ble_serial") && g_puara.bluetooth.start_serial(passkey);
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