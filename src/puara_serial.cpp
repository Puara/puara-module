#include "puara_serial.hpp"

#include "puara_config.hpp"
#include "puara_control.hpp"
#include "puara_device.hpp"
#include "puara_logger.hpp"
#include "puara_settings.hpp"
#include "puara_utils.hpp"

#include <driver/uart.h>
#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3
#include <driver/usb_serial_jtag.h> // jtag module
#endif

#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3  // ??
#include "esp32-hal-tinyusb.h"
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <istream>
#include <memory>

namespace PuaraAPI
{
static constexpr std::string_view data_start = "<<<";
static constexpr std::string_view data_end = ">>>";

// UART used by the UART monitor and by the console of ESP-IDF
static constexpr uart_port_t monitor_uart = UART_NUM_0;
static constexpr int jtag_tx_buffer_size = 256;

void Serial::send_serial_data(std::string data)
{
  std::cout << PuaraAPI::data_start << data << PuaraAPI::data_end << std::endl;
}

void Serial::send_reply(bool ok, std::string_view command, const std::string& detail)
{
  std::string reply = ok ? "OK " : "ERR ";
  reply.append(command);
  if(!detail.empty())
  {
    reply.append(": ");
    reply.append(detail);
  }
  send_serial_data(reply);
}

void Serial::send_read_result(std::string_view command, const JSONReadResult& result)
{
  std::string ignored;
  for(const auto& key : result.ignored)
  {
    ignored.append(ignored.empty() ? "ignored " : ", ");
    ignored.append(key);
  }
  if(result.ok)
  {
    send_reply(true, command, ignored);
  }
  else
  {
    send_reply(false, command, ignored.empty() ? result.error : result.error + ", " + ignored);
  }
}

void Serial::send_osc_error(const std::string& reason)
{
  control.reply_error("", reason, [this](const OSCMessage& message) { send_osc_frame(message); });
}

void Serial::send_osc_frame(const OSCMessage& message)
{
  const std::string frame = slip_encode(encode_osc(message));
  // The console replaces each "\n" with "\r\n", which would change the bytes of a frame, so
  // the frame goes to the driver directly. The lock of stdout keeps the text that other
  // tasks print out of the frame.
  flockfile(stdout);
  fflush(stdout);
  if(module_monitor == JTAG_MONITOR)
  {
#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3
    static constexpr TickType_t timeout = pdMS_TO_TICKS(100);
    std::size_t sent = 0;
    while(sent < frame.size())
    {
      // the driver refuses a write larger than its buffer
      const std::size_t chunk = std::min<std::size_t>(frame.size() - sent, jtag_tx_buffer_size / 2);
      const int written = usb_serial_jtag_write_bytes(frame.data() + sent, chunk, timeout);
      if(written <= 0)
      {
        // no host reads the port
        break;
      }
      sent += written;
    }
    usb_serial_jtag_wait_tx_done(timeout);
#endif
  }
  else
  {
    uart_write_bytes(monitor_uart, frame.data(), frame.size());
    uart_wait_tx_done(monitor_uart, portMAX_DELAY);
  }
  funlockfile(stdout);
}

// Programs can send many OSC messages without waiting for the replies
static constexpr UBaseType_t command_queue_length = 64;
// Read timeout of the monitor tasks. It bounds the latency of the idle check.
static constexpr TickType_t read_timeout = pdMS_TO_TICKS(20);

void Serial::receive_bytes(const char* data, std::size_t length)
{
  for(std::size_t i = 0; i < length; i++)
  {
    const char c = data[i];
    if(in_frame)
    {
      receive_frame_byte(c);
      continue;
    }
    if(c == slip_end)
    {
      // the end byte never appears in text, so a frame starts here
      emit_line();
      in_frame = true;
      continue;
    }
    if(c == '\n' || c == '\r')
    {
      emit_line();
      continue;
    }
    if(line_buffer.size() >= PUARA_SERIAL_MAX_LINE)
    {
      // keep discarding until the end of the line
      line_overflow = true;
      continue;
    }
    line_buffer.push_back(c);
  }
  last_byte_tick = xTaskGetTickCount();
}

void Serial::receive_frame_byte(char c)
{
  if(c == slip_end)
  {
    end_frame();
    return;
  }
  if(c == slip_escape)
  {
    frame_escape = true;
    return;
  }
  if(frame_escape)
  {
    frame_escape = false;
    c = c == slip_escaped_end ? slip_end : c == slip_escaped_escape ? slip_escape : c;
  }
  if(line_buffer.size() >= PUARA_SERIAL_MAX_LINE)
  {
    line_overflow = true;
    return;
  }
  line_buffer.push_back(c);
}

void Serial::end_frame()
{
  frame_escape = false;
  if(line_buffer.empty())
  {
    // two end bytes in a row, the frame starts at the second one
    return;
  }
  if(line_overflow)
  {
    send_osc_error("packet longer than " + std::to_string(PUARA_SERIAL_MAX_LINE) + " bytes");
    line_buffer.clear();
    line_overflow = false;
    in_frame = false;
    return;
  }
  if(line_buffer.size() % 4 != 0 || (line_buffer[0] != '/' && line_buffer[0] != '#'))
  {
    // Not an OSC packet, so an end byte was lost and this one starts the next frame
    send_osc_error("invalid OSC packet");
    line_buffer.clear();
    return;
  }
  in_frame = false;
  enqueue(std::move(line_buffer), true);
  line_buffer.clear();
}

void Serial::check_idle()
{
#if PUARA_SERIAL_IDLE_MS > 0
  if(in_frame)
  {
    if((xTaskGetTickCount() - last_byte_tick) >= pdMS_TO_TICKS(PUARA_SERIAL_IDLE_MS))
    {
      if(!line_buffer.empty())
      {
        send_osc_error("incomplete OSC packet");
      }
      line_buffer.clear();
      line_overflow = false;
      frame_escape = false;
      in_frame = false;
    }
    return;
  }
  if((!line_buffer.empty() || line_overflow)
     && (xTaskGetTickCount() - last_byte_tick) >= pdMS_TO_TICKS(PUARA_SERIAL_IDLE_MS))
  {
    emit_line();
  }
#endif
}

void Serial::emit_line()
{
  if(line_overflow)
  {
    send_reply(
        false, "serial",
        "command longer than " + std::to_string(PUARA_SERIAL_MAX_LINE) + " bytes");
    line_buffer.clear();
    line_overflow = false;
    return;
  }
  if(line_buffer.empty())
  {
    // empty line, such as the "\n" of a "\r\n" line ending
    return;
  }

  enqueue(std::move(line_buffer), false);
  line_buffer.clear();
}

void Serial::enqueue(std::string&& data, bool osc_packet)
{
  static constexpr const char* queue_full = "too many pending commands";
  auto* command = new Command{std::move(data), osc_packet};
  // The monitor task must not wait here. The Arduino serial driver holds only 256 bytes, and
  // the bytes that arrive when it is full are lost.
  if(xQueueSend(command_queue, &command, 0) != pdTRUE)
  {
    if(osc_packet)
      send_osc_error(queue_full);
    else
      send_reply(false, "serial", queue_full);
    delete command;
  }
}

void Serial::interpret_serial()
{
  while(true)
  {
    Command* received = nullptr;
    if(xQueueReceive(command_queue, &received, portMAX_DELAY) != pdTRUE)
    {
      continue;
    }
    const std::unique_ptr<Command> command{received};
    if(command->osc_packet)
      handle_osc_packet(command->data);
    else
      handle_command(command->data);
  }
}

void Serial::handle_osc_packet(const std::string& packet)
{
  const auto messages = decode_osc(packet);
  if(!messages)
  {
    send_osc_error("invalid OSC packet");
    return;
  }
  for(const auto& message : *messages)
  {
    control.handle(message, [this](const OSCMessage& reply) { send_osc_frame(reply); });
  }
}

void Serial::handle_osc_text(const std::string& line)
{
  const auto message = parse_osc_text(line);
  if(!message)
  {
    send_reply(false, "serial", "invalid OSC message");
    return;
  }
  control.handle(
      *message, [this](const OSCMessage& reply) { send_serial_data(format_osc_text(reply)); });
}

void Serial::handle_command(const std::string& line)
{
  // A command is a word, optionally followed by a space and a payload (for example
  // sendconfig {"id": 2}). Surrounding spaces and tabs are ignored.
  const std::size_t first = line.find_first_not_of(" \t");
  if(first == std::string::npos)
  {
    return;
  }
  const std::size_t last = line.find_last_not_of(" \t");
  const std::string trimmed = line.substr(first, last - first + 1);
  if(trimmed.front() == '/' || trimmed.compare(0, 2, "\"/") == 0)
  {
    handle_osc_text(trimmed);
    return;
  }
  const std::size_t space = trimmed.find(' ');
  const std::string command = trimmed.substr(0, space);
  std::string payload = (space == std::string::npos) ? std::string{} : trimmed.substr(space + 1);

  if(command == "reset" || command == "reboot")
  {
    std::cout << "\nRebooting...\n" << std::endl;
    createTask<&Device::reboot_with_delay>(&device, "reboot_with_delay", 1024);
  }
  else if(command == "ping")
  {
    std::cout << "pong\n";
  }
  else if(command == "whatareyou")
  {
    this->send_serial_data(config.dmiName);
  }
  else if(command == "sendconfig")
  {
    send_read_result(command, settings.read_config_json_internal(payload));
  }
  else if(command == "writeconfig")
  {
    if(settings.write_config_json())
      send_reply(true, command);
    else
      send_reply(false, command, "could not save the configuration");
  }
  else if(command == "readconfig")
  {
    std::string contents = settings.saved_config_json();
    if(contents.empty())
      send_reply(false, command, "no saved configuration");
    else
      this->send_serial_data(contents);
  }
  else if(command == "sendsettings")
  {
    send_read_result(command, settings.read_settings_json_internal(payload, true));
  }
  else if(command == "writesettings")
  {
    if(settings.write_settings_json())
      send_reply(true, command);
    else
      send_reply(false, command, "could not save the settings");
  }
  else if(command == "factoryreset")
  {
    if(settings.factory_reset())
    {
      send_reply(true, command);
      // the network and the AP password of the defaults apply after a reboot
      std::cout << "\nRebooting...\n" << std::endl;
      createTask<&Device::reboot_with_delay>(&device, "reboot_with_delay", 1024);
    }
    else
    {
      send_reply(false, command, "could not erase the saved values");
    }
  }
  else if(command == "readsettings")
  {
    std::string contents = settings.saved_settings_json();
    if(contents.empty())
      send_reply(false, command, "no saved settings");
    else
      this->send_serial_data(contents);
  }
  else
  {
    send_reply(false, command, "unknown command");
  }
}

/// REFACTOR: this is related to logging & debugging

void Serial::uart_monitor()
{
  const uart_port_t uart_num0 = monitor_uart;
  uart_config_t uart_config0 = {
      .baud_rate = 115200,
      .data_bits = UART_DATA_8_BITS,
      .parity = UART_PARITY_DISABLE,
      .stop_bits = UART_STOP_BITS_1,
      .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, // UART_HW_FLOWCTRL_CTS_RTS,
      .rx_flow_ctrl_thresh = 122,
#if CONFIG_IDF_TARGET_ESP32C6
      .source_clk = UART_SCLK_RTC,
#else
      .source_clk = UART_SCLK_APB,
#endif
  };

  // Configure UART1 parameters
  uart_param_config(uart_num0, &uart_config0);

  uart_set_pin(
      uart_num0, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE,
      UART_PIN_NO_CHANGE);

  // Install UART driver (we don't need an event queue here)
  // In this example we don't even use a buffer for sending data.
  if(uart_is_driver_installed(uart_num0))
  {
    ESP_LOGI(PUARA_SERIAL_TAG,"UART driver already installed. Skipping installation.");
  }
  else
  {
    // The RX buffer must be larger than the hardware FIFO (128 bytes). ESP-IDF 6
    // removed the UART_FIFO_LEN constant used here before (Arduino core 4.0).
    esp_err_t err = uart_driver_install(uart_num0, 2 * PUARA_SERIAL_BUFSIZE, 0, 0, NULL, 0);
    if (err != ESP_OK)
    {
      ESP_LOGE(PUARA_SERIAL_TAG,"Failed to install UART driver. Error code: %d", err);
      return;
    }
  }

  while(true)
  {
    const int length
        = uart_read_bytes(uart_num0, serial_data, sizeof(serial_data), read_timeout);
    if(length > 0)
    {
      receive_bytes(serial_data, length);
    }
    else
    {
      check_idle();
    }
  }
}

void Serial::jtag_monitor()
{
#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3
  // Setup jtag module for USB Serial reads
  usb_serial_jtag_driver_config_t jtag_config{
      .tx_buffer_size = jtag_tx_buffer_size,
      .rx_buffer_size = PUARA_SERIAL_BUFSIZE,
  };

  // Install jtag module
  esp_err_t err = usb_serial_jtag_driver_install(&jtag_config);
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_SERIAL_TAG,"Failed to install the USB Serial JTAG driver. Error code: %d", err);
    return;
  }

  while(true)
  {
    const int length
        = usb_serial_jtag_read_bytes(serial_data, sizeof(serial_data), read_timeout);
    if(length > 0)
    {
      receive_bytes(serial_data, length);
    }
    else
    {
      check_idle();
    }
  }
