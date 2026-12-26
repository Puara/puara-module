# WiFi Considerations

The `puara-module` library provides a simple and flexible interface for managing WiFi connections. This document outlines the key WiFi-related features, modes, and public API functions available in the library.

## WiFi Modes 

The `puara-module` supports three modes of operation:

1. **Station - Access Point (STA-AP) Mode**:
   - The device connects to an existing WiFi network (station). 
   - The device creates its own WiFi network (access point).
   
2. **Access Point (AP) Mode**:
   - The device does not connect to an existing WiFi network. 
   - The device creates its own WiFi network (access point).

   - Useful for initial configuration or when no external WiFi network is available.

3. **Station (STA) Mode**:
   - The device connects to an existing WiFi network.
   - The Access Point is turned off with `persistent_AP=0`
   - Useful to limit WiFi pollution and secure the device.

### Default Behavior
Device is STA-AP by default: 
  - The `puara-module` will attempt to connect to a known WiFi network. If the connection succeeds or fails, the device will then activate it's AP mode.

To deactivate STA, leave useless connection information (SSID, PSK) in the configuration (see [Configuration and Settings](storage.md)). 
To deactivate AP mode, set `persistentAP` to `0` in the configuration, or untick the access point option on the config page of the web server.

### Reconnection
When the device loses the external network, or when the network is not available at the start (a router that takes longer to start than the device, for example), the `puara-module` keeps trying to connect:
  - It makes 5 attempts in a row, then one attempt every 10 seconds.
  - Each attempt takes a few seconds, and the device network (access point) is slower during this time. If the device has not connected to the external network since its start, it makes no attempt while a computer uses the device network.
  - With `persistentAP` set to `0`, the device opens its access point when the external network is not available at the start, and closes it after the connection. The access point stays closed when the device loses the network later.

While the device is not connected, `get_StaIsConnected()` returns `false` and `staIP()` returns an empty string.

---


## Public API Functions

The `puara-module` exposes the following public API functions for managing WiFi:

### `void start_wifi()`
- **Description**: Initializes the WiFi configuration and starts the WiFi service.
- **Behavior**:
  - Configures the device to operate in either STA-AP, STA or AP mode based on the configuration.
  - Ensures default values for SSID and passwords if they are missing or invalid.


  ### `void wifi_scan()`
- **Description**: Scans for available WiFi networks and stores the results.
- **Behavior**:
  - The scan results include SSID, RSSI (signal strength), and channel information for each network.
  - Results are displayed on the scan.html page of the web interface.

### `bool get_StaIsConnected()`
- **Description**: Checks whether the device is connected to an external WiFi network in STA mode.
- **Returns**: Returns true if the device is connected, false otherwise.

### `std::string staIP()`
- **Description**: Retrieves the current IP address of the device when connected to an external WiFi network in STA-IP or STA modes.

- **Returns**: The IP address as a string, or an empty string if the device is not connected.