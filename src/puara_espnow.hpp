#pragma once
#include "puara_config.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include <esp_now.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace PuaraAPI
{
struct WiFi;

// Sends and receives packets between ESP32 boards, without a router
struct EspNow
{
  WiFi& wifi;

  // Public API
  bool start(int channel);
  // An empty address sends the packet to every device
  bool send(const void* data, std::size_t size, const std::string& address);
  void set_handler(std::function<void(const EspNowPacket&)> function);

  // Internal API
  struct Received
  {
    uint8_t source[ESP_NOW_ETH_ALEN];
    int rssi;
    std::size_t size;
    // the data comes right after the structure
    uint8_t* data() { return reinterpret_cast<uint8_t*>(this + 1); }
  };
  void start_receiver();
  void receive(const esp_now_recv_info_t* info, const uint8_t* data, int size);
  void run_handler();

  std::atomic<bool> started{false};
  std::atomic<bool> not_started_reported{false};

  // The radio reports the result of a packet before the next one can start
  std::mutex send_mutex;
  SemaphoreHandle_t sent = nullptr;
  std::atomic<bool> delivered{false};

  std::function<void(const EspNowPacket&)> handler;
  // The packets go from the WiFi task to the task that runs the handler through this
  // queue. The receiver of an item frees its memory.
  QueueHandle_t received_queue = nullptr;
  std::atomic<unsigned> lost{0};
};
}
