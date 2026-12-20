// make sure to **always** include puara_logger.hpp before puara_filesystem because somewhere deep inside the dependency chain (esp32_hal.h)
// the local log level #define overrides our define.
#include "puara_logger.hpp"
// puara_filesystem.hpp pulls in the Arduino headers, which must come before
// esp_http_server.h (included by puara_web.hpp). lwIP defines INADDR_NONE as a macro,
// and with Arduino core 4.0 that macro breaks the declaration of the Arduino
// INADDR_NONE constant.
#include "puara_filesystem.hpp"

#include "puara_web.hpp"

#include "puara_config.hpp"
#include "puara_device.hpp"

#include "puara_utils.hpp"
#include "puara_wifi.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <istream>
#include <string_view>
#include <utility>
namespace PuaraAPI
{
namespace
{
// Fields of the configuration form (data/index.html)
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
}

httpd_handle_t Webserver::start_webserver()
{
  if(!wifi.ApStarted)
  {
    ESP_LOGE(PUARA_WEB_TAG,"Start_webserver: Cannot start webserver: AP and STA not initializated");
    return NULL;
  }
  this->webserver = NULL;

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

  // this->update.uri = "/update.html";
  // this->update.method    = HTTP_GET;
  // this->update.handler   = get_handler;
  // this->update.user_ctx  = (char*)"update.html";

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
    // httpd_register_uri_handler(webserver, &this->update);
    httpd_register_uri_handler(webserver, &this->settingsget);
    httpd_register_uri_handler(webserver, &this->settingspost);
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
  ESP_LOGI(PUARA_WEB_TAG,"http : Reading index file");
  std::string contents = fs.read_file("/index.html");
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
  find_and_replace("%CURRENTSSID%", htmlEscape(wifi.currentSSID), contents);
  find_and_replace("%CURRENTPSK%", htmlEscape(config.wifiPSK), contents);
  checkmark("%CURRENTPERSISTENT%", config.persistentAP, contents);
  find_and_replace("%DEVICENAME%", htmlEscape(config.device), contents);
  find_and_replace("%CURRENTSSID2%", htmlEscape(config.wifiSSID), contents);
  find_and_replace("%CURRENTIP%", wifi.currentSTA_IP, contents);
  find_and_replace("%CURRENTAPIP%", wifi.currentAP_IP, contents);
  find_and_replace("%CURRENTSTAMAC%", wifi.currentSTA_MAC, contents);
  find_and_replace("%CURRENTAPMAC%", wifi.currentAP_MAC, contents);
  std::ostringstream tempBuf;
  tempBuf << std::setfill('0') << std::setw(3) << std::hex << config.id;
  find_and_replace("%MODULEID%", tempBuf.str(), contents);
  find_and_replace("%MODULEAUTH%", htmlEscape(config.author), contents);
  find_and_replace("%MODULEINST%", htmlEscape(config.institution), contents);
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
  ESP_LOGI(PUARA_WEB_TAG,"http : Reading settings file");
  std::string contents = fs.read_file("/settings.html");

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
  char buf[200];

  int api_return, remaining = req->content_len;

  while(remaining > 0)
  {
    /* Read the data for the request */
    if((api_return = httpd_req_recv(req, buf, std::min(remaining, (int)sizeof(buf))))
       <= 0)
    {
      if(api_return == HTTPD_SOCK_ERR_TIMEOUT)
      {
        /* Retry receiving if timeout occurred */
        continue;
      }
      return ESP_FAIL;
    }
    std::string str_buf{buf};
    std::string str_token;
    std::string field;
    size_t pos = 0;
    size_t field_pos = 0;
    std::string delimiter = "&";
    std::string field_delimiter = "=";
    // adding delimiter to process last variable in the loop
    str_buf.append(delimiter);

    ESP_LOGD(PUARA_WEB_TAG,"Settings stored:");
    while((pos = str_buf.find(delimiter)) != std::string::npos)
    {
      str_token = str_buf.substr(0, pos);
      field_pos = str_buf.find(field_delimiter);
      field = str_token.substr(0, field_pos);
      str_token.erase(0, field_pos + field_delimiter.length());

      // Decode the field name (key) to handle spaces/special chars
      field = urlDecode(field);
      ESP_LOGD(PUARA_WEB_TAG, "%s", field.c_str());

      // Change the value in the backend
      settings.update_variable_from_string(field, str_token);

      ESP_LOGD(PUARA_WEB_TAG, "%s", str_token.c_str());
      str_buf.erase(0, pos + delimiter.length());
    }
    ESP_LOGD(PUARA_WEB_TAG,"");
    remaining -= api_return;
  }

  settings.write_settings_json();
  ESP_LOGI(PUARA_WEB_TAG,"http : Reading saved.html file");
  std::string contents = fs.read_file("/saved.html");
  httpd_resp_sendstr(req, contents.c_str());

  return ESP_OK;
}

esp_err_t Webserver::get_handler(httpd_req_t* req)
{
  const char* resp_str = (const char*)req->user_ctx;
  std::string requested_path = std::string{resp_str};
  ESP_LOGI(PUARA_WEB_TAG,"http : Reading requested file %s", requested_path.c_str());
  std::string contents = fs.read_file(requested_path);
  httpd_resp_sendstr(req, contents.c_str());

  return ESP_OK;
}

esp_err_t Webserver::style_get_handler(httpd_req_t* req)
{
  const char* resp_str = (const char*)req->user_ctx;
  std::string requested_path = std::string{resp_str};
  ESP_LOGI(PUARA_WEB_TAG,"http : Reading style.css file");
  std::string contents = fs.read_file(requested_path);
  httpd_resp_set_type(req, "text/css");
  httpd_resp_sendstr(req, contents.c_str());

  return ESP_OK;
}

esp_err_t Webserver::scan_get_handler(httpd_req_t* req)
{
  const char* resp_str = (const char*)req->user_ctx;
  std::string requested_path = std::string{resp_str};
  ESP_LOGI(PUARA_WEB_TAG,"http : Reading scan.html file");
  std::string contents = fs.read_file(requested_path);
  wifi.wifi_scan();
  std::string networks;
  for(const auto& network : wifi.scan_results)
  {
    if(network.ssid.empty())
    {
      continue;
    }
    // The <br> keeps one network per line on pages that use an older style.css.
    networks += "<a class=\"network\" href=\"/\"><span class=\"ssid\">"
                + htmlEscape(network.ssid) + "</span> <span class=\"meta\">(RSSI "
                + std::to_string(network.rssi) + " dBm, channel "
                + std::to_string(network.channel) + ")</span></a><br>";
  }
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
  char buf[200];
  bool ret_flag = false;

  int api_return, remaining = req->content_len;

  while(remaining > 0)
  {
    /* Read the data for the request */
    if((api_return = httpd_req_recv(req, buf, std::min(remaining, (int)sizeof(buf))))
       <= 0)
    {
      if(api_return == HTTPD_SOCK_ERR_TIMEOUT)
      {
        /* Retry receiving if timeout occurred */
        continue;
      }
      return ESP_FAIL;
    }

    std::string str_buf{buf};
    std::string str_token;
    std::string field;
    size_t pos = 0;
    size_t field_pos = 0;
    std::string delimiter = "&";
    std::string field_delimiter = "=";
    // adding delimiter to process last variable in the loop
    str_buf.append(delimiter);
    bool checkbox_persistentAP = false;

    while((pos = str_buf.find(delimiter)) != std::string::npos)
    {
      str_token = str_buf.substr(0, pos);
      field_pos = str_buf.find(field_delimiter);
      field = str_token.substr(0, field_pos);
      str_token.erase(0, field_pos + field_delimiter.length());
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
      str_buf.erase(0, pos + delimiter.length());
    }

    // processing some post info
    if(APpasswdVal1 == APpasswdVal2 && !APpasswdVal1.empty()
       && APpasswdVal1.length() > 7)
    {
      config.APpasswd = APpasswdVal1;
      ESP_LOGI(PUARA_WEB_TAG,"Puara password changed!");
    }
    else
    {
      ESP_LOGW(PUARA_WEB_TAG,"Puara password doesn't match or shorter than 8 characteres. Passwork not changed.");
    }
    config.persistentAP = checkbox_persistentAP;
    APpasswdVal1.clear();
    APpasswdVal2.clear();
    remaining -= api_return;
  }

  if(ret_flag)
  {
    ESP_LOGI(PUARA_WEB_TAG,"http : Reading reboot.html file");
    std::string contents = fs.read_file("/reboot.html");
    httpd_resp_sendstr(req, contents.c_str());
    ESP_LOGI(PUARA_WEB_TAG,"Rebooting...");
    createTask<&Device::reboot_with_delay>(&device, "reboot_with_delay", 1024);
  }
  else
  {
    settings.write_config_json();
    ESP_LOGI(PUARA_WEB_TAG,"http : Reading saved.html file");
    std::string contents = fs.read_file("/saved.html");
    httpd_resp_sendstr(req, contents.c_str());
  }

  return ESP_OK;
}
}
