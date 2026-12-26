#include "puara_espnow.hpp"

#include "puara_logger.hpp"
#include "puara_utils.hpp"
#include "puara_wifi.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace PuaraAPI
{
namespace
{
// The callbacks of the driver have no user argument
EspNow* instance = nullptr;

// A packet to one device takes longer when the device does not answer, because the radio
// sends it again several times
constexpr TickType_t send_timeout = pdMS_TO_TICKS(200);
constexpr UBaseType_t received_queue_length = 32;
constexpr TickType_t lost_report_interval = pdMS_TO_TICKS(5000);

bool parse_address(const std::string& text, uint8_t (&address)[ESP_NOW_ETH_ALEN])
{
  unsigned int bytes[ESP_NOW_ETH_ALEN];
  int length = 0;
  const int count = std::sscanf(
      text.c_str(), "%2x:%2x:%2x:%2x:%2x:%2x%n", &bytes[0], &bytes[1], &bytes[2], &bytes[3],
      &bytes[4], &bytes[5], &length);
  if(count != ESP_NOW_ETH_ALEN || static_cast<std::size_t>(length) != text.size())
  {
    return false;
  }
  for(int i = 0; i < ESP_NOW_ETH_ALEN; i++)
  {
    address[i] = static_cast<uint8_t>(bytes[i]);
  }
  return true;
}
}

bool EspNow::start(int channel)
{
  if(started)
  {
    ESP_LOGW(PUARA_ESPNOW_TAG, "ESP-NOW already started");
    return true;
  }
  if(!wifi.start_radio(channel))
  {
    return false;
  }
  if(sent == nullptr)
  {
    sent = xSemaphoreCreateBinary();
  }
  esp_err_t err = sent == nullptr ? ESP_ERR_NO_MEM : esp_now_init();
  if(err == ESP_OK)
  {
    instance = this;
    // the first argument of the callback has another type before ESP-IDF 5.5
    err = esp_now_register_send_cb([](const auto*, esp_now_send_status_t status) {
      instance->delivered = status == ESP_NOW_SEND_SUCCESS;
      xSemaphoreGive(instance->sent);
    });
  }
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_ESPNOW_TAG, "Could not start ESP-NOW: %s", esp_err_to_name(err));
    return false;
  }
  started = true;
  if(handler)
  {
    start_receiver();
  }
  std::cout << "ESP-NOW uses the channel " << static_cast<int>(wifi.get_wifi_channel())
            << ". The address of this device is " << wifi.currentSTA_MAC << std::endl;
  return true;
}

bool EspNow::send(const void* data, std::size_t size, const std::string& address)
{
  if(!started)
  {
    // a sketch usually sends in its loop, so report this error once
    if(!not_started_reported.exchange(true))
      ESP_LOGE(PUARA_ESPNOW_TAG, "send: ESP-NOW is not started");
    return false;
  }
  esp_now_peer_info_t peer{};
  if(address.empty())
  {
    std::memset(peer.peer_addr, 0xFF, sizeof(peer.peer_addr));
  }
  else if(!parse_address(address, peer.peer_addr))
  {
    ESP_LOGE(PUARA_ESPNOW_TAG, "send: \"%s\" is not an address such as 24:0a:c4:00:00:01", address.c_str());
    return false;
  }
  // The channel stays 0, which is the current channel of the radio
  peer.ifidx = WIFI_IF_STA;

  std::lock_guard<std::mutex> lock{send_mutex};
  esp_err_t err = esp_now_is_peer_exist(peer.peer_addr) ? ESP_OK : esp_now_add_peer(&peer);
  if(err == ESP_OK)
  {
    // the result of a packet that took longer than the timeout can still be there
    xSemaphoreTake(sent, 0);
    err = esp_now_send(peer.peer_addr, static_cast<const uint8_t*>(data), size);
  }
  if(err != ESP_OK)
  {
    ESP_LOGE(PUARA_ESPNOW_TAG, "send: %s", esp_err_to_name(err));
    return false;
  }
  return xSemaphoreTake(sent, send_timeout) == pdTRUE && delivered;
}

void EspNow::set_handler(std::function<void(const EspNowPacket&)> function)
{
  if(received_queue != nullptr)
  {
    ESP_LOGE(PUARA_ESPNOW_TAG, "The function that receives the packets is already in use");
    return;
  }
  handler = std::move(function);
  if(started && handler)
  {
    start_receiver();
  }
}

void EspNow::start_receiver()
{
  received_queue = xQueueCreate(received_queue_length, sizeof(Received*));
  if(received_queue == nullptr)
  {
    ESP_LOGE(PUARA_ESPNOW_TAG, "Could not create the queue of the received packets");
    return;
  }
  createTask<&EspNow::run_handler>(this, "espnow_receive", 8192);
  esp_now_register_recv_cb([](const esp_now_recv_info_t* info, const uint8_t* data, int size) {
    instance->receive(info, data, size);
  });
}

// The WiFi task calls this function, which must not wait
void EspNow::receive(const esp_now_recv_info_t* info, const uint8_t* data, int size)
{
  auto* packet = static_cast<Received*>(std::malloc(sizeof(Received) + size));
  if(packet == nullptr)
  {
    lost++;
    return;
  }
  std::memcpy(packet->source, info->src_addr, sizeof(packet->source));
  packet->rssi = info->rx_ctrl->rssi;
  packet->size = size;
  std::memcpy(packet->data(), data, size);
  if(xQueueSend(received_queue, &packet, 0) != pdTRUE)
  {
    lost++;
    std::free(packet);
  }
}

void EspNow::run_handler()
{
  TickType_t last_report = xTaskGetTickCount() - lost_report_interval;
  while(true)
  {
    Received* packet = nullptr;
    if(xQueueReceive(received_queue, &packet, portMAX_DELAY) != pdTRUE)
    {
      continue;
    }
    handler({format_mac(packet->source), packet->rssi, packet->data(), packet->size});
    std::free(packet);
    if(lost > 0 && xTaskGetTickCount() - last_report >= lost_report_interval)
    {
      last_report = xTaskGetTickCount();
      ESP_LOGW(PUARA_ESPNOW_TAG, "%u packets lost, because they arrive faster than the sketch handles them", lost.exchange(0));
    }
  }
}
}
