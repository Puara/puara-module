#include "puara_ble.hpp"

#include "puara_control.hpp"
#include "puara_logger.hpp"
#include "puara_utils.hpp"

#include <sdkconfig.h>

#if CONFIG_BT_ENABLED && __has_include(<NimBLEDevice.h>)
#define PUARA_HAS_BLUETOOTH 1
#include <NimBLEDevice.h>
#else
#define PUARA_HAS_BLUETOOTH 0
#endif

#include <algorithm>
#include <cstdio>

namespace PuaraAPI
{
void Bluetooth::set_midi_handler(std::function<void(const MidiMessage&)> function)
{
  if(midi_queue != nullptr)
  {
    ESP_LOGE(PUARA_BLUETOOTH_TAG, "The function that receives the MIDI messages is already in use");
    return;
  }
  midi_handler = std::move(function);
  midi_queue = xQueueCreate(64, sizeof(MidiMessage));
  if(midi_queue == nullptr)
  {
    ESP_LOGE(PUARA_BLUETOOTH_TAG, "Could not create the queue of the MIDI messages");
    return;
  }
  createTask<&Bluetooth::run_midi_handler>(this, "ble_midi", 8192);
}

void Bluetooth::run_midi_handler()
{
  MidiMessage message;
  while(true)
  {
    if(xQueueReceive(midi_queue, &message, portMAX_DELAY) == pdTRUE)
    {
      midi_handler(message);
    }
  }
}

void Bluetooth::send_serial_data(std::string_view data)
{
  if(serial_connection >= 0)
  {
    stream.send_text(data);
  }
}

bool Bluetooth::send_osc_packet(std::string_view packet)
{
  return serial_connection >= 0 && stream.send_osc_packet(packet);
}

#if PUARA_HAS_BLUETOOTH
namespace
{
constexpr const char* midi_service_uuid = "03B80E5A-EDE8-4B33-A751-6CE34EC4C700";
constexpr const char* midi_characteristic_uuid = "7772E5DB-3868-4112-A1A9-F2669D106BF3";
// Nordic UART Service, the usual serial port of Bluetooth Low Energy
constexpr const char* serial_service_uuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char* serial_receive_uuid = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char* serial_send_uuid = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

// Time between two exchanges with a connected device, in units of 1.25 ms. MIDI over
// Bluetooth needs 15 ms or less.
constexpr uint16_t connection_interval = 12;
// Lost connections end after this time, in units of 10 ms
constexpr uint16_t connection_timeout = 400;
// A packet waits for this time when the radio did not send the previous ones yet
constexpr TickType_t midi_send_timeout = pdMS_TO_TICKS(50);
constexpr TickType_t serial_send_timeout = pdMS_TO_TICKS(500);

Bluetooth* instance = nullptr;
NimBLECharacteristic* midi_characteristic = nullptr;
NimBLECharacteristic* serial_characteristic = nullptr;

bool notify(NimBLECharacteristic* characteristic, uint16_t connection, const uint8_t* data, std::size_t size, TickType_t timeout)
{
  const TickType_t start = xTaskGetTickCount();
  while(!characteristic->notify(data, size, connection))
  {
    const bool connected = ble_gap_conn_find(connection, nullptr) == 0;
    if(!connected || xTaskGetTickCount() - start >= timeout)
    {
      return false;
    }
    vTaskDelay(1);
  }
  return true;
}

// Call it when the other device asks for the data. The connection is then complete, and its
// encryption cannot collide with this request.
void request_fast_connection(const NimBLEConnInfo& connection)
{
  NimBLEDevice::getServer()->updateConnParams(
      connection.getConnHandle(), connection_interval, connection_interval, 0, connection_timeout);
}

struct ServerCallbacks : NimBLEServerCallbacks
{
  void onConnect(NimBLEServer* server, NimBLEConnInfo& connection) override
  {
    // another device can connect at the same time, for example a computer next to a tablet
    if(server->getConnectedCount() < CONFIG_BT_NIMBLE_MAX_CONNECTIONS)
    {
      NimBLEDevice::startAdvertising();
    }
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo& connection, int) override
  {
    instance->forget_connection(connection.getConnHandle());
    NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(NimBLEConnInfo& connection) override
  {
    if(connection.isAuthenticated() && instance->serial_subscriber == connection.getConnHandle())
    {
      instance->serial_connection = connection.getConnHandle();
      request_fast_connection(connection);
    }
  }
};

struct MidiCallbacks : NimBLECharacteristicCallbacks
{
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override
  {
    const NimBLEAttValue value = characteristic->getValue();
    instance->receive_midi(value.data(), value.size());
  }
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& connection, uint16_t subscription) override
  {
    std::lock_guard<std::mutex> lock{instance->midi_mutex};
    auto& connections = instance->midi_connections;
    std::erase(connections, connection.getConnHandle());
    if(subscription != 0)
    {
      connections.push_back(connection.getConnHandle());
      request_fast_connection(connection);
    }
  }
};

struct SerialCallbacks : NimBLECharacteristicCallbacks
{
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo& connection) override
  {
    // the characteristic accepts data only from a computer that knows the passkey
    const NimBLEAttValue value = characteristic->getValue();
    instance->receive_serial(connection.getConnHandle(), value.data(), value.size());
  }
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& connection, uint16_t subscription) override
  {
    if(subscription == 0)
    {
      return;
    }
    instance->serial_subscriber = connection.getConnHandle();
    if(connection.isAuthenticated())
    {
      instance->serial_connection = connection.getConnHandle();
      request_fast_connection(connection);
    }
    else
    {
      // the computer asks the user for the passkey
      NimBLEDevice::startSecurity(connection.getConnHandle());
    }
  }
};
}

