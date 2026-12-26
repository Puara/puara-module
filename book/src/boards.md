# One Sketch on Several Boards

The same sketch works on every chip that puara-module supports (ESP32, ESP32-S2, ESP32-S3, ESP32-C3, and ESP32-C6). The chips have different processors, so each one needs its own build of this sketch. A firmware file built for an ESP32-S3 does not start on an ESP32-S2.

---

## What You Change

1. **The board**: In PlatformIO, change the line `board` of `platformio.ini`. In the Arduino IDE, select the board in the menu **Tools/Board**.
2. **The pins**: The numbers of the pins depend on the board, so check the ones that your sketch uses for the sensors.
3. **The serial port**: On a board whose USB connector goes directly to the ESP32-S3, the ESP32-C3, or the ESP32-C6 (the Seeed Studio XIAO boards, for example), use `puara.start(PuaraAPI::JTAG_MONITOR)` to control the device over USB (see [Monitor Types](serial.md#monitor-types)).
4. **One build flag**: `platformio.ini` contains `-mfix-esp32-psram-cache-issue` in our templates. Remove it for the ESP32-C3 and the ESP32-C6, because their compiler does not know it.

---

## What Adapts by Itself

The module checks the chip during the build, and leaves out what the chip does not have. The functions still exist, so the sketch needs no change. They print the reason in the serial monitor and return `false`.

| | ESP32 | ESP32-S2 | ESP32-S3 | ESP32-C3 | ESP32-C6 |
|---|---|---|---|---|---|
| WiFi, web pages, settings, and OSC | yes | yes | yes | yes | yes |
| [ESP-NOW](espnow.md) | yes | yes | yes | yes | yes |
| [MIDI and serial over Bluetooth](bluetooth.md) | yes | no | yes | yes | yes |
| `JTAG_MONITOR` | no | no | yes | yes | yes |

The template `USB-MIDI` is an exception, because it uses the USB library of the Arduino core. It builds for the ESP32-S3 and the ESP32-S2, which have the necessary USB port, and stops with an error on the other chips.

---

## Several Boards in one PlatformIO Project

A project can contain one environment for each board. The following `platformio.ini` builds the template `BLE-MIDI` for three boards. The sketch is the same, and the ESP32-S2 runs it without Bluetooth:

```ini
[common]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/stable/platform-espressif32.zip
framework = arduino
lib_deps =
    https://github.com/Puara/puara-module.git
    h2zero/NimBLE-Arduino@2.6.1
extra_scripts = pre:skip_bluetooth.py
board_build.partitions = partitions.csv
monitor_speed = 115200
build_flags = -std=gnu++2a
build_unflags = -std=c++11 -std=c++14 -std=c++17 -std=gnu++11 -std=gnu++14 -std=gnu++17

[env:tinypico]
extends = common
board = tinypico

[env:s2]
extends = common
board = esp32-s2-saola-1

[env:s3]
extends = common
board = seeed_xiao_esp32s3
```

The first command builds the firmware for the three boards. The second one uploads it to the ESP32-S3:

```
pio run
pio run -e s3 -t upload
```

Each device keeps its own saved values. Give another `id` to each of them on its web page, so that they have different names on the network and with Bluetooth.
