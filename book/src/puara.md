# Puara API Documentation

The `Puara` object is the main entry point for using the `puara-module` library. It provides a simple interface for managing the different modules of the library, including WiFi, the web server, the configuration and the settings, and more.

---


## Initialization

To use the `Puara` object, you first need to include the `puara.h` header file and create an instance of the `Puara` class:

```cpp
#include <puara.h>

Puara puara;
```

Then, in your `setup()` function, call the `start()` method:

```cpp
void setup() {
    puara.start();
}
```

The `start()` method initializes the following:
*   Configuration and settings (the defaults of the sketch, then the values saved in NVS)
*   WiFi (in STA-AP, AP or STA mode)
*   Web server
*   Serial listening
*   mDNS service
*   WiFi network scanning

A sketch can start without the WiFi, the web server, mDNS, and the scan (see [`use_wifi()`](#use_wifi)).

## Public Methods

### Initialization & Core

#### `start()`

```cpp
void start(PuaraAPI::Monitors monitor = PuaraAPI::UART_MONITOR, esp_log_level_t debug_level = ESP_LOG_WARN);
```

Initializes the Puara module and all its subsystems. This is the main entry point and should be called in your `setup()` function.

**Parameters:**
- `monitor`: Specifies the serial monitor type. Options are:
  - `PuaraAPI::UART_MONITOR` (default) - Standard UART serial monitor
  - `PuaraAPI::JTAG_MONITOR` - USB Serial JTAG port, which the ESP32 and the ESP32-S2 do not have (see [Monitor Types](serial.md#monitor-types))
  - `PuaraAPI::USB_MONITOR` - USB serial monitor (not currently functional)
- `debug_level`: Sets the ESP-IDF logging level. Default is `ESP_LOG_WARN`. Other options include `ESP_LOG_NONE`, `ESP_LOG_ERROR`, `ESP_LOG_INFO`, `ESP_LOG_DEBUG`, `ESP_LOG_VERBOSE`.

---

### Web Server

#### `start_webserver()`

```cpp
httpd_handle_t start_webserver(void);
```

Starts the built-in HTTP web server for device configuration and monitoring.

**Returns:** A handle to the HTTP server instance (`httpd_handle_t`).

#### `stop_webserver()`

```cpp
void stop_webserver(void);
```

Stops the HTTP web server.

#### `require_web_password()`

```cpp
void require_web_password(bool required = true);
```

Asks for the access point password (`APpasswd`) before showing the web pages. The browser also asks for a user name, and any name works. The protection is off by default. Call this function before `start()` (see [Password Protection](web.md#password-protection)).

**Parameters:**
- `required`: `true` (default) protects the pages, and `false` opens them to everyone on the network.

#### `allow_web_updates()`

```cpp
void allow_web_updates(bool allow = true);
```

Adds the page `/update.html`, which receives a new firmware from a browser. The updates are off by default. When they are on, every web page asks for the access point password, even without `require_web_password()`. The device refuses updates while this password is a public default, or when the partition table has only one partition for the firmware. Call this function before `start()` (see [Updates over the Network](updates.md)).

**Parameters:**
- `allow`: `true` (default) allows the updates, and `false` turns them off.

---

### Device Information

#### `dmi_name()`

```cpp
std::string dmi_name();
```

Returns the DMI (Device/Module Identifier) name of the device, which is a combination of the device type and ID.

**Returns:** The device's DMI name as a `std::string`.

#### `version()` (deprecated)

```cpp
unsigned int version();
```

puara-module no longer stores a firmware version, so this function always returns `0`. It will be removed in a future release. Firmware that needs a version number can define it as a constant in its own code.

#### `set_version()` (deprecated)

```cpp
void set_version(unsigned int user_version);
```

This function does nothing and will be removed in a future release (see `version()`).

---

### Filesystem

#### `mount()` and `unmount()`

```cpp
void mount();
void unmount();
```

puara-module no longer uses a filesystem, and these functions do nothing. They will be removed in a future release (see [Configuration and Settings](storage.md#updating-a-project-that-used-a-filesystem)).

---

### Configuration Management

#### `set_default_config_json()` and `set_default_settings_json()`

```cpp
void set_default_config_json(std::string_view json);
void set_default_settings_json(std::string_view json);
```

Give the default configuration and settings of the sketch, as JSON. Call them before `start()`. A default configuration can give only some keys, and the others keep their built-in value (see [Configuration and Settings](storage.md)).

#### `read_config_json()`

```cpp
void read_config_json();
```

Reads the device configuration (device name, ID, author, institution, and WiFi credentials). The built-in configuration and the defaults of the sketch come first, and the configuration saved in NVS replaces them (see [Configuration and Settings](storage.md)).

#### `write_config_json()`

```cpp
void write_config_json();
```

Saves the current device configuration in NVS. The defaults of the sketch do not change.

#### `read_settings_json()`

```cpp
void read_settings_json();
```

Reads the user-defined settings. The defaults of the sketch come first, and the settings saved in NVS replace the ones with the same name.

#### `write_settings_json()`

```cpp
void write_settings_json();
```

Saves the current user-defined settings in NVS. The defaults of the sketch do not change.

#### `factory_reset()`

```cpp
bool factory_reset();
```

Erases the configuration and the settings saved in NVS, and applies the defaults. The WiFi keeps its current network until the next reboot. Returns `false`, and changes nothing, when NVS could not erase the saved values.

#### `set_settings_changed_handler()`

```cpp
void set_settings_changed_handler(std::function<void()>);
```

Registers a callback function that will be called whenever settings are modified (e.g., through the web interface).

**Parameters:**
- A `std::function<void()>` callback that takes no arguments and returns nothing.

**Example:**
```cpp
puara.set_settings_changed_handler([]() {
    Serial.println("Settings have been updated!");
    // Reload or apply new settings here
});
```

---

### Serial Communication

#### `start_serial_listening()`

```cpp
bool start_serial_listening();
```

Starts listening for OSC messages on the serial port. This allows configuration and control from a serial monitor or from a program (see [Control over USB](usb_control.md)).

**Returns:** `true` if serial listening was successfully started, `false` otherwise.

#### `send_serial_osc()`

```cpp
bool send_serial_osc(const void* packet, std::size_t size);
```

Sends an OSC packet to the computer on the serial port, in the same frames as the replies of the module (see [Frame format](usb_control.md#frame-format)). A computer on the [Bluetooth](bluetooth.md) serial port receives it too.

**Returns:** `false` when the data is not an OSC packet.

#### `send_serial_data()`

```cpp
void send_serial_data(std::string data);
```

Sends data through the serial interface, and through the [Bluetooth](bluetooth.md) serial port when a computer uses it.

**Parameters:**
- `data`: The string data to send.

---

### mDNS Service

#### `start_mdns_service()`

```cpp
void start_mdns_service(std::string_view device_name, std::string_view instance_name);
```

Starts the mDNS (multicast DNS) service, allowing the device to be discovered on the local network by its hostname. It also advertises the web server as an `_http._tcp` service under the instance name.

**Parameters:**
- `device_name`: The hostname for mDNS discovery (e.g., "puara-device").
- `instance_name`: A human-readable instance name for the service.

---

### WiFi Management

#### `use_wifi()`

```cpp
void use_wifi(bool use = true);
```

Chooses if `start()` starts the WiFi, the web server, and mDNS. The WiFi is on by default. Call this function before `start()` (see [Devices without WiFi](wifi.md#devices-without-wifi)).

**Parameters:**
- `use`: `false` keeps the WiFi off, and `true` (default) starts it.

#### `start_wifi()`

```cpp
void start_wifi();
```

Starts the WiFi subsystem based on the configuration. The device can operate in:
- **STA mode**: Connects to an existing WiFi network
- **AP mode**: Creates its own access point
- **STA-AP mode**: Both simultaneously

#### `wifi_scan()`

```cpp
void wifi_scan(void);
```

Initiates a scan for available WiFi networks. Results can be viewed through the web interface.

#### `get_StaIsConnected()`

```cpp
bool get_StaIsConnected();
```

Checks if the device is connected to a WiFi network in station (STA) mode.

**Returns:** `true` if connected to a WiFi access point, `false` otherwise.

#### `staIP()`

```cpp
std::string staIP();
```

Returns the device's IP address when connected to an external WiFi access point.

**Returns:** The IP address as a `std::string` (e.g., "192.168.1.100").

---

### Variable Access

#### `getVarNumber()`

```cpp
double getVarNumber(std::string varName);
```

Retrieves the value of a numeric setting variable by name from the settings.

**Parameters:**
- `varName`: The name of the variable to retrieve.

**Returns:** The value of the variable as a `double`. If no setting has this name, or if the setting holds text, the function returns `0` and logs an error.

#### `getVarText()`

```cpp
std::string getVarText(std::string varName);
```

Retrieves the value of a text setting variable by name from the settings.

**Parameters:**
- `varName`: The name of the variable to retrieve.

**Returns:** The value of the variable as a `std::string`. If no setting has this name, or if the setting holds a number, the function returns an empty string and logs an error.

#### `setVarNumber()` and `setVarText()`

```cpp
void setVarNumber(std::string varName, double value);
void setVarText(std::string varName, std::string value);
```

Set the value of a setting. If no setting has this name, the function creates it. If the setting exists with the other type, it takes the new type and value.

The change stays in memory, and the settings page of the web interface shows it. To keep it after a reboot, call `write_settings_json()`, which saves every setting and calls the handler registered with `set_settings_changed_handler()`.

```cpp
// keep a calibration value between sessions
puara.setVarNumber("accel_offset", offset);
puara.write_settings_json();
```

Writing to flash takes time and wears the memory, so save after a change (at the end of a calibration, for example) and avoid saving in `loop()`.

**Parameters:**
- `varName`: The name of the setting.
- `value`: The new value.

#### `removeVar()`

```cpp
bool removeVar(std::string varName);
```

Removes a setting. Call `write_settings_json()` to remove it from the saved settings too. A setting of `set_default_settings_json()` comes back with its default value at the next boot.

**Parameters:**
- `varName`: The name of the setting to remove.

**Returns:** `true` if the setting existed, `false` otherwise.

---

### ESP-NOW

See [ESP-NOW](espnow.md) for the channels, the limits, and examples.

#### `start_espnow()`

```cpp
bool start_espnow(int channel = 6);
```

Starts ESP-NOW. Call this function after `start()`.

**Parameters:**
- `channel`: Channel of the radio when the WiFi is off. When the WiFi is on, ESP-NOW uses the channel of the WiFi.

**Returns:** `false` when ESP-NOW could not start.

#### `send_espnow()`

```cpp
bool send_espnow(const void* data, std::size_t size, const std::string& address = "");
```

Sends a packet to every device, or to the device with this address, and waits for the radio.

**Parameters:**
- `data`, `size`: Data of the packet, up to 250 bytes.
- `address`: Address of the other device, for example `"24:0a:c4:00:00:01"`.

**Returns:** With an address, `true` when the other device received the packet. Without an address, `true` when the radio sent the packet.

#### `set_espnow_handler()`

```cpp
void set_espnow_handler(std::function<void(const PuaraAPI::EspNowPacket&)>);
```

Gives the function that receives the packets. Call it once.

---

### Bluetooth

See [Bluetooth](bluetooth.md) for the setup of a project, the limits, and examples. These functions need the library NimBLE-Arduino and the file `puara_bluetooth.h`. On a chip without Bluetooth, they do nothing and return `false`.

#### `start_ble_midi()`

```cpp
bool start_ble_midi();
```

Starts the MIDI port. Call this function after `start()`.

**Returns:** `false` when the MIDI port could not start.

#### `send_ble_midi()`

```cpp
bool send_ble_midi(PuaraAPI::MidiType type, int channel, int data1, int data2 = 0);
```

Sends a MIDI message to the connected devices.

**Parameters:**
- `type`: Type of the message, for example `PuaraAPI::MIDI_NOTE_ON` or `PuaraAPI::MIDI_CONTROL_CHANGE`.
- `channel`: MIDI channel, from 1 to 16.
- `data1`, `data2`: Data of the message, from 0 to 127.

**Returns:** `false` when no device receives the message.

#### `set_ble_midi_handler()`

```cpp
void set_ble_midi_handler(std::function<void(const PuaraAPI::MidiMessage&)>);
```

Gives the function that receives the MIDI messages. Call it once, before `start_ble_midi()`.

#### `start_ble_serial()`

```cpp
bool start_ble_serial(int passkey);
```

Starts the serial port over Bluetooth, which carries the same messages as the USB serial port. Call this function after `start()`.

**Parameters:**
- `passkey`: Number from 0 to 999999 that a computer needs to pair with the device.

**Returns:** `false` when the serial port could not start.
