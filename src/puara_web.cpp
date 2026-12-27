// puara_logger.hpp defines LOG_LOCAL_LEVEL, so it comes before any header that includes
// esp_log.h.
#include "puara_logger.hpp"
#include "puara_settings.hpp"

#include "puara_web.hpp"
#include "puara_web_pages.hpp"

#include "puara_config.hpp"
#include "puara_device.hpp"

#include "puara_utils.hpp"
#include "puara_wifi.hpp"

#include <mbedtls/base64.h>
#include <strings.h>

#include <cstring>
#include <new>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>
namespace PuaraAPI
{
namespace
{
// Fields of the configuration form (web/index.html)
enum class ConfigField
{
  SSID,
  APpasswd,
  APpasswdValidate,
  password,
  reboot,
  persistentAP,
  unknown
};

ConfigField config_field_from_name(std::string_view name)
{
  static constexpr std::pair<std::string_view, ConfigField> fields[] = {
      {"SSID", ConfigField::SSID},
      {"APpasswd", ConfigField::APpasswd},
      {"APpasswdValidate", ConfigField::APpasswdValidate},
      {"password", ConfigField::password},
      {"reboot", ConfigField::reboot},
      {"persistentAP", ConfigField::persistentAP},
  };
  for(const auto& [field_name, field] : fields)
  {
    if(field_name == name)
    {
      return field;
    }
  }
  return ConfigField::unknown;
}

// Part of the config page of a device that accepts updates over the network
constexpr const char* update_section = R"(<h2>Firmware</h2>
        <div class="actions">
            <a class="button" href="/update.html">Update the firmware</a>
        </div>
)";

// The settings form of a device at the limit of the "puara" partition (about 29 KB of
// settings, see puara_settings.hpp) stays below this size, unless many characters of the
// values need URL encoding.
constexpr std::size_t max_form_body = 32768;

// Reads the whole body of a form submission. On failure, the caller returns ESP_FAIL,
// which closes the connection.
bool read_form_body(httpd_req_t* req, std::string& body)
{
  if(req->content_len > max_form_body)
  {
    ESP_LOGE(PUARA_WEB_TAG,"http : form body of %u bytes is larger than %u bytes", (unsigned)req->content_len, (unsigned)max_form_body);
    httpd_resp_send_err(req, HTTPD_413_CONTENT_TOO_LARGE, "Form too large");
    return false;
  }
  try
  {
    body.resize(req->content_len);
  }
  catch(const std::bad_alloc&)
  {
    ESP_LOGE(PUARA_WEB_TAG,"http : no memory for a form body of %u bytes", (unsigned)req->content_len);
    httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Out of memory");
    return false;
  }
  std::size_t received = 0;
  while(received < body.size())
  {
    const int api_return = httpd_req_recv(req, body.data() + received, body.size() - received);
    if(api_return == HTTPD_SOCK_ERR_TIMEOUT)
    {
      /* Retry receiving if timeout occurred */
      continue;
    }
    if(api_return <= 0)
    {
      return false;
    }
    received += api_return;
  }
  return true;
}

// The password of an "Authorization: Basic" header, which holds user:password in base64
std::optional<std::string> request_password(httpd_req_t* req)
{
  static constexpr const char* header_name = "Authorization";
  static constexpr std::string_view scheme = "Basic ";

  std::string header(httpd_req_get_hdr_value_len(req, header_name), '\0');
  if(header.size() <= scheme.size()
     || httpd_req_get_hdr_value_str(req, header_name, header.data(), header.size() + 1) != ESP_OK
     || strncasecmp(header.c_str(), scheme.data(), scheme.size()) != 0)
  {
    return std::nullopt;
  }

  std::string credentials(header.size(), '\0');
  std::size_t length = 0;
  if(mbedtls_base64_decode(
         reinterpret_cast<unsigned char*>(credentials.data()), credentials.size(), &length,
         reinterpret_cast<const unsigned char*>(header.data()) + scheme.size(),
         header.size() - scheme.size())
     != 0)
  {
    return std::nullopt;
  }
  credentials.resize(length);

  const std::size_t colon = credentials.find(':');
  if(colon == std::string::npos)
  {
    return std::nullopt;
  }
  return credentials.substr(colon + 1);
}

// The pages live in flash, so the web server sends them without a copy
esp_err_t send_page(httpd_req_t* req, std::string_view page)
{
  return httpd_resp_send(req, page.data(), page.size());
}
}

