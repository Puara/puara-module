#include "puara_serial.hpp"

#include "puara_config.hpp"
#include "puara_control.hpp"
#include "puara_logger.hpp"
#include "puara_utils.hpp"

#include <driver/uart.h>
#include <soc/soc_caps.h>
// The ESP32 and the ESP32-S2 do not have this port
#if SOC_USB_SERIAL_JTAG_SUPPORTED
#include <driver/usb_serial_jtag.h> // jtag module
#endif

#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3  // ??
#include "esp32-hal-tinyusb.h"
#endif

#include <algorithm>
#include <cstdio>

namespace PuaraAPI
{
// UART used by the UART monitor and by the console of ESP-IDF
static constexpr uart_port_t monitor_uart = UART_NUM_0;
static constexpr int jtag_tx_buffer_size = 256;

void Serial::send_serial_data(std::string data)
{
  stream.send_text(data);
}

bool Serial::send_osc_packet(std::string_view packet)
{
  return stream.send_osc_packet(packet);
}

void Serial::write_text(std::string_view text)
{
  std::fwrite(text.data(), 1, text.size(), stdout);
  std::fflush(stdout);
}

void Serial::write_frame(std::string_view frame)
{
  // The console replaces each "\n" with "\r\n", which would change the bytes of a frame, so
  // the frame goes to the driver directly. The lock of stdout keeps the text that other
  // tasks print out of the frame.
  flockfile(stdout);
  fflush(stdout);
  if(module_monitor == JTAG_MONITOR)
  {
#if SOC_USB_SERIAL_JTAG_SUPPORTED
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

// Read timeout of the monitor tasks. It bounds the latency of the frame timeout.
static constexpr TickType_t read_timeout = pdMS_TO_TICKS(20);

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
      stream.receive_bytes(serial_data, length);
    }
    else
    {
      stream.check_frame_timeout();
    }
  }
}

void Serial::jtag_monitor()
{
#if SOC_USB_SERIAL_JTAG_SUPPORTED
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
      stream.receive_bytes(serial_data, length);
    }
    else
    {
      stream.check_frame_timeout();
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
  if(!stream.start("interpret_serial"))
  {
    ESP_LOGE(PUARA_SERIAL_TAG,"Could not create the serial input queue");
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
  listening = true;
  return true;
}
}
