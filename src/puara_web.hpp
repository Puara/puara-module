#pragma once
#include <esp_err.h>
#include <esp_http_server.h>

#include <string>
#include <functional>

typedef void* httpd_handle_t;
struct httpd_req;
typedef struct httpd_req httpd_req_t;

namespace PuaraAPI
{
struct DeviceConfiguration;
struct Device;
struct JSONSettings;
struct WiFi;

struct Webserver
{
  DeviceConfiguration& config;
  Device& device;
  JSONSettings& settings;
  WiFi& wifi;

  // The pages ask for the AP password
  bool password_required = false;

  // Adds the page for updates over the network. Puara::allow_web_updates() sets it, and the
  // pages then always ask for the password.
  void (*add_update_page)(Webserver& server) = nullptr;

  // public API
  httpd_handle_t start_webserver();
  void stop_webserver();

  // private API
  // Returns true when the request can continue. Otherwise, the reply asks for the password.
  bool authorize(httpd_req_t* req) const;
  esp_err_t index_get_handler(httpd_req_t* req);
  esp_err_t get_handler(httpd_req_t* req);
  esp_err_t style_get_handler(httpd_req_t* req);
  esp_err_t settings_get_handler(httpd_req_t* req);
  esp_err_t settings_post_handler(httpd_req_t* req);
  esp_err_t scan_get_handler(httpd_req_t* req);
  esp_err_t index_post_handler(httpd_req_t* req);
  std::string prepare_index();

  httpd_uri_t reboot;
  httpd_uri_t index;
  httpd_uri_t style;
  // httpd_uri_t factory;
  httpd_uri_t scan;
  httpd_uri_t indexpost;
  httpd_uri_t settingsget;
  httpd_uri_t settingspost;

  std::string APpasswdVal1;
  std::string APpasswdVal2;

  httpd_handle_t webserver;
  httpd_config_t webserver_config = HTTPD_DEFAULT_CONFIG();
};
}
