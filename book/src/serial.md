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

Host tools (such as [puara-serial-manager](https://github.com/Puara/puara-serial-manager)) configure a device by sending text commands on the serial port. The commands work with the UART and JTAG monitors. New tools can use the [OSC commands](#osc-commands), which address a device by its name and reach every value separately.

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

## OSC Commands

The serial port also accepts OSC messages, which give access to what the web pages show and change: the identity of the device, its network, its settings, the network scan, and the reboot. The messages work with the UART and JTAG monitors, next to the text commands of the previous section.

### Addresses

An address starts with the name of the device, followed by the command: `/Puara_001/ping`. A device ignores the messages for another name, so a host connected to several devices (for example through a USB hub) can send the same message to every port, and only the right device executes it.

The name part accepts the OSC wildcards `*` (any text) and `?` (any character). `/*/ping` reaches every device, which is how a host finds the name of the device on each port.

The device keeps the name that it had at boot in its addresses. A new `device` or `id` changes the addresses after the reboot.

### Message list

| Address (after `/<device name>`) | Arguments | Replies on success |
|---------|---------|------------------|
| `/ping` | none | the device name |
| `/info` | none | one message for each item, then `/info` with their number |
| `/info/<item>` | none | the value of the item |
| `/config` | none | one message for each configuration key, then `/config` with their number |
| `/config/<key>` | none | the current value |
| `/config/<key>` | the new value | the new value |
| `/writeconfig` | none | `/writeconfig` |
| `/settings` | none | one message for each setting, then `/settings` with their number |
| `/settings/<name>` | none | the current value |
| `/settings/<name>` | the new value | the new value |
| `/writesettings` | none | `/writesettings` |
| `/scan` | none | `/scan/network` with the SSID, the RSSI in dBm, and the channel of each network, then `/scan` with their number |
| `/factoryreset` | none | `/factoryreset`, then the device restarts after 3 seconds |
| `/reboot` | none | `/reboot`, then the device restarts after 3 seconds |

The last reply to a request always has the address of the request, or `/<device name>/error` with two text arguments (the address of the request and the reason):

```
/Puara_001/error "/Puara_001/config/APpasswd" "expected 8 to 63 characters"
```

The items of `/info` are the following:

| Item | Value |
|------|-------|
| `name` | Name of the device in the addresses |
| `id`, `author`, `institution` | Identity of the device |
| `connected` | 1 when the device joined the external network at boot, and 0 otherwise |
| `currentSSID` | Network that the device joined at boot |
| `savedSSID` | Network of the configuration (`wifiSSID`) |
| `staIP`, `staMAC` | Addresses on the external network |
| `apIP`, `apMAC` | Addresses on the network of the device |

`/config` uses the keys listed in [Configuration and settings keys](#configuration-and-settings-keys), and `/settings` uses the names of the settings of the firmware. Both show the values in memory. As with the text commands, a new value reaches the flash with `/writeconfig` or `/writesettings`, and the network and the device name take effect after a reboot (see [Saving a change](#saving-a-change)).

A setting must exist, and it keeps its type. The device refuses a number for a text setting and a text for a number setting. Integers, floats, and booleans all count as numbers (`persistentAP` takes 0, 1, or a boolean). The device replies with a 32-bit integer when the value is a whole number, and with a 32-bit float otherwise.

> `/config` includes the two passwords, as `readconfig` does. Anyone with access to the USB port can read them, and the password of the web pages (see [Web Server](web.md)) does not protect the serial port. `/info` holds no password.

### Typing messages in a serial monitor

A line that starts with `/` is an OSC message in text form, with the arguments after the address. The replies have the same form, between `<<<` and `>>>`:

```
/Puara_001/config/wifiSSID "studio"
<<</Puara_001/config/wifiSSID "studio">>>
/*/info/staIP
<<</Puara_001/info/staIP "192.168.1.20">>>
```

Quotes are necessary around a text that contains spaces or looks like a number (for example the password `"12345678"`). Inside quotes, write `\"` for a quote and `\\` for a backslash. An address that contains a space needs quotes too.

### Sending messages from a program

Programs send binary OSC messages in SLIP frames, as OSC 1.1 specifies for serial ports. A frame is the OSC packet between two `0xC0` bytes. Inside the packet, `0xDB 0xDC` replaces each `0xC0` byte, and `0xDB 0xDD` replaces each `0xDB` byte. The device replies in the same way. It reads messages and bundles (it executes the messages of a bundle in order, and ignores the time tag), with arguments of the types `i`, `h`, `f`, `d`, `s`, `S`, `T`, and `F`.

The debug output uses the same port. The `0xC0` byte never appears in UTF-8 text, so a program can discard everything that arrives outside of a frame. `PUARA_SERIAL_MAX_LINE` also limits the size of a packet, and the device discards a frame that stays incomplete for `PUARA_SERIAL_IDLE_MS`. When the device cannot read a frame, the first argument of the error message is empty.

The device keeps up to 64 messages while it executes a previous one (a scan takes a few seconds), and replies with the error `too many pending commands` to each message over this limit. A program that sends more messages should wait for the replies.

The following Python script finds the devices on the USB serial ports and shows their information. It needs `pyserial` and `python-osc`.

```python
import serial
from serial.tools import list_ports
from pythonosc.osc_message import OscMessage, ParseError
from pythonosc.osc_message_builder import OscMessageBuilder

END, ESC = b"\xc0", b"\xdb"


def send(port, address, *arguments):
    builder = OscMessageBuilder(address)
    for argument in arguments:
        builder.add_arg(argument)
    packet = builder.build().dgram
    packet = packet.replace(ESC, ESC + b"\xdd").replace(END, ESC + b"\xdc")
    port.write(END + packet + END)


def receive(port):
    """Return the next message, or None when nothing arrives before the timeout."""
    port.read_until(END)  # skips the debug output
    while (packet := port.read_until(END)).endswith(END):
        packet = packet[:-1].replace(ESC + b"\xdc", END).replace(ESC + b"\xdd", ESC)
        try:
            return OscMessage(packet)
        except ParseError:
            pass  # noise, and its last byte starts the next frame
    return None


for info in list_ports.comports():
    if info.vid is None:  # not a USB port
        continue
    with serial.Serial(info.device, 115200, timeout=2) as port:
        # a board that restarts when the port opens needs more attempts
        for attempt in range(3):
            send(port, "/*/ping")
            reply = receive(port)
            if reply:
                break
        else:
            continue
        name = reply.params[0]
        print(f"{info.device}: {name}")
        send(port, f"/{name}/info")
        while (reply := receive(port)) and reply.address != f"/{name}/info":
            print(" ", reply.address, *reply.params)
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
