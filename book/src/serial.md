# Serial and Debug Logging

The `puara-module` library provides a simple interface for serial communication, allowing you to send data and receive commands via the serial port.

---

## Starting Serial Listening

Serial listening is started automatically when you call `puara.start()`. You can also start it manually:

```cpp
bool success = puara.start_serial_listening();
```

**Returns:** `true` if serial listening was successfully started, `false` otherwise.

When serial listening is active, the device will listen for incoming commands on the serial port, allowing you to interact with and configure the device via a serial terminal.

---

## Sending Serial Data

You can send data over the serial port using the `send_serial_data()` method:

```cpp
puara.send_serial_data("Hello, world!");
```

The data is framed between `<<<` and `>>>`, which host tools use to find it among the debug output (see [Replies](#replies)).

---

## Serial Commands

Host tools (such as [puara-serial-manager](https://github.com/Puara/puara-serial-manager)) configure a device by sending text commands on the serial port. The commands work with the UART and JTAG monitors.

### Framing

A command is one line of text, made of a command word optionally followed by a space and a JSON payload. The device ends a command at a newline (`\n`) or a carriage return (`\r`), so `\r\n` line endings work too. A command also ends when no byte arrives for 500 ms, which keeps tools that send commands without a line ending working. Host tools should send each command in one write and end it with `\n`.

The device discards a line longer than 4096 bytes and replies with an error. The following build flags (for example `-DPUARA_SERIAL_IDLE_MS=0` in the `build_flags` of `platformio.ini`) change these values:

| Flag | Default | Effect |
|------|---------|--------|
| `PUARA_SERIAL_IDLE_MS` | `500` | Idle time in milliseconds after which a command ends without a line ending. `0` disables it. |
| `PUARA_SERIAL_MAX_LINE` | `4096` | Longest accepted command, in bytes. |
| `PUARA_SERIAL_BUFSIZE` | `1024` | Size of each read from the serial driver, in bytes. |

### Replies

The device frames its replies between `<<<` and `>>>`. Commands that change the device reply with one status line:

- `<<<OK command>>>` when the command succeeded.
- `<<<OK command: details>>>` when it succeeded with remarks, such as keys that the device ignored.
- `<<<ERR command: reason>>>` when it failed.

Errors detected before the device can read the command word use `serial` as the command (for example `<<<ERR serial: command longer than 4096 bytes>>>`). Debug output, such as the configuration printed after `sendconfig`, can appear on the same port before the reply. Host tools should therefore read until `<<<`, and then until `>>>`.

### Command list

| Command | Payload | Reply on success |
|---------|---------|------------------|
| `ping` | none | `pong` (unframed) |
| `whatareyou` | none | the device name (for example `<<<Puara_001>>>`) |
| `readconfig` | none | the saved configuration (`<<<{...}>>>`) |
| `sendconfig` | JSON object with configuration keys | `<<<OK sendconfig>>>` |
| `writeconfig` | none | `<<<OK writeconfig>>>` |
| `readsettings` | none | the saved settings (`<<<{...}>>>`) |
| `sendsettings` | JSON object with a `settings` array | `<<<OK sendsettings>>>` |
| `writesettings` | none | `<<<OK writesettings>>>` |
| `factoryreset` | none | `<<<OK factoryreset>>>`, then `Rebooting...` (unframed) and a restart after 3 seconds |
| `reboot` (or `reset`) | none | `Rebooting...` (unframed), then the device restarts after 3 seconds |

Any other command word gets `<<<ERR word: unknown command>>>`. The replies of `ping` and `reboot` are unframed for compatibility with existing host tools.

`readconfig` and `readsettings` return the values that the device loads at boot (the defaults, with the values saved in NVS over them, see [Configuration and Settings](storage.md)). They show a change sent with `sendconfig` or `sendsettings` only after `writeconfig` or `writesettings`.

`factoryreset` erases the configuration and the settings saved in NVS, and the device restarts with its defaults. Its network and its access point password are then the ones of the defaults, so a host connected through the external network or the access point may lose the connection.

### Configuration and settings keys

The configuration holds the identity and the network of the device. `sendconfig` accepts any subset of these keys: `device`, `id`, `author`, `institution`, `APpasswd`, `wifiSSID`, `wifiPSK` and `persistentAP`. The device ignores keys with a wrong type (for example `"id": "two"`) and keys that do not belong to the configuration, and lists them in the reply:

```
sendconfig {"wifiSSID": "studio", "oscIP1": "192.168.1.10"}
<<<OK sendconfig: ignored oscIP1>>>
```

If the device cannot apply any key of the payload, the reply is an error (`<<<ERR sendconfig: no valid configuration key, ignored oscIP1>>>`).

Tools written for puara-module 0.3 or earlier (for example for the T-Stick) send the OSC keys `oscIP1`, `oscPORT1`, `oscIP2`, `oscPORT2` and `localPORT` with `sendconfig`. In later releases these keys belong to the settings, so `sendconfig` lists them as ignored.

The settings hold the variables of the firmware, which it reads with `getVarNumber()` and `getVarText()` (see [Puara API](puara.md)). The templates keep the OSC addresses and ports there (`oscIP`, `oscPORT` and `localPORT`). `sendsettings` takes the format of `readsettings` and merges its entries into the current settings:

```
sendsettings {"settings": [{"name": "oscIP", "value": "192.168.1.10"}, {"name": "oscPORT", "value": 9000}]}
<<<OK sendsettings>>>
```

Each value must be a number or a string. The device ignores entries with another type of value, or without a `name`, and lists them in the reply by name (or by position in the array, as `#2`, when the name is missing).

### Saving a change

`sendconfig` and `sendsettings` change the values in memory only. To save a change and apply it, send the commands in this order and wait for the reply of each one:

1. `sendconfig` or `sendsettings` with the new values.
2. `writeconfig` or `writesettings`, which saves the values in NVS.
3. `reboot`, which restarts the device with the saved values.

The network configuration (`wifiSSID`, `wifiPSK`, `APpasswd` and `persistentAP`) and the device name (`device` and `id`) take effect only after the reboot. Settings read by the firmware in `setup()` also need it, unless the firmware registers a handler with `set_settings_changed_handler()`, which `writesettings` calls.

```
sendconfig {"wifiSSID": "studio", "wifiPSK": "studio-password"}
<<<OK sendconfig>>>
writeconfig
<<<OK writeconfig>>>
reboot
Rebooting...
```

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
| `PuaraAPI::UART_MONITOR` | Standard UART serial monitor (default). |
| `PuaraAPI::JTAG_MONITOR` | JTAG-based debugging monitor. |
| `PuaraAPI::USB_MONITOR` | USB serial monitor. |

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
| `puara-mdns` | mDNS |
| `puara-serial` | Serial monitor and commands |
| `puara-web` | Web server and pages |
| `puara-wifi` | WiFi |

To change the level of one module after `start()`, call `esp_log_level_set()` with its tag:

```cpp
puara.start(PuaraAPI::UART_MONITOR, ESP_LOG_WARN);
// show the WiFi debug messages only
esp_log_level_set("puara-wifi", ESP_LOG_DEBUG);
```
