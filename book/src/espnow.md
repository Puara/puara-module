# ESP-NOW

ESP-NOW (the connectionless protocol of Espressif) sends short packets between ESP32 boards without a router and without a WiFi network. It suits instruments that need a short delay, and places where we do not control the network. A computer cannot receive ESP-NOW packets, so a second ESP32 connected with a USB cable receives them and forwards them to the computer. Boards that exchange data only with each other do not need this relay.

---

## Send Packets

Start ESP-NOW after `start()`:

```cpp
void setup() {
    puara.use_wifi(false);
    puara.start();
    puara.start_espnow();
}

void loop() {
    float sensor = analogRead(7);
    puara.send_espnow(&sensor, sizeof(sensor));
    delay(10);
}
```

A packet holds any data. To forward it to a computer, use OSC packets (see [Forward OSC to a Computer](#forward-osc-to-a-computer)).

### One device or every device

Without an address, `send_espnow()` sends the packet to every device on the same channel. No device confirms it, so a lost packet stays lost. The function returns `true` when the radio sent the packet.

With an address, the packet goes to one device. The radio of the other device confirms the packet, and the radio of the sender repeats it when it is lost. The function returns `true` only when the other device received the packet:

```cpp
const bool received = puara.send_espnow(&sensor, sizeof(sensor), "24:0a:c4:00:00:01");
```

`start_espnow()` prints the address of the device in the serial monitor, and the message `/info/staMAC` returns it (see [Control over USB](usb_control.md)).

### Time and size

The function waits for the radio, because Espressif recommends sending a packet only after the result of the previous one. We measured these times on a TinyPICO:

| Packet | Mean time |
|--------|-----------|
| 16 bytes to every device | 2 to 2.5 ms |
| 250 bytes to every device | 4 to 6 ms |
| 16 bytes to one device that confirms it | 4 ms |
| 16 bytes to one device that is off | 60 to 70 ms |

A sketch that sends to one device slows down when this device is off. Send to every device when the rate of the loop matters more than the confirmation.

Keep a packet at 250 bytes or less. Devices with version 2 of ESP-NOW (Arduino core 3.3 and 4.0 have it) also accept packets of up to 1470 bytes, and older ones lose or cut them.

---

## Receive Packets

Give a function to `set_espnow_handler()` before `start_espnow()`:

```cpp
puara.set_espnow_handler([](const PuaraAPI::EspNowPacket& packet) {
    if (packet.size == sizeof(float)) {
        float sensor;
        memcpy(&sensor, packet.data, sizeof(sensor));
        Serial.printf("%s %.2f (%d dBm)\n", packet.source.c_str(), sensor, packet.rssi);
    }
});
puara.start_espnow();
```

| Field | Value |
|-------|-------|
| `source` | Address of the device that sent the packet |
| `rssi` | Strength of the signal, in dBm |
| `data`, `size` | The data. It is valid only during the call, so copy what you need later |

The function runs in its own task, one packet at a time. Up to 32 packets wait while the function works. The device loses the packets over this limit, and it reports their number in the serial monitor.

> ESP-NOW packets are not encrypted. Any ESP32 on the same channel can read them and send others, so check the size and the content of a packet before you use it.

---

## Channel

Two devices must use the same channel:

- **WiFi off** (`use_wifi(false)`): the radio uses the channel given to `start_espnow()`, which is 6 by default.
- **WiFi on, connected to a router**: ESP-NOW uses the channel of the router, and ignores the one given to `start_espnow()`. The router can change its channel at any time.
- **WiFi on, not connected**: ESP-NOW uses the channel of the access point of the device (6). However, the device looks for its external network every 10 seconds (see [Reconnection](wifi.md#reconnection)), and it can lose packets during a few seconds each time.

We recommend keeping the WiFi off on the devices that use ESP-NOW. `start_espnow()` prints the channel in the serial monitor.

---

## Forward OSC to a Computer

When the packets are OSC messages or bundles, the receiver can forward them to the serial port with `send_serial_osc()`:

```cpp
void setup() {
    puara.use_wifi(false);
    puara.start();
    puara.set_espnow_handler([](const PuaraAPI::EspNowPacket& packet) {
        puara.send_serial_osc(packet.data, packet.size);
    });
    puara.start_espnow();
}
```

The template [ESP-NOW-Receive](https://github.com/Puara/puara-module-templates/tree/main/ESP-NOW-Receive) is a complete relay.

The computer receives them in the same frames as the replies of the module (SLIP), so every program that can [send messages to a device](usb_control.md#send-messages-from-a-program) can also receive this data. The function returns `false`, and sends nothing, when the data is not an OSC packet.

The serial port runs at 115200 baud, which carries about 11 kB per second. This is about 270 messages of 40 bytes per second for all the devices together.
