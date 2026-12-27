# Browser Pages

This document explains the browser-accessible pages available for configuring, scanning, and managing settings on your device. For technical details on the web server itself, see [Web Server](web.md).

The pages follow the light or dark appearance of the operating system, and they adapt to phone screens.

---

## Config Page

The **Config Page** is the main page of the web interface, allowing you to manage network and device configuration parameters.

![Config Page](media/browser_config.png)

### Key Parameters

| Parameter | Description |
|-----------|-------------|
| **Network SSID** | The external WiFi network name you want to connect to. |
| **Network Password** | The password for the external WiFi network. |
| **Puara Password** | The password for your device's own WiFi access point. It also protects these pages when the sketch asks for it (see [Password Protection](web.md#password-protection)). |

### Important Notes

- After making changes, click **"Close and Reboot"** to restart the device and apply the changes.
- The table below lists all the parameters of the configuration.

### Default configuration

The sketch gives the default configuration of your device (in `src/puara_defaults.h` for our templates), and the values saved from the config page replace it (see [Configuration and Settings](storage.md)). A change of a default takes effect after a firmware upload, on a device that has not saved this value:

```json
{
    "device": "Puara",
    "id": 1,
    "author": "Edu Meneses",
    "institution": "SAT/IDMIL (2025)",
    "APpasswd": "mappings",
    "wifiSSID": "SSID",
    "wifiPSK": "AP_PASSWORD",
    "persistentAP": 1
}
```

| Field | Description |
|-------|-------------|
| `device` | User-defined name for the device. |
| `id` | User-defined device ID (useful when using multiple devices). |
| `author` | Project author name. |
| `institution` | Institution or organization name. |
| `APpasswd` | Password for your device's WiFi access point (8 to 63 characters). |
| `wifiSSID` | Name of the external WiFi network to connect to. |
| `wifiPSK` | Password for the external WiFi network. |
| `persistentAP` | If `1` (true), the device always creates its own access point. Set to `0` to disable and reduce radio interference. |

---

## Scan Page

The **Scan Page** displays WiFi networks detected by your device, helping you identify available networks to connect to.

![Scan Page](media/browser_scan.png)

### Features

- View a list of available WiFi networks with signal strength.
- Click a network to open the Config Page with its name in the SSID field and an empty password field. The **Scan** button next to the SSID field opens this page.
- Hidden networks (networks that do not broadcast their name) are not listed.
- After updating the configuration, reboot the device to apply changes.

---

## Settings Page

The **Settings Page** allows you to view and modify custom application variables defined in your project.

![Settings Page](media/browser_settings_rndm.png)

### Features

- **View variables**: See all the settings of the device.
- **Modify values**: Change values directly via the web interface. Changes persist after a reboot and after a firmware upload.
- **Add/remove fields**: Edit the default settings of the sketch (`src/puara_defaults.h` in our templates), keeping the `name` and `value` structure, then build and upload the firmware. A setting removed from the defaults stays on a device that saved it, until a factory reset (see [Configuration and Settings](storage.md#factory-reset)).

### Accessing Variables in Code

Use the following methods to retrieve variable values in your program:

```cpp
// For text fields
std::string my_string = puara.getVarText("variable_name");

// For number fields (integers or floats)
int my_int = puara.getVarNumber("variable_name");
float my_float = puara.getVarNumber("variable_name");
```

### Default settings

The default settings of the sketch are an array of name-value pairs:

```json
{
    "settings": [
        {
            "name": "user_defined_text",
            "value": "user defined value"
        },
        {
            "name": "user_defined_variable",
            "value": 42
        },
        {
            "name": "variable3",
            "value": 12.345
        }
    ]
}
```

### Example: OSC Settings

For projects using OSC communication, the settings page can be used to configure IP addresses and ports:

![OSC Settings Page](media/browser_settings_osc.png)

---

## Update Page

The **Update Page** (`/update.html`) sends a new firmware to the device. The config page shows the **Update the firmware** button when the sketch allows the updates (see [Updates over the Network](updates.md)).
