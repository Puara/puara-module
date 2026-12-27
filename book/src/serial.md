# Serial and Debug Logging

The `puara-module` library provides a simple interface for serial communication, allowing you to send data and receive OSC messages via the serial port.

---

## Starting Serial Listening

Serial listening is started automatically when you call `puara.start()`. You can also start it manually:

```cpp
bool success = puara.start_serial_listening();
```

**Returns:** `true` if serial listening was successfully started, `false` otherwise.

When serial listening is active, the device executes the OSC messages that arrive on the serial port (see [Control over USB](usb_control.md)).

---

## Sending Serial Data

You can send data over the serial port using the `send_serial_data()` method:

```cpp
puara.send_serial_data("Hello, world!");
```

The data is framed between `<<<` and `>>>`, so that a program can find it among the debug output. The replies to typed OSC messages use the same marks.

---

## Receiving Messages

The device executes the OSC messages that it receives on the serial port. [Control over USB](usb_control.md) lists them, and shows how to send them from Linux, macOS and Windows. The messages work with the UART and JTAG monitors.

The device ends a typed message at a newline (`\n`) or a carriage return (`\r`). The following build flags (for example `-DPUARA_SERIAL_MAX_LINE=8192` in the `build_flags` of `platformio.ini`) change the limits:

| Flag | Default | Effect |
|------|---------|--------|
| `PUARA_SERIAL_MAX_LINE` | `4096` | Longest accepted message, in bytes. The device replies with an error to a longer one. |
| `PUARA_SERIAL_FRAME_TIMEOUT_MS` | `500` | Time in milliseconds after which the device discards an incomplete binary message. |
| `PUARA_SERIAL_BUFSIZE` | `1024` | Size of each read from the serial driver, in bytes. |

---

## Monitor Types

You can specify the serial monitor type when calling the `start()` method:

```cpp
// Use JTAG monitor with debug-level logging
puara.start(PuaraAPI::JTAG_MONITOR, ESP_LOG_DEBUG);
```

### Available Monitors

| Monitor | Description |
|---------|-------------|
| `PuaraAPI::UART_MONITOR` | UART serial port (default). It works on every chip, and the board needs a USB chip (CP210x or CH9102, for example) to connect it to a computer. |
| `PuaraAPI::JTAG_MONITOR` | USB Serial JTAG port of the ESP32-S3, ESP32-C3, and ESP32-C6. The ESP32 and the ESP32-S2 do not have this port. |
| `PuaraAPI::USB_MONITOR` | Not implemented yet. |

### Debug Levels

The second parameter of `start()` sets the ESP-IDF logging level:

| Level | Description |
|-------|-------------|
| `ESP_LOG_NONE` | No logging output. |
| `ESP_LOG_ERROR` | Only error messages. |
| `ESP_LOG_WARN` | Warnings and errors (default). |
| `ESP_LOG_INFO` | Informational messages, warnings, and errors. |
| `ESP_LOG_DEBUG` | Debug messages and all above. |
| `ESP_LOG_VERBOSE` | All messages including verbose output. |

### Log Tags

Each module logs with its own tag, and `start()` applies the debug level to all of them:

| Tag | Module |
|-----|--------|
| `puara-module` | Startup (`puara.cpp`) |
| `puara-config` | Configuration, settings and NVS |
| `puara-bluetooth` | Bluetooth |
| `puara-espnow` | ESP-NOW |
| `puara-mdns` | mDNS |
| `puara-serial` | Serial monitor and OSC messages |
| `puara-update` | Updates over the network |
| `puara-web` | Web server and pages |
| `puara-wifi` | WiFi |

To change the level of one module after `start()`, call `esp_log_level_set()` with its tag:

```cpp
puara.start(PuaraAPI::UART_MONITOR, ESP_LOG_WARN);
// show the WiFi debug messages only
esp_log_level_set("puara-wifi", ESP_LOG_DEBUG);
```
