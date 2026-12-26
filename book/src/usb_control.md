# Control over USB

A computer can control a Puara device through its USB cable, with OSC messages on the serial port. The messages give access to everything that the [Browser Pages](browser.md) show and change: the identity of the device, its network, its settings, the network scan, and the reboot. They work without WiFi, so they are also the way to repair the network configuration of a device that you cannot reach with a browser.

You can type the messages in a serial monitor, or send them from a program. A device can also receive them without a cable (see [Bluetooth](bluetooth.md#serial-port)).

---

## Find the Serial Port

Connect the device with a USB cable that carries data (some cables only charge). The computer gives a name to its serial port. To identify it, list the ports, disconnect the device, list them again, and look for the one that disappeared.

The following command lists the ports on the three systems. The first one comes with PlatformIO, and the second one with the Python package `pyserial`:

```
pio device list
python -m serial.tools.list_ports -v
```

### Windows

1. Open the **Device Manager** and look under **Ports (COM & LPT)**. The port has a name such as `COM3`.
2. If the device appears with a warning sign, or does not appear at all, install the driver of the USB chip of the board (see [Drivers](#drivers)).

### macOS

1. Open the Terminal and run `ls /dev/cu.*`. The port has a name such as `/dev/cu.usbserial-0001` or `/dev/cu.usbmodem1101`.
2. Use the name that starts with `/dev/cu.`. The same port also appears as `/dev/tty.`, which can wait for a signal that the board does not send.
3. If no port appears, install the driver of the USB chip of the board (see [Drivers](#drivers)). macOS may ask you to allow it in the security settings.

### Linux

1. Open a terminal and run `ls /dev/ttyUSB* /dev/ttyACM*`. The port has a name such as `/dev/ttyUSB0` or `/dev/ttyACM0`.
2. If a program cannot open the port because of its permissions, add your user to the group that owns it, then log out and log in again. The first command shows the group, which is usually `dialout` (`uucp` on Arch Linux):

```
ls -l /dev/ttyUSB0
sudo usermod -a -G dialout $USER
```

### Drivers

The system usually installs the driver by itself. Otherwise, the driver depends on the USB chip of the board:

| USB chip | Driver |
|----------|--------|
| Silicon Labs CP210x | [Silicon Labs](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers) |
| WCH CH340, CH9102 | [WCH for macOS](https://github.com/WCHSoftGroup/ch34xser_macos), or the [WCH site](https://www.wch-ic.com/) for Windows |
| FTDI | [FTDI](https://ftdichip.com/drivers/vcp-drivers/) |

---

## Type Messages in a Serial Monitor

Any serial monitor can send the messages. The speed of the port is 115200 baud, and each message ends with Enter. Close the monitor before you upload a firmware or start another program that uses the port.

### Serial monitors for the three systems

**Arduino IDE**: Select the board and its port, and open the **Serial Monitor** (the button at the top right). Select **115200 baud** and the line ending **New Line**, then type the message in the field at the top and press Enter.

**PlatformIO**: Click **Monitor** in the project tasks, or run the following command in the project folder. Our templates already set the speed and show what you type. Ctrl+C closes the monitor.

```
pio device monitor
```

**Any terminal, with Python**: Install [pyserial](https://pyserial.readthedocs.io/) (see [Install the Python packages](#install-the-python-packages)) and open its monitor with the name of your port (for example `COM3`). Ctrl+C closes it.

```
python -m serial.tools.miniterm --echo --exit-char 3 <port> 115200
```

### Command-line tools

The usual serial tools work too. Replace `<port>` with the name of your port (for example `/dev/ttyUSB0`).

| Tool | Systems | Open the port | Close it |
|------|---------|---------------|----------|
| [picocom](https://github.com/npat-efault/picocom) | Linux, macOS | `picocom -b 115200 --echo <port>` | Ctrl+A, then Ctrl+X |
| [tio](https://github.com/tio/tio) | Linux, macOS | `tio -b 115200 --local-echo <port>` | Ctrl+T, then Q |
| minicom | Linux, macOS | `minicom -b 115200 -D <port>` | Ctrl+A, then X, then Enter |
| screen | Linux, macOS | `screen <port> 115200` | Ctrl+A, then K, then Y |
| cu | Linux, macOS | `cu -h -s 115200 -l <port>` | Enter, then `~.` |
| plink (part of [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/)) | Windows, Linux | `plink -serial <port> -sercfg 115200` | Ctrl+C |

Linux distributions have a package for each tool (for example `sudo apt install picocom`), and macOS already includes `screen` and `cu`. [Homebrew](https://brew.sh/) installs the others on macOS (for example `brew install picocom`). `screen` does not show what you type, and `minicom` shows it after Ctrl+A, then E.

A script can also use the port without any of these tools. The quotes around the message keep the shell from replacing the `*`.

On Linux and macOS, in `bash` or `zsh`. The first line opens the port, the second one sets its speed, and `cat` shows what the device sends until `kill` stops it:

```sh
exec 3<>/dev/ttyUSB0
stty 115200 raw -echo <&3
cat <&3 &
echo '/*/ping' >&3
sleep 1
kill $!
exec 3>&-
```

On Windows, in PowerShell:

```powershell
$port = New-Object System.IO.Ports.SerialPort COM3, 115200
$port.Open()
$port.WriteLine('/*/ping')
Start-Sleep -Seconds 1
$port.ReadExisting()
$port.Close()
```

### First messages

Start with a ping. Every device that receives it answers with its name:

```
/*/ping
<<</Puara_001/ping "Puara_001">>>
```

Then use the name in the next messages. The following ones read the address of the device, change its network, save it, and restart the device:

```
/Puara_001/info/staIP
<<</Puara_001/info/staIP "192.168.1.20">>>
/Puara_001/config/wifiSSID "studio"
<<</Puara_001/config/wifiSSID "studio">>>
/Puara_001/config/wifiPSK "studio-password"
<<</Puara_001/config/wifiPSK "studio-password">>>
/Puara_001/writeconfig
<<</Puara_001/writeconfig>>>
/Puara_001/reboot
<<</Puara_001/reboot>>>
```

- A message starts with `/`, and its arguments follow the address, separated by spaces.
- Quotes are necessary around a text that contains spaces or looks like a number (for example the password `"12345678"`). Inside quotes, write `\"` for a quote and `\\` for a backslash. An address that contains a space needs quotes too.
- The debug output of the firmware appears on the same port. The marks `<<<` and `>>>` show which lines are replies.
- In a terminal, the debug output can split on the screen the message that you are typing. The device still receives the complete message. The Arduino IDE has a separate field for the message.

---

## Messages

An address starts with the name of the device, followed by the command: `/Puara_001/ping`. A device ignores the messages for another name, so a computer connected to several devices (for example through a USB hub) can send the same message to every port, and only the right device executes it.

The name part accepts the OSC wildcards `*` (any text) and `?` (any character). `/*/ping` reaches every device, which is how a program finds the name of the device on each port.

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
| `/scan` | none | `/scan/network` with the SSID, the RSSI in dBm, and the channel of each network, then `/scan` with their number. A device that keeps the WiFi off replies with an error |
| `/factoryreset` | none | `/factoryreset`, then the device restarts after 3 seconds |
| `/reboot` | none | `/reboot`, then the device restarts after 3 seconds |

The last reply to a request always has the address of the request, or `/<device name>/error` with two text arguments (the address of the request and the reason). The first argument is empty when the device could not read the message.

```
/Puara_001/error "/Puara_001/config/APpasswd" "expected 8 to 63 characters"
```

### Information

| Item of `/info` | Value |
|------|-------|
| `name` | Name of the device in the addresses |
| `id`, `author`, `institution` | Identity of the device |
| `connected` | 1 while the device is connected to the external network, and 0 otherwise |
| `currentSSID` | External network of the device, empty while it is not connected |
| `savedSSID` | Network of the configuration (`wifiSSID`) |
| `staIP`, `staMAC` | Addresses on the external network |
| `apIP`, `apMAC` | Addresses on the network of the device |

### Configuration and settings

The configuration holds the identity and the network of the device. Its keys are `device`, `id`, `author`, `institution`, `APpasswd` (8 to 63 characters), `wifiSSID` (up to 32 characters), `wifiPSK` (up to 64 characters), and `persistentAP` (0 or 1).

The settings hold the variables of the firmware, for example `oscIP`, `oscPORT`, and `localPORT` in our OSC templates. A setting must exist in the firmware, and it keeps its type. The device refuses a number for a text setting and a text for a number setting.

> `/config` includes the two passwords. Anyone with access to the USB port can read them, and the password of the web pages (see [Web Server](web.md)) does not protect the serial port. `/info` holds no password.

### Saving a change

A new value stays in memory until you save it:

1. Send the new values with `/config/<key>` or `/settings/<name>`.
2. Send `/writeconfig` or `/writesettings`, which saves the values in the flash of the device.
3. Send `/reboot`, which restarts the device with the saved values.

The network and the device name (`device` and `id`) take effect only after the reboot, and the addresses keep the previous name until then. Settings that the firmware reads in `setup()` also need the reboot, unless the firmware registers a handler with `set_settings_changed_handler()`, which `/writesettings` calls.

`/factoryreset` erases the saved configuration and settings, and the device restarts with the defaults of its sketch (see [Configuration and Settings](storage.md)).

---

## Send Messages from a Program

Programs send binary OSC messages in SLIP frames, as OSC 1.1 specifies for serial ports. The replies use the same format.

### ossia score

[ossia score](https://ossia.io/) sends OSC on a serial port without another program. Add an **OSC** device, and select the protocol **Serial port**, the name of the port, 115200 baud, and the framing **SLIP** (see [OSC device](https://ossia.io/score-docs/devices/osc-device.html) in its documentation).

### Install the Python packages

The [Python](https://www.python.org/) script of the next section and the serial monitor of pyserial need two packages. Install them in a virtual environment:

On Windows:

```
py -m venv puara-env
puara-env\Scripts\activate
python -m pip install pyserial python-osc
```

On macOS and Linux:

```
python3 -m venv puara-env
source puara-env/bin/activate
python -m pip install pyserial python-osc
```

### Python

The following script works on the three systems. It finds the devices on the USB serial ports and shows their information:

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

To change a setting from this script, send its new value and save it:

```python
send(port, f"/{name}/settings/oscPORT", 9000)
send(port, f"/{name}/writesettings")
```

### Frame format

This section is for programs without a SLIP library. A frame is the OSC packet between two `0xC0` bytes. Inside the packet, `0xDB 0xDC` replaces each `0xC0` byte, and `0xDB 0xDD` replaces each `0xDB` byte.

- The debug output uses the same port. The `0xC0` byte never appears in UTF-8 text, so a program can discard everything that arrives outside of a frame.
- The device reads messages and bundles (it executes the messages of a bundle in order, and ignores the time tag), with arguments of the types `i`, `h`, `f`, `d`, `s`, `S`, `T`, and `F`. Integers, floats, and booleans all count as numbers.
- The device replies with a 32-bit integer when a value is a whole number, and with a 32-bit float otherwise.
- The device keeps up to 64 messages while it executes a previous one (a scan takes a few seconds), and replies with the error `too many pending messages` to each message over this limit. A program that sends more messages should wait for the replies.

---

## Tools Written for Earlier Versions

puara-module 1.0.1 and earlier used text commands without an address. Version 2.0.0 replaces them with the messages of this page, and answers with an error to the old commands. Tools that use them need an update before they can control a device with version 2.0.0. The current version of [puara-serial-manager](https://github.com/Puara/puara-serial-manager) sends the new messages, and its [release 0.1](https://github.com/Puara/puara-serial-manager/releases/tag/0.1) works with puara-module 0.3 and earlier.

| Command until 1.0.1 | Message |
|---------------------|---------|
| `ping`, `whatareyou` | `/*/ping` |
| `readconfig`, `readsettings` | `/<device name>/config`, `/<device name>/settings` |
| `sendconfig {...}`, `sendsettings {...}` | `/<device name>/config/<key>`, `/<device name>/settings/<name>`, with one message for each value |
| `writeconfig`, `writesettings` | `/<device name>/writeconfig`, `/<device name>/writesettings` |
| `reboot`, `reset` | `/<device name>/reboot` |
