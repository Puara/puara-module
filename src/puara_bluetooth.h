// Include this file in a sketch that uses Bluetooth (start_ble_midi() or start_ble_serial()).
// It brings the library NimBLE-Arduino, and nothing on a chip without Bluetooth.
#pragma once
#include <sdkconfig.h>

#if CONFIG_BT_ENABLED
#include <NimBLEDevice.h> // Install the library NimBLE-Arduino (h2zero) to use Bluetooth
#endif
