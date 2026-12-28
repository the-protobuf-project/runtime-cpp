# The thermometer on an ESP32-S3

The device of [`examples/thermometer/device.hpp`](../thermometer/device.hpp) as an ESP-IDF project: the C++ program `main/main.cpp`, its C twin `main_c.c`, and the
UDP variant's Wi-Fi bring-up `wifi.c`. The board's component is [`tpp_link`](../../platforms/boards/esp32s3/tpp_link). Bluetooth (NimBLE, peripheral) is the default;
the name it advertises is `CONFIG_LINK_EXAMPLE_NAME` (`tpp-thermometer`).

**What has run.** The Bluetooth variant of the C++ program ran once on a board: an ESP32-S3 (8 MB of flash) with ESP-IDF 6.1.0 and a Pixel 9 Pro on Android 17,
on 2026-12-28. It connected, published readings and answered the interval call. What was not run: the C twin, the UDP variant, a run of minutes, a restart with a bond,
and anything on iOS. This file says what that first run changed.

## Build

ESP-IDF 6.1.0 and its Xtensa toolchain must be on the machine already; nothing here downloads them.

```sh
cd link/examples/esp32s3
idf.py set-target esp32s3 build                        # Bluetooth, C++
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.c" set-target esp32s3 build      # Bluetooth, C
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" set-target esp32s3 build    # UDP over Wi-Fi (set the SSID in menuconfig)
```

`link/platforms/boards/esp32s3/build.sh` builds these four, offline, into a folder outside the repository.

## Storage (NVS)

`app_main` calls `example_storage_start` (`main/storage.c`) first, in every configuration, before anything starts a radio. It starts NVS, the partition labelled
`nvs`, and erases and starts it again once if it is full or was written by a newer version. It is the only place that does it: `wifi.c` no longer does.

Before this, the Bluetooth configuration never started NVS, and the first run printed, at every start:

```
E (337) phy_init: esp_phy_load_cal_data_from_nvs: NVS has not been initialized. Call nvs_flash_init before starting WiFi/BT.
W (347) phy_init: failed to load RF calibration data (0x1101), falling back to full calibration
```

Now the radio's PHY calibration data is saved at the first start and loaded at the next ones: the full calibration is done once, not at every start.

## Bonds: what is kept across a restart

What was read in ESP-IDF 6.1.0 (the Kconfig and the sources of NimBLE), and what the configuration of this example gives:

- The port (`link/platforms/stacks/bluetooth/nimble`) sets up no pairing and no store. The host does: `CONFIG_BT_NIMBLE_STATIC_TO_DYNAMIC` is on (its default), so the host
  calls `ble_store_config_init` itself when it starts, and that installs the stack's bond store.
- Pairing is the stack's defaults: bonding on, no input and no output (Just Works), no MITM. The example does not require an encrypted link
  (`bluetooth::Options::encrypted` is false), so the phone pairs only if it chooses to.
- `CONFIG_BT_NIMBLE_NVS_PERSIST` is off, so the bond store lives in RAM. A bond (and the central's saved subscription) is kept while the program runs and is lost at a restart,
  at a reset and at `tpp_bt_port_stop`. `CONFIG_BT_NIMBLE_MAX_BONDS` is 3.
- NVS holds the PHY calibration data and nothing else: no key of any bond.
- The phone keeps its half of a bond. When the board has lost its half, NimBLE has no key to give the controller when the phone asks to encrypt with its old one (read in
  `ble_sm_retrieve_ltk`, not seen on air), so the encryption fails. The record of the first run says the phone held an old bond of this board and that its subscribe failed
  with status 133 for 105 s before the first connection came up. Remove the board in the phone's Bluetooth settings ("forget") after every flash, and after every restart
  while the bonds are not kept.
- Writing the merged image at address 0 also writes 0xFF over the NVS partition (the merged file has 0xFF at 0x9000), so a flash clears whatever NVS held, bonds included, if they were kept.

To keep bonds across restarts, add `CONFIG_BT_NIMBLE_NVS_PERSIST=y` to `sdkconfig.defaults`. It works now that NVS is started; it was not turned on here because it stores
the long-term keys of the peers in flash, which is a security decision for the owner of the product, not a fix. It has not been tried.
