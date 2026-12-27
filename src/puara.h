//****************************************************************************//
// Puara Module Manager - WiFi, web pages and settings                        //
// Metalab - Société des Arts Technologiques (SAT)                            //
// Input Devices and Music Interaction Laboratory (IDMIL), McGill University  //
// Edu Meneses (2022) - https://www.edumeneses.com                            //
//****************************************************************************//

#ifndef PUARA_H
#define PUARA_H

#include "puara_config.hpp"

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

  /**
   * Accept a new firmware from the web page /update.html (see "Updates over the Network" in
   * the book). Off by default. The web pages then always ask for the access point password,
   * and the device refuses updates while this password is a public default. The partition
   * table needs two partitions for the firmware. Call it before start().
   */
  void allow_web_updates(bool allow = true);

  /**
   * Choose if start() starts the WiFi, the web server and mDNS. On by default. With false,
   * the device keeps its configuration, its settings and the control over the serial port.
   * Call it before start().
   */
  void use_wifi(bool use = true);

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

  /**
   * returns current IP address on external wifi access point
   */
  std::string staIP();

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

  /**
   * Start ESP-NOW, which sends packets between ESP32 boards without a router. Call it after
   * start(). When the WiFi is off (see use_wifi()), the radio uses this channel. When the
   * WiFi is on, ESP-NOW uses the channel of the WiFi. Two devices need the same channel.
   */
  bool start_espnow(int channel = PuaraAPI::default_wifi_channel);
  /**
   * Send a packet of up to 250 bytes to every device, or to the device with this address
   * (for example "24:0a:c4:00:00:01"). The function waits for the radio. With an address, it
   * returns true only when the other device received the packet. Without an address, no
   * device confirms the packet, and true means that the radio sent it.
   */
  bool send_espnow(const void* data, std::size_t size, const std::string& address = "");
  /**
   * Give the function that receives the packets. It runs in its own task, one packet at a
   * time. Call it once.
   */
  void set_espnow_handler(std::function<void(const PuaraAPI::EspNowPacket&)>);
  /**
   * Send an OSC packet to the computer on the serial port, in the same frames as the replies
   * of the module. A computer on the Bluetooth serial port receives it too. Returns false
   * when the data is not an OSC packet.
   */
  bool send_serial_osc(const void* packet, std::size_t size);

  /**
   * The functions below use Bluetooth. They need the library NimBLE-Arduino in the project
   * and puara_bluetooth.h in the sketch. On a chip without Bluetooth, such as the ESP32-S2,
   * they do nothing and return false. Call the start functions after start().
   *
   * Start a MIDI port that computers, tablets, and phones find with Bluetooth.
   */
  bool start_ble_midi();
  /**
   * Send a MIDI message, for example send_ble_midi(PuaraAPI::MIDI_NOTE_ON, 1, 60, 100) for the
   * channel 1, the note 60, and the velocity 100. The function limits the channel to 1 to 16,
   * and the data to 0 to 127. It returns false when no device receives the message.
   */
  bool send_ble_midi(PuaraAPI::MidiType type, int channel, int data1, int data2 = 0);
  /**
   * Give the function that receives the MIDI messages. It runs in its own task, one message
   * at a time. Call it once, before start_ble_midi().
   */
  void set_ble_midi_handler(std::function<void(const PuaraAPI::MidiMessage&)>);
  /**
   * Start a serial port over Bluetooth. It carries the same messages as the USB serial port,
   * so a computer can control the device without a cable. The computer asks for the passkey
   * (a number from 0 to 999999) at the first connection.
   */
  bool start_ble_serial(int passkey);

  bool set_wifi_tx_power(int8_t max_tx_power);
  bool set_wifi_channel(int8_t primary);
  int8_t get_wifi_channel();
};

#endif
