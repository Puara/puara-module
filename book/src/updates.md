# Updates over the Network

A device can receive a new firmware from a web browser, without a USB cable. These updates are also called OTA (Over the Air). They are off by default, because someone who can send a firmware controls the whole device.

---

## Prepare the Device

The first upload needs a USB cable, because the firmware on the device has to contain the code that receives the updates. Do these steps once for each device:

1. **Allow the updates in the sketch.** Call `allow_web_updates()` before `start()`:

   ```cpp
   puara.allow_web_updates();
   puara.start();
   ```

2. **Use a partition table with two partitions for the firmware.** The `partitions.csv` file of our templates has them. In the Arduino IDE, copy this file into the folder of the sketch. A sketch without this file uses the menu **Tools/Partition Scheme**, where the schemes with "No OTA" in their name have only one partition for the firmware. The `filesystem` template has only one partition for the firmware, so it cannot receive updates over the network.
3. **Upload the firmware over USB.** This upload also writes the partition table.
4. **Choose your own access point password.** Open the [config page](browser.md#config-page), type a new Puara Password, save it, and reboot the device. The default passwords of puara-module and of our templates are public, so the device refuses updates while it uses one of them.

Keep the call to `allow_web_updates()` in the next versions of the sketch. A firmware without this call has no update page, and the device then needs a USB cable for the following update.

---

## Find the Firmware File

The update needs the file of the application only:

| Tool | How to create the file | File |
|------|------|------|
| PlatformIO | Build | `.pio/build/<environment>/firmware.bin` |
| Arduino IDE | **Sketch/Export Compiled Binary** | `build/<board>/<sketch>.ino.bin`, in the folder of the sketch |

The other files of these folders (with `bootloader`, `partitions`, `factory`, or `merged` in their name) are for uploads over USB, and the device refuses them.

Build the firmware for the chip of the device. A firmware for an ESP32-S3 does not run on an ESP32-S2 (see [One Sketch on Several Boards](boards.md)), and the device refuses a firmware for another chip.

---

## Update the Device

1. Connect the computer to the same network as the device, or to the access point of the device.
2. Open the config page, and click **Update the firmware**. You can also open `/update.html` directly, for example `http://192.168.4.1/update.html` on the access point of the device. The browser asks for the access point password, and any user name works.
3. Choose the file, and click **Update**.
4. Wait until the page says that the update is finished. The device needs about 30 seconds after the end of the transfer.

The configuration and the settings stay on the device. The sketch continues to run during the transfer, although it can pause for short moments while the device writes to the flash. The other web pages do not answer until the transfer ends.

The device can use another address or another network after the restart. In this case, the page cannot find the device. Connect the computer to the network of the device, and load the update page again. The **Firmware ID** of the page shows which firmware the device runs. When you choose a file, the page also shows the ID of this file.

---

## When an Update Fails

The device writes the new firmware next to the current one, so an interrupted transfer or a damaged file does not change the firmware that runs.

After the restart, the device accepts the new firmware when `start()` ends and the sketch then runs for 10 seconds. When the device restarts before this moment (for example after a crash in `setup()`), it returns to the previous firmware. If the new firmware freezes, turn the device off and on again to return to the previous one.

This protection has three limits:

- A firmware that runs, but that cannot connect to your network, counts as a good firmware. The device then opens its access point, where the update page also works.
- A device that loses its power or enters deep sleep in the first 10 seconds returns to its previous firmware. A sketch that sleeps earlier can accept the firmware with `esp_ota_mark_app_valid_cancel_rollback()` (from `esp_ota_ops.h`) before it sleeps.
- A sketch that never calls `start()` never accepts the firmware.

**Recovery over USB**: a USB upload always works, and it replaces the firmware that the device runs. It keeps the configuration and the settings.

---

## Update from the Command Line

The device accepts the same request from `curl`. Replace the password and the address:

```bash
curl --fail-with-body -u "puara:YOUR_PASSWORD" -H "X-Puara-Update: 1" \
  -H "Content-Type: application/octet-stream" \
  --data-binary @firmware.bin http://192.168.4.1/update.html
```

The answer is the name of the partition of the new firmware (`app0` or `app1`), or the reason of the refusal. The `X-Puara-Update` header is mandatory. It stops the pages of other sites from sending a firmware through your browser.

With these lines in `platformio.ini`, the **Upload** button of PlatformIO uses the network. The password is then in the project, so keep this file private, or read the password from an environment variable as in this example:

```ini
upload_protocol = custom
upload_command = curl --fail-with-body -u "puara:${sysenv.PUARA_PASSWORD}" -H "X-Puara-Update: 1" -H "Content-Type: application/octet-stream" --data-binary @$SOURCE http://192.168.4.1/update.html
```

---

## Security

- **Password**: `allow_web_updates()` protects every web page with the access point password, as [`require_web_password()`](web.md#password-protection) does. Without this protection, anyone on the network could change the password and then send a firmware.
- **Default password**: While a device uses a default password, it refuses updates. However, someone on the same network who knows this password can still open the pages and change it. Choose your own password before you connect the device to a shared network.
- **No encryption**: The web server uses HTTP. Someone who can capture the traffic of the network can read the password. Update the device on a network that you trust, or on its own access point.
- **No signature**: The device checks that the file is complete and that it is for its chip. It does not check who built the firmware.