bool Webserver::authorize(httpd_req_t* req) const
{
  if(!password_required)
  {
    return true;
  }
  // config.APpasswd can hold a new password that the AP uses only after a reboot, so the
  // pages compare with the password of the running AP
  const auto& ap_password = wifi.wifi_config_ap.ap.password;
  const char* expected = reinterpret_cast<const char*>(ap_password);
  if(request_password(req) == std::string_view{expected, strnlen(expected, sizeof(ap_password))})
  {
    return true;
  }
  httpd_resp_set_status(req, "401 Unauthorized");
  httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"Puara\", charset=\"UTF-8\"");
  httpd_resp_set_type(req, "text/plain");
  httpd_resp_sendstr(req, "Type the access point password of the device, with any user name.");
  return false;
}

httpd_handle_t Webserver::start_webserver()
{
  if(!wifi.ApStarted)
  {
    ESP_LOGE(PUARA_WEB_TAG,"Start_webserver: Cannot start webserver: AP and STA not initializated");
    return NULL;
  }
  this->webserver = NULL;
  // Without a password on every page, anyone could change the password and then send a firmware
  if(add_update_page != nullptr)
  {
    password_required = true;
  }

  this->webserver_config.task_priority = tskIDLE_PRIORITY + 5;
  this->webserver_config.stack_size = 8192;
  this->webserver_config.core_id = tskNO_AFFINITY;
  this->webserver_config.server_port = webserver_port;
  this->webserver_config.ctrl_port = 32768;
  this->webserver_config.max_open_sockets = 7;
  this->webserver_config.max_uri_handlers = 9;
  this->webserver_config.max_resp_headers = 9;
  this->webserver_config.backlog_conn = 5;
  this->webserver_config.lru_purge_enable = true;
  this->webserver_config.recv_wait_timeout = 5;
  this->webserver_config.send_wait_timeout = 5;
  this->webserver_config.global_user_ctx = NULL;
  this->webserver_config.global_user_ctx_free_fn = NULL;
  this->webserver_config.global_transport_ctx = NULL;
  this->webserver_config.global_transport_ctx_free_fn = NULL;
  this->webserver_config.open_fn = NULL;
  this->webserver_config.close_fn = NULL;
  this->webserver_config.uri_match_fn = NULL;

#define make_http_func(func_name, url)                  \
  +[](httpd_req_t* req) -> esp_err_t {                  \
    auto self = static_cast<Webserver*>(req->user_ctx); \
    req->user_ctx = (char*)url;                         \
    if(!self->authorize(req))                           \
      return ESP_OK;                                    \
    return self->func_name(req);                        \
  }
  this->index.uri = "/";
  this->index.method = HTTP_GET;
  this->index.handler = make_http_func(index_get_handler, "/index.html");
  this->index.user_ctx = this;

  this->indexpost.uri = "/";
  this->indexpost.method = HTTP_POST;
  this->indexpost.handler = make_http_func(index_post_handler, "/index.html");
  this->indexpost.user_ctx = this;

  this->style.uri = "/style.css";
  this->style.method = HTTP_GET;
  this->style.handler = make_http_func(style_get_handler, "/style.css");
  this->style.user_ctx = this;

  // this->factory.uri = "/factory.html";
  // this->factory.method    = HTTP_GET;
  // this->factory.handler   = get_handler;
  // this->factory.user_ctx  = (char*)"factory.html";

  this->reboot.uri = "/reboot.html";
  this->reboot.method = HTTP_GET;
  this->reboot.handler = make_http_func(get_handler, "/reboot.html");
  this->reboot.user_ctx = this;

  this->scan.uri = "/scan.html";
  this->scan.method = HTTP_GET;
  this->scan.handler = make_http_func(scan_get_handler, "/scan.html");
  this->scan.user_ctx = this;

  this->settingsget.uri = "/settings.html";
  this->settingsget.method = HTTP_GET;
  this->settingsget.handler
      = make_http_func(settings_get_handler, "/settings.html");
  this->settingsget.user_ctx = this;

  this->settingspost.uri = "/settings.html";
  this->settingspost.method = HTTP_POST;
  this->settingspost.handler
      = make_http_func(settings_post_handler, "/settings.html");
  this->settingspost.user_ctx = this;

  // Start the httpd server
  ESP_LOGI(PUARA_WEB_TAG,"webserver: Starting server on port: %d", webserver_config.server_port);
  auto error_code = httpd_start(&webserver, &webserver_config);
  if(error_code == ESP_OK)
  {
    // Set URI handlers
    ESP_LOGI(PUARA_WEB_TAG,"webserver: Registering URI handlers");
    httpd_register_uri_handler(webserver, &this->index);
    httpd_register_uri_handler(webserver, &this->indexpost);
    httpd_register_uri_handler(webserver, &this->style);
    httpd_register_uri_handler(webserver, &this->scan);
    // httpd_register_uri_handler(webserver, &this->factory);
    httpd_register_uri_handler(webserver, &this->reboot);
    httpd_register_uri_handler(webserver, &this->settingsget);
    httpd_register_uri_handler(webserver, &this->settingspost);
    if(add_update_page != nullptr)
    {
      add_update_page(*this);
    }
    return webserver;
  }

  ESP_LOGE(PUARA_WEB_TAG,"webserver: Error starting server! Error code %d", error_code);
  return NULL;
}

