# Filesystem

The `puara-module` library provides a simple interface for working with the filesystem. It supports both **LittleFS** (default) and **SPIFFS**, though the available options depend on your development environment.

---

## Mounting the Filesystem

The filesystem is mounted automatically when you call the `puara.start()` method. You can also mount and unmount it manually using the `mount()` and `unmount()` methods:

```cpp
puara.mount();
puara.unmount();
```

---

## Configuration and Settings

The configuration (`config.json`) and the settings (`settings.json`) load in two layers. The files of the filesystem give the default values, and the values saved on the device replace them:

- `read_config_json()` / `read_settings_json()` load the defaults from the filesystem, then the saved values
- `write_config_json()` / `write_settings_json()` save the current values in NVS (the key-value storage of ESP-IDF, in the `nvs` partition)

The saved values therefore survive an upload of the filesystem, and a device flashed without its filesystem still starts with the values it saved before. A setting added to `settings.json` appears on the device after an upload of the filesystem, with its default value.

A saved value takes precedence over the file. Changing a default in `config.json` or `settings.json` therefore does not change a device that already saved its configuration from the web page or the serial port. To return to the values of the files, erase the flash (PlatformIO "Erase Flash", or "Erase All Flash Before Sketch Upload" in the Arduino IDE), then upload the firmware and the filesystem again.

NVS has less room than the filesystem. The `nvs` partition of our templates holds 20 KB, the WiFi driver uses part of it, and NVS keeps the previous copy of a document until the new one is written. On a TinyPico, we measured that the settings can be saved again and again up to about 4.7 KB (about 75 text settings with short names and values). A larger document saves once, then every later save fails with `ESP_ERR_NVS_NOT_ENOUGH_SPACE`, and the device keeps the values it saved before. The settings of our templates take a few hundred bytes.

The web pages stay in the filesystem. For working with other files, you can use the standard `LittleFS` or `SPIFFS` APIs directly.

---

## LittleFS vs SPIFFS

By default, the `puara-module` library uses **LittleFS**, which offers better performance and wear leveling compared to SPIFFS.

### Arduino IDE

When using the **Arduino IDE**, only **LittleFS** is supported. You must use the [arduino-littlefs uploader tool](https://github.com/earlephilhower/arduino-littlefs-upload) to upload the filesystem data to your device.

### PlatformIO

When using **PlatformIO**, you have the flexibility to choose between LittleFS (default) and SPIFFS.

#### Default Configuration (LittleFS)

By default, PlatformIO projects are configured to use LittleFS. No changes are required.

#### Switching to SPIFFS

To use SPIFFS instead of LittleFS, you need to modify two settings in your `platformio.ini` file:

**1. Change the filesystem type:**

```ini
; to use spiffs, comment out "board_build.filesystem = littlefs", 
; uncomment "board_build.filesystem = spiffs" and "-DPUARA_SPIFFS"
;board_build.filesystem = littlefs
board_build.filesystem = spiffs
```

**2. Add the SPIFFS build flag:**

```ini
build_flags =
    -DBOARD_HAS_PSRAM
    -DPUARA_SPIFFS    ; compilation flag to indicate the usage of spiffs lib instead of littlefs
```

> **Note:** Make sure both settings are changed together. The `board_build.filesystem` setting determines how PlatformIO uploads the filesystem data, while the `-DPUARA_SPIFFS` build flag tells the puara-module library to use the SPIFFS API at compile time.
