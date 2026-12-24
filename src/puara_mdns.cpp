#include "puara_mdns.hpp"
#include "puara_config.hpp"
#include "puara_logger.hpp"

#include <mdns.h>


namespace PuaraAPI
{
bool MDNSService::start(std::string_view device_name, std::string_view instance_name)
{
  // initialize mDNS service
  esp_err_t err = mdns_init();
  if(err)
  {
    ESP_LOGE(PUARA_MDNS_TAG,"MDNS Init failed. Error code %d ", err);
    return false;
  }
  // set hostname
  ESP_ERROR_CHECK(mdns_hostname_set(device_name.data()));
  // set default instance
  ESP_ERROR_CHECK(mdns_instance_name_set(instance_name.data()));
  // service browsers (Bonjour, Avahi) list the web server under the instance name
  err = mdns_service_add(nullptr, "_http", "_tcp", webserver_port, nullptr, 0);
  if(err)
  {
    ESP_LOGW(PUARA_MDNS_TAG,"MDNS could not advertise the web server: %s", esp_err_to_name(err));
  }
  ESP_LOGI(PUARA_MDNS_TAG,"MDNS Init completed. Device name: %s", device_name.data());
  return true;
}
}