void Webserver::stop_webserver()
{
  // Stop the httpd server
  httpd_stop(webserver);
}

std::string Webserver::prepare_index()
{
  std::string contents{web_pages::index_html};
  // Put the module info on the HTML before send response
  find_and_replace("%DMINAME%", htmlEscape(config.dmiName), contents);
  if(wifi.StaIsConnected)
  {
    find_and_replace(
        "%STATUS%",
        "<span class=\"dot on\"></span>Connected to <strong>"
            + htmlEscape(config.wifiSSID) + "</strong>",
        contents);
  }
  else
  {
    find_and_replace(
        "%STATUS%", "<span class=\"dot\"></span>Not connected to a network", contents);
  }
  find_and_replace("%CURRENTSSID%", htmlEscape(wifi.get_currentSSID()), contents);
  find_and_replace("%CURRENTPSK%", htmlEscape(config.wifiPSK), contents);
  checkmark("%CURRENTPERSISTENT%", config.persistentAP, contents);
  find_and_replace("%DEVICENAME%", htmlEscape(config.device), contents);
  find_and_replace("%CURRENTSSID2%", htmlEscape(config.wifiSSID), contents);
  find_and_replace("%CURRENTIP%", wifi.get_currentSTA_IP(), contents);
  find_and_replace("%CURRENTAPIP%", wifi.currentAP_IP, contents);
  find_and_replace("%CURRENTSTAMAC%", wifi.currentSTA_MAC, contents);
  find_and_replace("%CURRENTAPMAC%", wifi.currentAP_MAC, contents);
  char module_id[16];
  snprintf(module_id, sizeof(module_id), "%03x", config.id);
  find_and_replace("%MODULEID%", module_id, contents);
  find_and_replace("%MODULEAUTH%", htmlEscape(config.author), contents);
  find_and_replace("%MODULEINST%", htmlEscape(config.institution), contents);
  find_and_replace("%UPDATE%", add_update_page == nullptr ? "" : update_section, contents);
  // Pages written for older versions (such as the template data folders) may still
  // show the firmware version, which no longer exists.
  find_and_replace("%MODULEVER%", "", contents);

  return contents;
}

esp_err_t Webserver::index_get_handler(httpd_req_t* req)
{
  std::string prepared_index = prepare_index();
  httpd_resp_sendstr(req, prepared_index.c_str());

  return ESP_OK;
}

