# Configuration and Settings

A Puara device keeps two JSON documents:

- the configuration, with the identity of the device and its network (`device`, `id`, `author`, `institution`, `APpasswd`, `wifiSSID`, `wifiPSK` and `persistentAP`, see [Browser Pages](browser.md))
- the settings, with the variables of the firmware, which it reads with `getVarNumber()` and `getVarText()` (see [Puara API](puara.md))

The web pages, the OSC messages on the serial port (see [Control over USB](usb_control.md)) and the firmware can read and change both documents.

---

## Defaults and Saved Values

At boot, `puara.start()` builds each document in three layers:

1. the built-in configuration of puara-module (device `Puara`, ID 1, access point password `mappings`, no external network)
2. the defaults of the sketch, which `set_default_config_json()` and `set_default_settings_json()` give before `start()`
3. the values saved in NVS (the key-value storage of ESP-IDF, in the flash of the board), which the web pages, the OSC messages on the serial port, `write_config_json()` and `write_settings_json()` write

Each layer replaces the values with the same name in the layer under it. A default configuration can therefore give only some keys, and a setting added to the defaults of the sketch appears on the device after a firmware update, with its default value.

Our templates keep their defaults in `src/puara_defaults.h`:

```cpp
// src/puara_defaults.h
static constexpr const char* puara_default_config = R"json({
    "device": "Puara",
    "id": 1,
    "APpasswd": "mappings",
    "wifiSSID": "networkSSID",
    "wifiPSK": "mappings",
    "persistentAP": 1
})json";

static constexpr const char* puara_default_settings = R"json({
    "settings": [
        {"name": "oscIP", "value": "192.168.4.2"},
        {"name": "oscPORT", "value": 8000}
    ]
})json";
```

The sketch passes both documents to puara before `start()`:

```cpp
// src/main.cpp
#include "puara.h"
#include "puara_defaults.h"

Puara puara;

void setup() {
    puara.set_default_config_json(puara_default_config);
    puara.set_default_settings_json(puara_default_settings);
    puara.start();
}
```

A default document that is not valid JSON changes nothing. The device logs an error and keeps the values of the layer under it.

---

## Factory Reset

A firmware upload keeps the values saved in NVS. A saved value takes precedence over the default with the same name, so a new default in `puara_defaults.h` does not change a device that already saved its configuration from the web page or the serial port. A device returns to its defaults in one of three ways:

- the OSC message `/<device name>/factoryreset` on the serial port, which erases the saved values and reboots the device (see [Control over USB](usb_control.md))
- `puara.factory_reset()` in the firmware (for example when a button is held at boot), followed by a reboot to apply the network of the defaults
- an erase of the flash (PlatformIO "Erase Flash", or "Erase All Flash Before Sketch Upload" in the Arduino IDE), followed by a firmware upload

---

## NVS Partitions

The partition table of our templates (`partitions.csv` in the folder of each template) has a 64 KB NVS partition labelled `puara` for the saved values, and two partitions for the firmware (see [Firmware Size](firmware_size.md#space-for-updates-over-the-network)). When the partition table has no `puara` partition (for example the schemes of the **Tools/Partition Scheme** menu of the Arduino IDE), the device saves in the default `nvs` partition, which the WiFi driver also uses. The serial monitor shows the partition at boot (`NVS: saving in the "puara" partition`). The Arduino IDE gives a `partitions.csv` file in the sketch folder precedence over the Partition Scheme menu, so the same file serves PlatformIO and the Arduino IDE. The IDE still takes the size limit of the sketch from the menu (see step 5 of [Puara Module for Arduino](arduino_user.md#how-to-use)).

NVS keeps the previous copy of a document until the new one is written, and the WiFi driver uses part of the default partition. On a TinyPico, we measured the largest settings document that the device can save again and again:

| Partition | Settings document | Short text settings |
|-----------|-------------------|---------------------|
| `puara` (64 KB) | about 29 KB | about 500 |
| `nvs` (20 KB, shared with the WiFi driver) | about 4.7 KB | about 75 |

A larger document fails to save with `ESP_ERR_NVS_NOT_ENOUGH_SPACE`, and the device keeps the values it saved before. The settings of our templates take a few hundred bytes.

---

## Updating a Project That Used a Filesystem

puara-module 1.0.1 and earlier kept the web pages, `config.json` and `settings.json` in a filesystem (LittleFS or SPIFFS), which had to be uploaded after the firmware. The web pages are now part of the firmware, and the defaults come from the sketch. A device updated from such a release does not read its old files. It starts with the defaults of its sketch, and its network and settings have to be entered again (on the config page at `http://192.168.4.1`, or with [OSC messages over USB](usb_control.md)).

To update a project:

1. Move the content of `data/config.json` and `data/settings.json` to `src/puara_defaults.h`, and pass both documents to puara before `start()` (see [Defaults and Saved Values](#defaults-and-saved-values)).
2. Delete the `data/` folder.
3. Copy the `partitions.csv` file of one of our templates into the project folder. In `platformio.ini`, remove `board_build.filesystem` and the `-DPUARA_SPIFFS` flag, and use this table (`board_build.partitions = partitions.csv`).
4. Remove the calls to `puara.mount()` and `puara.unmount()`, which do nothing and will be removed in a future release.

A project with its own files (for example sequences, calibration tables, or logs) can still use LittleFS. The `filesystem` template of [puara-module-templates](https://github.com/Puara/puara-module-templates) adds a LittleFS partition next to the `puara` partition, and explains how to upload the files.
