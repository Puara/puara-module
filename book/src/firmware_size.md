# Firmware Size

The flash memory of a board holds the firmware and the saved values. PlatformIO prints the size of the firmware at the end of each build, and the Arduino IDE prints it when it verifies a sketch:

```
Flash: [===       ]  27.2% (used 1105308 bytes from 4063232 bytes)
```

The second number is the size of the application partition in the partition table (`partitions.csv` in our templates).

---

## Size of the Basic Template

These sizes come from the `basic` template with the Arduino core 4.0. WiFi, the network protocols, and the encryption of WiFi use most of this space.

| Chip | Size | Part of the 4 MB partition table of the templates |
|------|------|------|
| ESP32 (TinyPICO) | 1.11 MB | 27 % |
| ESP32-S2 | 1.03 MB | 25 % |
| ESP32-S3 | 1.07 MB | 26 % |
| ESP32-C3 | 1.15 MB | 28 % |
| ESP32-C6 | 1.18 MB | 29 % |

A function that the sketch never calls does not enter the firmware. For example, ESP-NOW adds about 11 KB to a sketch that calls `start_espnow()`, and nothing to the other sketches.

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

puara-module does not update the firmware over the network (OTA) yet. An update of this kind needs two application partitions, because the device writes the new firmware in one partition while it runs from the other one. On a board with 4 MB of flash, each partition can then hold 2.03 MB. A firmware below this size leaves this option open.