esp_err_t Webserver::settings_get_handler(httpd_req_t* req)
{
  std::string contents{web_pages::settings_html};

  ESP_LOGI(PUARA_WEB_TAG,"settings_get_handler: Adding variables to HTML");
  std::string settings;
  for(const auto& it : this->settings.variables)
  {
    std::string chunk;
    if(it.type == "text")
    {
      chunk =
          "<div class=\"row\"><div class=\"col-25\"><label "
          "for=\"%PARAMETER%\">%PARAMETER%</label></div><div class=\"col-75\"><input "
          "type=\"text\" "
          "id=\"%PARAMETER%\" name=\"%PARAMETER%\" "
          "value=\"%PARAMETERVALUE%\"></div></div>";
      find_and_replace("%PARAMETERVALUE%", htmlEscape(it.textValue), chunk);
      find_and_replace("%PARAMETER%", htmlEscape(it.name), chunk);
    }
    else if(it.type == "number")
    {
      // 1. Updated HTML: Changed step="0.000001" to step="any"
      chunk =
          "<div class=\"row\"><div class=\"col-25\"><label "
          "for=\"%PARAMETER%\">%PARAMETER%</label></div><div class=\"col-75\"><input "
          "type=\"number\" step=\"any\" id=\"%PARAMETER%\" name=\"%PARAMETER%\" "
          "value=\"%PARAMETERVALUE%\"></div></div>";

      // 2. Format the number manually
      char numBuffer[32]; // Buffer large enough for double precision
      // Print with high precision (e.g., 10 decimal places)
      snprintf(numBuffer, sizeof(numBuffer), "%.10f", it.numberValue);

      std::string valStr = numBuffer;

      // 3. Remove trailing zeros
      // Find the last character that is NOT a '0' and erase everything after it
      valStr.erase(valStr.find_last_not_of('0') + 1, std::string::npos);

      // 4. Remove trailing decimal point if it exists
      // If the result is "15." (integer), remove the dot to make it "15"
      if (valStr.back() == '.') {
        valStr.pop_back();
      }

      // 5. Pass the formatted string, not the raw number
      find_and_replace("%PARAMETERVALUE%", valStr, chunk);
      find_and_replace("%PARAMETER%", htmlEscape(it.name), chunk);
    }
    settings.append(chunk);
  }
  find_and_replace("%DATAFROMMODULE%", settings, contents);
  httpd_resp_sendstr(req, contents.c_str());

  return ESP_OK;
}

esp_err_t Webserver::settings_post_handler(httpd_req_t* req)
{
  std::string body;
  if(!read_form_body(req, body))
  {
    return ESP_FAIL;
  }

  ESP_LOGD(PUARA_WEB_TAG,"Settings stored:");
  for(const auto& [name, value] : parseFormBody(body))
  {
    // Decode the field name (key) to handle spaces/special chars
    const std::string field = urlDecode(name);
    ESP_LOGD(PUARA_WEB_TAG, "%s", field.c_str());

    // Change the value in the backend
    settings.update_variable_from_string(field, value);

    ESP_LOGD(PUARA_WEB_TAG, "%s", value.c_str());
  }
  ESP_LOGD(PUARA_WEB_TAG,"");

  settings.write_settings_json();
  send_page(req, web_pages::saved_html);

  return ESP_OK;
}

esp_err_t Webserver::get_handler(httpd_req_t* req)
{
  const std::string_view page = web_pages::find(static_cast<const char*>(req->user_ctx));
  if(page.empty())
  {
    return httpd_resp_send_404(req);
  }
  return send_page(req, page);
}

esp_err_t Webserver::style_get_handler(httpd_req_t* req)
{
  httpd_resp_set_type(req, "text/css");
  return send_page(req, web_pages::style_css);
}

