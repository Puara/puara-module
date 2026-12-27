# Bluetooth

A device can offer two services with Bluetooth Low Energy (BLE):

- a **MIDI port**, which music software on computers, tablets, and phones uses like a MIDI controller,
- a **serial port**, which carries the same OSC messages as the USB cable (see [Control over USB](usb_control.md)).

Both work with or without WiFi, and a sketch can start both.

---

## Boards

| Chip | Bluetooth MIDI and serial |
|------|------|
| ESP32 (TinyPICO, M5StickC), ESP32-S3, ESP32-C3, ESP32-C6 | yes |
| ESP32-S2 | no, because the chip has no Bluetooth |

The same sketch builds for every board. On a chip without Bluetooth, the functions print this in the serial monitor and return `false`, and the rest of the sketch works (see [One Sketch on Several Boards](boards.md)).

---

## Set up a Project

The functions need the library [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino). Projects that do not use Bluetooth do not need it.

**PlatformIO**: Add the library to `lib_deps`:

```ini
lib_deps =
    https://github.com/Puara/puara-module.git
    h2zero/NimBLE-Arduino@2.6.1
```

PlatformIO builds every library of this list, and NimBLE-Arduino does not build for the ESP32-S2. Remove the line for this chip, or copy the script `skip_bluetooth.py` of our templates, which does it automatically.

**Arduino IDE**: Install **NimBLE-Arduino** by h2zero in the Library Manager. Bluetooth adds about 250 KB to a sketch, so select a partition scheme with a large application (for example **Tools/Partition Scheme/Minimal SPIFFS**).

In both cases, include `puara_bluetooth.h` in the sketch:

```cpp
#include "Arduino.h"
#include "puara.h"
#include "puara_bluetooth.h"
```

---

## MIDI

Start the MIDI port after `start()`, and send messages with `send_ble_midi()`:

```cpp
void setup() {
    puara.start();
    puara.start_ble_midi();
}

void loop() {
    int value = analogRead(7) / 32;
    puara.send_ble_midi(PuaraAPI::MIDI_CONTROL_CHANGE, 1, 74, value);
    delay(10);
}
```

The arguments are the type of the message, the channel (1 to 16), and one or two data values (0 to 127). The function limits the channel and the values to these ranges.

| Type | First value | Second value |
|------|------|------|
| `PuaraAPI::MIDI_NOTE_ON` | note | velocity |
| `PuaraAPI::MIDI_NOTE_OFF` | note | velocity |
| `PuaraAPI::MIDI_CONTROL_CHANGE` | controller | value |
| `PuaraAPI::MIDI_PROGRAM_CHANGE` | program | none |
| `PuaraAPI::MIDI_CHANNEL_PRESSURE` | pressure | none |
| `PuaraAPI::MIDI_POLY_PRESSURE` | note | pressure |
| `PuaraAPI::MIDI_PITCH_BEND` | lower 7 bits | upper 7 bits (64 is the centre) |

`send_ble_midi()` returns `false` when no device receives the message.

### Receive messages

Give a function to `set_ble_midi_handler()` before `start_ble_midi()`. It runs in its own task, one message at a time:

```cpp
puara.set_ble_midi_handler([](const PuaraAPI::MidiMessage& message) {
    if (message.type == PuaraAPI::MIDI_NOTE_ON) {
        Serial.printf("Note %d, velocity %d, channel %d\n", message.data1, message.data2, message.channel);
    }
});
```

A note on with the velocity 0 arrives as `MIDI_NOTE_OFF`, because many instruments end a note this way. The device ignores the system messages (clock, start, stop, and SysEx, for example).

### Connect a computer, a tablet, or a phone

The name of the device is its name in the configuration (`Puara_001` by default).

