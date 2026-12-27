// puara_logger.hpp defines LOG_LOCAL_LEVEL, so it comes before any header that includes
// esp_log.h.
#include "puara_logger.hpp"

#include "puara_update.hpp"

#include "puara_config.hpp"
#include "puara_device.hpp"
#include "puara_utils.hpp"
#include "puara_web.hpp"
#include "puara_web_pages.hpp"
#include "puara_wifi.hpp"

#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <string_view>

#if CONFIG_APP_ROLLBACK_ENABLE
// The Arduino core accepts a new firmware before setup() runs, unless this function returns
// true. confirm_firmware_later() accepts it later, so a firmware that fails in setup() does
// not stay on the device.
extern "C" bool verifyRollbackLater()
{
  return true;
}
#endif

namespace PuaraAPI
{
namespace
{
constexpr int confirm_delay_ms = 10000;

// A page of another site can send a form to the device, and the browser adds the password
// that it remembers. It cannot add a header without the permission of the device.
constexpr const char* update_header = "X-Puara-Update";

// The first bytes of a firmware: the header of the image, the header of its first segment,
// and the description of the application
struct FirmwareStart
{
  esp_image_header_t image;
  esp_image_segment_header_t segment;
  esp_app_desc_t app;
};

constexpr std::size_t buffer_size = 4096;
static_assert(sizeof(FirmwareStart) <= buffer_size);

// The web server waits 5 seconds for each packet
constexpr int max_receive_attempts = 6;

const char* chip_name(esp_chip_id_t chip)
{
  switch(chip)
  {
    case ESP_CHIP_ID_ESP32:
      return "ESP32";
    case ESP_CHIP_ID_ESP32S2:
      return "ESP32-S2";
    case ESP_CHIP_ID_ESP32S3:
      return "ESP32-S3";
    case ESP_CHIP_ID_ESP32C3:
      return "ESP32-C3";
    case ESP_CHIP_ID_ESP32C6:
      return "ESP32-C6";
    default:
      return "another chip";
  }
}

constexpr auto this_chip = static_cast<esp_chip_id_t>(CONFIG_IDF_FIRMWARE_CHIP_ID);

// The new firmware runs, and confirm_firmware_later() did not accept it yet
bool waits_for_confirmation()
{
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK
         && state == ESP_OTA_IMG_PENDING_VERIFY;
}

// The partition for the new firmware, or nullptr when the partition table has only one
const esp_partition_t* free_partition()
{
  const esp_partition_t* partition = esp_ota_get_next_update_partition(nullptr);
  return partition == esp_ota_get_running_partition() ? nullptr : partition;
}

// Everyone can read these passwords in the documentation and in the code of puara-module
bool has_public_password(const Webserver& server)
{
  const auto& ap_password = server.wifi.wifi_config_ap.ap.password;
  const char* text = reinterpret_cast<const char*>(ap_password);
  const std::string_view password{text, strnlen(text, sizeof(ap_password))};
  return password == "mappings" || password == "password";
}

// Returns an empty text when the device can receive a firmware
std::string_view find_obstacle(const Webserver& server)
{
  if(free_partition() == nullptr)
  {
    return "The partition table of this device has no second partition for the firmware. "
           "Upload a firmware with the partition table of our templates over USB.";
  }
  if(has_public_password(server))
  {
    return "The access point password of this device is a default that everyone can read. "
           "Choose another password on the config page, and reboot the device.";
  }
  if(waits_for_confirmation())
  {
    return "The device started a new firmware a moment ago, and still checks it. Wait 10 "
           "seconds, and load this page again.";
  }
  return {};
}

// Returns an empty text when the firmware is for this device
std::string find_error(const FirmwareStart& start)
{
  if(start.image.magic != ESP_IMAGE_HEADER_MAGIC)
  {
    return "This file is not a firmware. Choose the file firmware.bin of PlatformIO, or the "
           "file that ends with .ino.bin of the Arduino IDE.";
  }
  if(start.image.chip_id != this_chip)
  {
    return std::string{"This firmware is for "} + chip_name(start.image.chip_id)
           + ", and this device has an " + chip_name(this_chip) + ".";
  }
  if(start.app.magic_word != ESP_APP_DESC_MAGIC_WORD)
  {
    return "This file is not an application. Files with \"bootloader\", \"factory\", or "
           "\"merged\" in their name are for uploads over USB.";
  }
  return {};
}

esp_err_t send_text(httpd_req_t* req, const char* status, const std::string& text)
{
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  // The web server reads and discards the rest of the request after ESP_OK, so the browser
  // finishes its upload and shows the answer
  return httpd_resp_sendstr(req, text.c_str());
}

esp_err_t refuse(httpd_req_t* req, const char* status, const std::string& reason)
{
  ESP_LOGE(PUARA_UPDATE_TAG, "Update refused: %s", reason.c_str());
  return send_text(req, status, reason);
}

// Fills the buffer. Returns false when the connection ends or stays silent.
bool receive(httpd_req_t* req, char* buffer, std::size_t size)
{
  int attempts = 0;
  while(size > 0)
  {
    const int received = httpd_req_recv(req, buffer, size);
    if(received == HTTPD_SOCK_ERR_TIMEOUT && ++attempts < max_receive_attempts)
    {
      continue;
    }
    if(received <= 0)
    {
      return false;
    }
    attempts = 0;
    buffer += received;
    size -= received;
  }
  return true;
}

esp_err_t update_get_handler(httpd_req_t* req)
{
  auto& server = *static_cast<Webserver*>(req->user_ctx);
  if(!server.authorize(req))
  {
    return ESP_OK;
  }
  const esp_partition_t* partition = free_partition();
  const std::string_view obstacle = find_obstacle(server);
  char firmware_id[CONFIG_APP_RETRIEVE_LEN_ELF_SHA + 1];
  esp_app_get_elf_sha256(firmware_id, sizeof(firmware_id));

  std::string contents{web_pages::update_html};
  find_and_replace("%CHIP%", chip_name(this_chip), contents);
  find_and_replace("%FIRMWAREID%", firmware_id, contents);
  find_and_replace("%PARTITION%", esp_ota_get_running_partition()->label, contents);
  find_and_replace("%CONFIRMED%", waits_for_confirmation() ? "false" : "true", contents);
  find_and_replace(
      "%MAXSIZE%", std::to_string(partition == nullptr ? 0 : partition->size), contents);
  find_and_replace("%OBSTACLE%", std::string{obstacle}, contents);
  find_and_replace("%DISABLED%", obstacle.empty() ? "" : "disabled", contents);
  return httpd_resp_send(req, contents.data(), contents.size());
}

esp_err_t update_post_handler(httpd_req_t* req)
{
  auto& server = *static_cast<Webserver*>(req->user_ctx);
  if(!server.authorize(req))
  {
    return ESP_OK;
  }
  if(httpd_req_get_hdr_value_len(req, update_header) == 0)
  {
    return refuse(req, "403 Forbidden", std::string{"The request has no "} + update_header + " header.");
  }
  const std::string_view obstacle = find_obstacle(server);
  if(!obstacle.empty())
  {
    return refuse(req, "409 Conflict", std::string{obstacle});
  }
  const esp_partition_t* partition = free_partition();
  if(req->content_len < sizeof(FirmwareStart))
  {
    return refuse(req, "400 Bad Request", "This file is too small for a firmware.");
  }
  if(req->content_len > partition->size)
  {
    return refuse(req, "413 Content Too Large",
                  "This file has " + std::to_string(req->content_len) + " bytes, and the device has space for "
                      + std::to_string(partition->size) + " bytes.");
  }
  const std::unique_ptr<char[]> buffer{new(std::nothrow) char[buffer_size]};
  if(!buffer)
  {
    return refuse(req, "500 Internal Server Error", "The device has no memory left for an update.");
  }

  std::size_t remaining = req->content_len;
  std::size_t block = std::min(remaining, buffer_size);
  if(!receive(req, buffer.get(), block))
  {
    return ESP_FAIL;
  }
  FirmwareStart start;
  std::memcpy(&start, buffer.get(), sizeof(start));
  const std::string error = find_error(start);
  if(!error.empty())
  {
    return refuse(req, "400 Bad Request", error);
  }

  ESP_LOGW(PUARA_UPDATE_TAG, "Receiving a firmware of %u bytes for the partition %s",
           (unsigned)req->content_len, partition->label);
  esp_ota_handle_t update = 0;
  // Without the size of the firmware, esp_ota_write() erases the flash step by step. The
  // erase of a whole partition would stop the sketch for several seconds.
  esp_err_t result = esp_ota_begin(partition, OTA_WITH_SEQUENTIAL_WRITES, &update);
  while(result == ESP_OK)
  {
    result = esp_ota_write(update, buffer.get(), block);
    remaining -= block;
    if(result != ESP_OK || remaining == 0)
    {
      break;
    }
    block = std::min(remaining, buffer_size);
    if(!receive(req, buffer.get(), block))
    {
      ESP_LOGE(PUARA_UPDATE_TAG, "The connection stopped. The device keeps its firmware");
      esp_ota_abort(update);
      return ESP_FAIL;
    }
  }
  if(result != ESP_OK)
  {
    if(update != 0)
    {
      esp_ota_abort(update);
    }
    return refuse(req, "500 Internal Server Error",
                  std::string{"The device could not write the firmware ("} + esp_err_to_name(result) + ").");
  }

  // Reads the firmware again from the flash, and compares its checksum
  result = esp_ota_end(update);
  if(result == ESP_OK)
  {
    result = esp_ota_set_boot_partition(partition);
  }
  if(result == ESP_ERR_OTA_VALIDATE_FAILED)
  {
    return refuse(req, "400 Bad Request", "The firmware is damaged. Build it or download it again.");
  }
  if(result != ESP_OK)
  {
    return refuse(req, "500 Internal Server Error",
                  std::string{"The device could not start the firmware ("} + esp_err_to_name(result) + ").");
  }

  ESP_LOGW(PUARA_UPDATE_TAG, "Update received. Rebooting");
  // The page waits until the device runs from this partition
  const esp_err_t sent = send_text(req, "200 OK", partition->label);
  createTask<&Device::reboot_with_delay>(&server.device, "reboot_with_delay", 2048);
  return sent;
}
}

void add_update_page(Webserver& server)
{
  httpd_uri_t page{};
  page.uri = "/update.html";
  page.user_ctx = &server;
  page.method = HTTP_GET;
  page.handler = update_get_handler;
  httpd_register_uri_handler(server.webserver, &page);
  page.method = HTTP_POST;
  page.handler = update_post_handler;
  httpd_register_uri_handler(server.webserver, &page);
}

void confirm_firmware_later()
{
  if(!waits_for_confirmation())
  {
    return;
  }
  ESP_LOGW(PUARA_UPDATE_TAG, "New firmware. The device accepts it in %d seconds", confirm_delay_ms / 1000);
  xTaskCreate(
      +[](void*) {
        vTaskDelay(pdMS_TO_TICKS(confirm_delay_ms));
        const esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
        if(result == ESP_OK)
        {
          ESP_LOGW(PUARA_UPDATE_TAG, "New firmware accepted");
        }
        else
        {
          ESP_LOGE(PUARA_UPDATE_TAG, "Could not accept the new firmware (%s)", esp_err_to_name(result));
        }
        vTaskDelete(nullptr);
      },
      "puara_confirm", 4096, nullptr, 1, nullptr);
}
}
