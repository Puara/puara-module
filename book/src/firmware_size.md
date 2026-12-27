# Firmware Size

The flash memory of a board holds the firmware and the saved values. PlatformIO prints the size of the firmware at the end of each build, and the Arduino IDE prints it when it verifies a sketch:

```
Flash: [=====     ]  54.4% (used 1105308 bytes from 2031616 bytes)
```

The second number is the size of the application partition in the partition table (`partitions.csv` in our templates).

---

## Size by Chip

These sizes come from the `basic` template with the Arduino core 4.0. WiFi, the network protocols, and the encryption of WiFi use most of this space. The second column adds the MIDI port and the serial port of [Bluetooth](bluetooth.md). The percentages show the part of an application partition of our templates (2.03 MB).

| Chip | Basic template | With Bluetooth |
|------|------|------|
| ESP32 (TinyPICO) | 1.11 MB (54 %) | 1.36 MB (67 %) |
| ESP32-S2 | 1.03 MB (51 %) | no Bluetooth |
| ESP32-S3 | 1.07 MB (53 %) | 1.27 MB (62 %) |
| ESP32-C3 | 1.15 MB (57 %) | 1.37 MB (68 %) |
| ESP32-C6 | 1.18 MB (58 %) | 1.54 MB (76 %) |

A function that the sketch never calls does not enter the firmware. For example, ESP-NOW adds about 11 KB to a sketch that calls `start_espnow()`, and nothing to the other sketches.

### Larger projects

We built two projects with [puara-gestures](https://github.com/Puara/puara-gestures) for a TinyPICO. The second one uses more than most instruments need:

| Firmware | Size |
|------|------|
| Template `basic-gestures` | 1.12 MB (55 %) |
| Every gesture and filter of puara-gestures, Bluetooth, ESP-NOW, and OSC | 1.47 MB (72 %) |

The code that downloads an update over HTTPS adds about 180 KB. The second project then uses 81 % of the partition on the TinyPICO, and 92 % on the ESP32-C6.

---

## Keep a Sketch Small

Print with `printf()` or with `Serial.printf()`. The C++ streams (`std::cout`, `std::stringstream`, and `std::ostringstream`) add about 200 KB, because they bring the code for the languages and the calendars of the C++ library. One use in the sketch, or in a library of the sketch, is enough to add this code:

```cpp
// adds about 200 KB to the firmware
std::cout << "Sensor: " << sensor << std::endl;

// prints the same text
printf("Sensor: %g\n", sensor);
```

`printf()` needs the type of each value: `%d` for an integer, `%g` for a `float` or a `double`, and `%s` for a text. A `std::string` needs `.c_str()`, for example `printf("%s\n", puara.dmi_name().c_str())`.

---

## Space for Updates over the Network

The partition table of our templates has two application partitions of 2.03 MB each, on a board with 4 MB of flash. The second one is for updates over the network (OTA), which puara-module does not offer yet. An update of this kind writes the new firmware in one partition while the device runs from the other one. The firmware on the device also needs the code that receives the update. Therefore, when puara-module offers this feature, each device will need one more upload over USB, and only the later updates will work without a cable.

A device with the table of an older template (one application partition of 4.06 MB) gets the new table with the next upload over USB. It keeps its configuration and its settings, because the `puara` partition stays at the same address.

The `filesystem` template has only one application partition, because its files use the rest of the space.