- **macOS**: Open **Audio MIDI Setup**, then the **MIDI Studio** window. Select the Bluetooth button, and connect the device in the list.
- **iPhone and iPad**: Connect the device in the Bluetooth MIDI menu of the music app. The Bluetooth settings of the system do not list MIDI devices.
- **Linux**: Use the following commands in `bluetoothctl`. The device then appears as a MIDI port of ALSA (`aconnect -l` lists it). The Bluetooth service of the distribution needs its MIDI option, which Ubuntu includes.

  ```
  scan le
  connect <address of Puara_001>
  ```

- **Windows**: The support depends on the version of Windows and on the music software. See the documentation of [Windows MIDI Services](https://microsoft.github.io/MIDI/) and of your software.

We tested the MIDI port with Linux only.

> The MIDI port has no password. Any device nearby can connect to it, receive its messages, and send others.

### Timing

Bluetooth sends the messages in groups, one group every 15 ms. We measured these values between a TinyPICO and a computer, at 200 messages per second:

| | WiFi on | WiFi off |
|---|------|------|
| Usual time between two groups | 15 ms | 15 ms |
| Longest time between two groups | 59 ms | 30 ms |
| Most messages per second | about 550 | about 1100 |

The two radios share the antenna. For an instrument that needs a regular rhythm, keep the WiFi off with `use_wifi(false)` (see [Devices without WiFi](wifi.md#devices-without-wifi)).

---

## Serial Port

Start the serial port after `start()`, with a passkey (a number from 0 to 999999):

```cpp
void setup() {
    puara.start();
    puara.start_ble_serial(271828);
}
```

A connected computer can then use every message of [Control over USB](usb_control.md#messages), as text or as binary OSC in SLIP frames. The replies go to the port that received the request. The data that the sketch sends with `send_serial_osc()` and `send_serial_data()` goes to both ports. The debug output of the firmware stays on the USB port.

This port is the Nordic UART Service, which many Bluetooth apps support. It does not appear in the list of serial ports of the computer (`COM3` or `/dev/ttyUSB0`, for example).

### Connect a computer

The template [BLE-Serial](https://github.com/Puara/puara-module-templates/tree/main/BLE-Serial) includes the Python script `bluetooth-to-osc.py`. It works on Linux, macOS, and Windows, and it forwards the messages between the device and UDP ports, for Max, Pure Data, SuperCollider, or ossia score.

### Passkey

`/config` and the other messages can read and change the passwords of the device. For this reason, the device ignores a computer that did not pair with the passkey. The computer asks for the passkey at the first connection, then both sides save a key.

- Choose your own passkey, and do not publish it with your sketch. In our template, the passkey is a setting, so you can change it on the web page.
- The passkey has 6 digits, so it stops a person nearby, and a determined attack with special equipment can find it. Do not start the serial port on a device that needs a stronger protection.
- The device remembers 3 computers.

If a computer that already paired cannot connect, remove the device from its Bluetooth settings and pair it again.

### Data rate

We measured 300 messages of 28 bytes per second on both ports at the same time, without a loss. The USB port, which runs at 115200 baud, sets this limit.

---

## Memory

| Part | Flash | RAM |
|------|------|------|
| MIDI port | about 250 KB | 47 KB |
| Serial port next to the MIDI port | less than 10 KB | 10 KB |

These values come from a TinyPICO with the WiFi on. [Firmware Size](firmware_size.md) shows the size for each chip.

---

## Choose the Radios without a New Firmware

A sketch can read a setting before `start()` and choose its radios with it. The same firmware then works in several situations, and the user changes the setting on the web page or with an OSC message:

```cpp
void setup() {
    puara.set_default_settings_json(R"({"settings": [
        {"name": "wifi", "value": 1},
        {"name": "midi", "value": 1}
    ]})");
    puara.read_settings_json();

    puara.use_wifi(puara.getVarNumber("wifi") != 0);
    puara.start();
    if (puara.getVarNumber("midi") != 0) {
        puara.start_ble_midi();
    }
}
```

A new value applies after a restart. With the WiFi off, the device has no web page, so turn it on again with the message `/<device name>/settings/wifi 1` on a serial port, followed by `/<device name>/writesettings` and `/<device name>/reboot`.