bool Bluetooth::start_device()
{
  if(instance != nullptr)
  {
    return true;
  }
  if(!NimBLEDevice::init(config.dmiName))
  {
    ESP_LOGE(PUARA_BLUETOOTH_TAG, "Could not start the Bluetooth");
    return false;
  }
  instance = this;
  // The MIDI port accepts any device. start_serial() asks for a passkey.
  NimBLEDevice::setSecurityAuth(true, false, true);
  NimBLEDevice::createServer()->setCallbacks(new ServerCallbacks);
  return true;
}

// Publishes the services, and shows the device to the computers around
bool Bluetooth::start_services()
{
  NimBLEServer* server = NimBLEDevice::getServer();
  // the services cannot change while a device is connected
  for(int i = 0; i < 100 && server->getConnectedCount() > 0; i++)
  {
    for(const uint16_t connection : server->getPeerDevices())
    {
      server->disconnect(connection);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  if(!server->start())
  {
    ESP_LOGE(PUARA_BLUETOOTH_TAG, "Could not start the Bluetooth services");
    return false;
  }

  // One packet has 31 bytes, so the first one holds a service and the second one the name.
  // The MIDI programs look for the MIDI service, so it comes first.
  NimBLEAdvertisementData data;
  data.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  data.addServiceUUID(midi_started ? midi_service_uuid : serial_service_uuid);
  NimBLEAdvertisementData response;
  static constexpr std::size_t max_name = 29;
  if(config.dmiName.size() <= max_name)
    response.setName(config.dmiName);
  else
    response.setShortName(config.dmiName.substr(0, max_name));

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->enableScanResponse(true);
  advertising->setAdvertisementData(data);
  advertising->setScanResponseData(response);
  return advertising->start();
}

bool Bluetooth::start_midi()
{
  if(midi_started)
  {
    ESP_LOGW(PUARA_BLUETOOTH_TAG, "The MIDI port is already started");
    return true;
  }
  if(!start_device())
  {
    return false;
  }
  NimBLEService* service = NimBLEDevice::getServer()->createService(midi_service_uuid);
  midi_characteristic = service->createCharacteristic(
      midi_characteristic_uuid,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::NOTIFY);
  midi_characteristic->setCallbacks(new MidiCallbacks);
  midi_started = true;
  if(!start_services())
  {
    midi_started = false;
    return false;
  }
  std::printf("The Bluetooth MIDI port is ready. The name of the device is %s\n", config.dmiName.c_str());
  return true;
}

bool Bluetooth::start_serial(int passkey)
{
  if(serial_started)
  {
    ESP_LOGW(PUARA_BLUETOOTH_TAG, "The Bluetooth serial port is already started");
    return true;
  }
  if(passkey < 0 || passkey > 999999)
  {
    ESP_LOGE(PUARA_BLUETOOTH_TAG, "The passkey of the serial port must be a number from 0 to 999999");
    return false;
  }
  if(!start_device())
  {
    return false;
  }
  // The messages read and write the passwords of the configuration, so a computer needs the
  // passkey to use this port. Both sides save a key, so the user types the passkey once.
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(passkey);

  NimBLEService* service = NimBLEDevice::getServer()->createService(serial_service_uuid);
  auto* callbacks = new SerialCallbacks;
  auto* receive = service->createCharacteristic(
      serial_receive_uuid, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
                               | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
  receive->setCallbacks(callbacks);
  serial_characteristic = service->createCharacteristic(serial_send_uuid, NIMBLE_PROPERTY::NOTIFY);
  serial_characteristic->setCallbacks(callbacks);

  stream.write = [this](std::string_view data, bool) { write_serial(data); };
  if(!stream.start("ble_serial") || !start_services())
  {
    return false;
  }
  serial_started = true;
  std::printf("The Bluetooth serial port is ready. The name of the device is %s, and the passkey is %06d\n", config.dmiName.c_str(), passkey);
  return true;
}

bool Bluetooth::send_midi(MidiType type, int channel, int data1, int data2)
{
  if(!midi_started)
  {
    return false;
  }
  const auto packet = encode_ble_midi(type, channel, data1, data2, pdTICKS_TO_MS(xTaskGetTickCount()));
  std::lock_guard<std::mutex> lock{midi_mutex};
  bool sent = false;
  for(const uint16_t connection : midi_connections)
  {
    sent = notify(midi_characteristic, connection, packet.data(), packet.size(), midi_send_timeout) || sent;
  }
  return sent;
}

// The Bluetooth task calls the functions below, which must not wait
void Bluetooth::receive_midi(const uint8_t* data, std::size_t size)
{
  if(midi_queue == nullptr)
  {
    return;
  }
  midi_parser.parse(data, size, [this](const MidiMessage& message) { xQueueSend(midi_queue, &message, 0); });
}

void Bluetooth::receive_serial(uint16_t connection, const uint8_t* data, std::size_t size)
{
  serial_connection = connection;
  stream.check_frame_timeout();
  stream.receive_bytes(reinterpret_cast<const char*>(data), size);
}

void Bluetooth::write_serial(std::string_view data)
{
  std::lock_guard<std::mutex> lock{serial_mutex};
  const int connection = serial_connection;
  if(connection < 0)
  {
    return;
  }
  // three bytes of each packet hold the type and the characteristic
  const std::size_t packet_size = std::max<int>(NimBLEDevice::getServer()->getPeerMTU(connection), 23) - 3;
  while(!data.empty())
  {
    const std::string_view packet = data.substr(0, packet_size);
    if(!notify(serial_characteristic, connection, reinterpret_cast<const uint8_t*>(packet.data()), packet.size(), serial_send_timeout))
    {
      return;
    }
    data.remove_prefix(packet.size());
  }
}

void Bluetooth::forget_connection(uint16_t connection)
{
  int expected = connection;
  serial_connection.compare_exchange_strong(expected, -1);
  expected = connection;
  serial_subscriber.compare_exchange_strong(expected, -1);
  std::lock_guard<std::mutex> lock{midi_mutex};
  std::erase(midi_connections, connection);
}

#else

static bool report_no_bluetooth()
{
#if CONFIG_BT_ENABLED
  ESP_LOGE(PUARA_BLUETOOTH_TAG, "This firmware has no Bluetooth. Include puara_bluetooth.h in the sketch, and install the library NimBLE-Arduino");
#else
  ESP_LOGW(PUARA_BLUETOOTH_TAG, "This chip has no Bluetooth");
#endif
  return false;
}

bool Bluetooth::start_midi()
{
  return report_no_bluetooth();
}
bool Bluetooth::start_serial(int)
{
  return report_no_bluetooth();
}
bool Bluetooth::send_midi(MidiType, int, int, int)
{
  return false;
}
#endif
}