#else
  ESP_LOGE(PUARA_SERIAL_TAG,"JTAG monitor not supported on this target, use the UART monitor");
#endif
}

void Serial::usb_monitor()
{
#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3
  // // Setup usb module for USB reads
  // const char *product_name = dmiName.c_str();
  // const char *manufacturer_name = author.c_str();

  // tinyusb_device_config_t usb_config = {
  //     .vid = USB_ESPRESSIF_VID,
  //     .pid = 0x0002,
  //     .product_name = product_name,
  //     .manufacturer_name = manufacturer_name,
  //     .serial_number = product_name,
  //     .fw_version = version,
  //     .usb_version = 0x0200,
  //     .usb_class = TUSB_CLASS_MISC,
  //     .usb_subclass = MISC_SUBCLASS_COMMON,
  //     .usb_protocol = MISC_PROTOCOL_IAD,
  //     .usb_attributes = TUSB_DESC_CONFIG_ATT_SELF_POWERED,
  //     .usb_power_ma = 500,
  //     .webusb_enabled = false,
  //     .webusb_url = "espressif.github.io/arduino-esp32/webusb.html"
  // };

  // // Setup USB interface
  // tinyusb_init(&usb_config);
  // TODO: Read from USB interface
  ESP_LOGE(PUARA_SERIAL_TAG,"USB OTG monitor not supported, use the USB Serial JTAG or UART interface");
#endif
}

bool Serial::start_serial_listening()
{
  if(listening)
  {
    ESP_LOGW(PUARA_SERIAL_TAG,"Serial listening already started");
    return true;
  }
  if(module_monitor != UART_MONITOR && module_monitor != JTAG_MONITOR
     && module_monitor != USB_MONITOR)
  {
    ESP_LOGW(PUARA_SERIAL_TAG,"Invalid Monitor Type");
    return false;
  }

  control.name = config.dmiName;
  command_queue = xQueueCreate(command_queue_length, sizeof(Command*));
  if(command_queue == nullptr)
  {
    ESP_LOGE(PUARA_SERIAL_TAG,"Could not create the serial command queue");
    return false;
  }

  if(module_monitor == UART_MONITOR)
  {
    createTask<&Serial::uart_monitor>(this, "serial_monitor", 4096);
  }
  else if(module_monitor == JTAG_MONITOR)
  {
    createTask<&Serial::jtag_monitor>(this, "serial_monitor", 4096);
  }
  else
  {
    createTask<&Serial::usb_monitor>(this, "serial_monitor", 4096);
  }
  // a WiFi scan needs most of this stack
  createTask<&Serial::interpret_serial>(this, "interpret_serial", 8192);
  listening = true;
  return true;
}
}
