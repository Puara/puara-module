# Web Server

The `puara-module` library includes an integrated web server that allows you to configure your device from a web browser. For more details on the browser pages from a user perspective, see [Browser Pages](browser.md).

---

## Starting the Web Server

The web server is started automatically when you call the `puara.start()` method. You can also start and stop it manually:

```cpp
httpd_handle_t server = puara.start_webserver();
puara.stop_webserver();
```

---

## Accessing the Web Interface

Once the web server is running, you can access it in two ways. The serial monitor prints both addresses at boot.

1. **Via IP Address**: On the device network, open `http://192.168.4.1/`. This address needs no name lookup, so it is the fastest and the most reliable one. On an external network, use the address the device received (printed at boot, or returned by `puara.staIP()`).

2. **Via mDNS Hostname**: If mDNS is enabled, you can access the device using its hostname (e.g., `http://your-device-name.local`). This works only where the computer and the network support mDNS (see [mDNS](mdns.md)).

---

## Web Pages

The web pages are part of the firmware. Their sources are in the `web/` folder of puara-module, and `scripts/embed_web_pages.py` turns them into `src/puara_web_pages.hpp`, which the firmware serves from flash.

### Default Pages

| File | Description |
|------|-------------|
| `index.html` | The main page of the web interface where users can configure WiFi SSID and device settings. |
| `scan.html` | Displays available WiFi networks for connection. |
| `settings.html` | Allows users to configure custom variable values for the device. |
| `update.html` | Reserved for future Over-The-Air (OTA) update functionality. |
| `reboot.html` | Confirmation page displayed when the device is rebooting. |
| `saved.html` | Confirmation page displayed after settings are saved. This triggers the callback registered via `puara.set_settings_changed_handler()`. |

### Styling

The `style.css` file in the `web/` folder controls the appearance of all web pages. You can modify this file to customize the look and feel of the web interface.

The default style follows the SAT application theme of LivePose and Koaia (a sidebar for navigation, the DM Sans font when the computer has it, and the light or dark palette of the operating system). The colours are CSS variables at the top of `style.css`, so a project can change its accent colour by editing `--accent`. On screens narrower than 600 pixels (most phones), the sidebar becomes a bar at the top of the page.

The firmware generates part of the markup, and `style.css` styles it with these classes:

| Class | Generated for |
|-------|---------------|
| `row`, `col-25`, `col-75` | Each variable of the settings page |
| `network`, `ssid`, `meta` | Each network of the scan page |
| `dot`, `dot on` | The connection indicator of `%STATUS%` on the config page |

The firmware escapes the text it writes into a page (the device name, the SSIDs, the password, the author, the institution, and the names and values of settings), so this text can contain characters such as `<`, `"` or `%`.

---

## Customizing Web Pages

You can edit the files in the `web/` folder of puara-module to change the appearance and functionality of the web interface. The web pages use a simple template system that allows you to insert dynamic values from your device into the HTML.

> **Note:** After modifying a file in `web/`, run `python3 scripts/embed_web_pages.py` from the root of puara-module to regenerate `src/puara_web_pages.hpp`, then build and upload the firmware. Our CI checks that the header matches the files of `web/`. 