esp_err_t Webserver::scan_get_handler(httpd_req_t* req)
{
  std::string contents{web_pages::scan_html};
  std::unique_lock<std::mutex> scan_lock{wifi.scan_mutex};
  wifi.wifi_scan();
  std::string networks;
  for(const auto& network : wifi.scan_results)
  {
    if(network.ssid.empty())
    {
      continue;
    }
    networks += "<a class=\"network\" href=\"/\"><span class=\"ssid\">"
                + htmlEscape(network.ssid) + "</span> <span class=\"meta\">(RSSI "
                + std::to_string(network.rssi) + " dBm, channel "
                + std::to_string(network.channel) + ")</span></a>";
  }
  scan_lock.unlock();
  if(networks.empty())
  {
    networks = "<p>No network found.</p>";
  }
  find_and_replace("%SSIDS%", networks, contents);
  httpd_resp_sendstr(req, contents.c_str());

  return ESP_OK;
}

esp_err_t Webserver::index_post_handler(httpd_req_t* req)
{
  bool ret_flag = false;

  std::string body;
  if(!read_form_body(req, body))
  {
    return ESP_FAIL;
  }
  bool checkbox_persistentAP = false;

  for(const auto& [field, str_token] : parseFormBody(body))
  {
    switch(config_field_from_name(field))
    {
      case ConfigField::SSID:
        ESP_LOGI(PUARA_WEB_TAG,"SSID: %s", str_token.c_str());
        if(!str_token.empty())
        {
          config.wifiSSID = urlDecode(str_token);
        }
        else
        {
          ESP_LOGW(PUARA_WEB_TAG,"SSID empty! Keeping the stored value");
        }
        break;
      case ConfigField::APpasswd:
        ESP_LOGI(PUARA_WEB_TAG,"APpasswd: %s", str_token.c_str());
        if(!str_token.empty())
        {
          this->APpasswdVal1 = urlDecode(str_token);
        }
        else
        {
          ESP_LOGW(PUARA_WEB_TAG,"APpasswd empty! Keeping the stored value");
          this->APpasswdVal1.clear();
        }
        break;
      case ConfigField::APpasswdValidate:
        ESP_LOGI(PUARA_WEB_TAG,"APpasswdValidate: %s", str_token.c_str());
        if(!str_token.empty())
        {
          this->APpasswdVal2 = urlDecode(str_token);
        }
        else
        {
          ESP_LOGW(PUARA_WEB_TAG,"APpasswdValidate empty! Keeping the stored value");
          this->APpasswdVal2.clear();
        }
        break;
      case ConfigField::password:
        ESP_LOGI(PUARA_WEB_TAG,"password: %s", str_token.c_str());
        if(!str_token.empty())
        {
          config.wifiPSK = urlDecode(str_token);
        }
        else
        {
          ESP_LOGW(PUARA_WEB_TAG,"password empty! Keeping the stored value");
        }
        break;
      case ConfigField::reboot:
        ESP_LOGI(PUARA_WEB_TAG,"Rebooting");
        ret_flag = true;
        break;
      case ConfigField::persistentAP:
        ESP_LOGI(PUARA_WEB_TAG,"persistentAP: %s", str_token.c_str());
        checkbox_persistentAP = true;
        break;
      case ConfigField::unknown:
        ESP_LOGE(PUARA_WEB_TAG,"Error, no match for config field to store received data: %s", field.c_str());
        break;
    }
  }

  // processing some post info
  if(APpasswdVal1 == APpasswdVal2 && is_valid_ap_password(APpasswdVal1))
  {
    config.APpasswd = APpasswdVal1;
    ESP_LOGI(PUARA_WEB_TAG,"Puara password changed!");
  }
  else
  {
    ESP_LOGW(PUARA_WEB_TAG,"Puara password doesn't match or does not have 8 to 63 characters. Password not changed.");
  }
  config.persistentAP = checkbox_persistentAP;
  APpasswdVal1.clear();
  APpasswdVal2.clear();

  if(ret_flag)
  {
    send_page(req, web_pages::reboot_html);
    ESP_LOGI(PUARA_WEB_TAG,"Rebooting...");
    createTask<&Device::reboot_with_delay>(&device, "reboot_with_delay", 1024);
  }
  else
  {
    settings.write_config_json();
    send_page(req, web_pages::saved_html);
  }

  return ESP_OK;
}
}
