#pragma once

namespace PuaraAPI
{
struct Webserver;

// Updates over the network (OTA). The update page sends a firmware to the application
// partition that is not running, and the device starts it after a reboot.

// Adds the update page to a running web server. Webserver calls it through a pointer that
// Puara::allow_web_updates() sets, so the code of the updates stays out of the firmware of a
// sketch that does not allow them.
void add_update_page(Webserver& server);

// Accepts a new firmware after it runs for confirm_delay_ms. When the device restarts before
// this moment, the bootloader returns to the previous firmware.
void confirm_firmware_later();
}
