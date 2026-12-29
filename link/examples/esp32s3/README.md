<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# The thermometer on an ESP32-S3

The device of [`examples/thermometer/device.hpp`](../thermometer/device.hpp) as an ESP-IDF project: the C++ program `main/main.cpp`, its C twin `main_c.c`, and the
Wi-Fi bring-up `wifi.c` of the UDP and MQTT variants (a station, or a network of the board's own). The serial variant over the chip's own USB socket and the MQTT variant have no C twin. The board's component is [`tpp_link`](../../platforms/boards/esp32s3/tpp_link). Bluetooth (NimBLE, peripheral) is the default;
the name it advertises is `CONFIG_LINK_EXAMPLE_NAME` (`tpp-thermometer`).

**What has run.** As of 2026-12-28, three variants have run on an ESP32-S3 (quoted from the messages of the commits that say so):

- **Bluetooth**, the C++ program, once: an ESP32-S3 (8 MB of flash) with ESP-IDF 6.1.0 and a Pixel 9 Pro on Android 17. It connected, published readings and answered
  the interval call.
- **Serial over the chip's USB socket**, the C++ program with `thermometer_app` as the program of the computer. The commit that added it (49c7cab) says: "run on an
  ESP32-S3 rev v0.2 on 2026-12-28: 4 runs, 203 calls each, 2.7 ms on average and 9 ms at most, 138 readings, no gap".

- **UDP over Wi-Fi**, the C++ program with the board's own network (`LINK_EXAMPLE_WIFI_OWN`) and `thermometer_app` as the program of the computer. The commit that added it (6f80445)
  says: "ESP32-S3 rev v0.2, 2026-12-28, by the board's log: 201 calls taken at 250 ms, one at 1000 ms, no reset. The output of the app was not kept." Before it, the peer was a fixed
  192.168.4.2 and the Mac got .3, so no session opened; now the board takes the address of its first client as the peer. UDP through a router (the station) has not run.

**MQTT** (`sdkconfig.mqtt`, Link's own small client over lwIP) is built, and it ran on the board far enough for the commit 15c49d3 to say: "on an ESP32-S3 every attempt sent too early
and ended (seen on the board; a probe there showed getpeername 0 and send EINPROGRESS)". The client asks `tpp_sock_poll_out` now. No message says that a call over MQTT has completed on the board since,
so none is claimed.

What has **not** run: UDP through a router, MQTT calls, the C twin, a run of minutes, a restart with a bond, and anything on iOS. This file says what the first Bluetooth run changed.

## Build

ESP-IDF 6.1.0 and its Xtensa toolchain must be on the machine already; nothing here downloads them.

```sh
cd link/examples/esp32s3
idf.py set-target esp32s3 build                        # Bluetooth, C++
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.c" set-target esp32s3 build      # Bluetooth, C
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" set-target esp32s3 build    # UDP over Wi-Fi (set the SSID in menuconfig)
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.usb" set-target esp32s3 build    # serial over the chip's USB socket (C++ only; the console stays on UART0)
```

`idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.mqtt" set-target esp32s3 build` is MQTT over Wi-Fi (C++ only; the broker is at the first client of the board's own network, or at `LINK_EXAMPLE_BROKER`).
`LINK_EXAMPLE_WIFI_OWN` makes the board's network in the UDP and MQTT variants. `link/platforms/boards/esp32s3/build.sh` builds six of them (the ELF files), offline, into a folder outside the repository. It makes no image: the image step of ESP-IDF 6.1
needs the Python module `esptool` of version 5 in the Python of ESP-IDF's environment, and this machine's has none (`build.sh` does not call it).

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

## Flash size

The first run's boot log said `SPI Flash Size : 2MB` and, a little later, `Detected size(8192k) larger than the size in the binary image header(2048k). Using the size in
the binary image header.` The board has 8 MB; the bootloader header of the merged image said 2 MB, because the build's default is `CONFIG_ESPTOOLPY_FLASHSIZE_2MB` and
the image was made with `--flash_size 2MB`. With a 2 MB header the program sees 2 MB of flash, whatever the chip has.

What the header says is byte 3 of the image at address 0, high nibble: 1 is 2 MB, 3 is 8 MB (`e9 03 02 1f` at the start of the first run's file: 2 MB, 80 MHz).

- **The build lets the flasher decide.** `sdkconfig.defaults` sets `CONFIG_ESPTOOLPY_HEADER_FLASHSIZE_UPDATE=y` (Kconfig of `esptool_py`, "Detect flash size when flashing
  bootloader"). The build then puts `--flash-size detect` in `flash_args` and `flasher_args.json` (seen in a build of this folder), and `idf.py flash` asks the chip and
  writes its size into the header before it flashes the bootloader. The image the build makes still says 2 MB, and its Kconfig help warns that the option turns off the
  SHA-256 digest protection of the bootloader image, because the header is changed after the digest was made.
- **A merged image or another flasher does not get this.** `esptool merge_bin` has no chip to ask, and `esptool write_flash` keeps the header of the file unless it is given
  `--flash_size detect`. Say the size where the image is made: `merge_bin --flash_size 8MB`, or flash with `write_flash --flash_size detect 0x0 image.bin`. Neither was run.
- **By hand.** Set the size in the build instead: `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y` in `sdkconfig.defaults` (menuconfig: Serial flasher config, Flash size). The header
  then says 8 MB, and the partition table is checked against 8 MB. Use it for a product whose size is known, and for a merged image.
- To see the result, the first lines of the boot log: `SPI Flash Size : 8MB`, and no `Detected size` warning.

## The log of the port

Before, the NimBLE port logged nothing of its own: the first run's log shows NimBLE's own "GAP procedure initiated" lines and the example's, but no reason for a disconnect.
`CONFIG_TPP_LINK_BT_LOG` (Kconfig of the board's component, "Link"; off by default, on in `sdkconfig.defaults` here) builds `stacks/bluetooth/nimble/log.c`, which writes one
info line (tag `tpp-bt`) for each of these events of the port:

```
tpp-bt: advertising: started                        (or: already running, failed rc=N, ended reason=N)
tpp-bt: connect: handle=1 peer_addr_type=1 status=0   (peer_addr_type: 0 public, 1 random, 255 unknown; status 0 is a link)
tpp-bt: mtu: handle=1 channel=4 value=247
tpp-bt: subscribe: handle=1 attribute=18 (from device) notify=1 indicate=0 reason=write   (reason: write, terminated, restored)
tpp-bt: encryption: handle=1 status=0 encrypted=1 authenticated=0 bonded=1 key_size=16
tpp-bt: pairing: handle=1 status=0
tpp-bt: disconnect: handle=1 peer_addr_type=1 reason=0x213 (remote user terminated)
```

The values above show the shape of the lines; they are not from a run. A disconnect reason is NimBLE's: 0x200 plus the HCI code of the Bluetooth Core Specification (so 0x208 is
a supervision timeout, 0x216 is the board ending the link, 0x23e is a link that never came up). `tpp_nimble_reason_name` (`layout.c`, tested on a computer) names fourteen of them
and says "other" for the rest. Which events the port sees: connect, disconnect, MTU, subscribe, advertising complete, encryption change and pairing complete reach its GAP
listener; NimBLE sends a passkey request or a repeat pairing only to the callback of a connection, which the port does not have, so those two are not logged.

What it costs, measured on this example (Bluetooth, C++, `-Os`, ESP-IDF 6.1.0, `xtensa-esp32s3-elf-size` of the linked ELF): with the option off the ELF is byte for byte
the size it was before (text 371,095, data 90,240, bss 856,021); with it on, text grows by 708 bytes and data (read-only strings and the table of names) by 1,072, bss by 0:
1,780 bytes in all. The stack it uses was not measured. The lines are written by the task that raised the event, mostly NimBLE's host task, with `ESP_LOGI`: no allocation of
the port's own, and no wait of the port's own; the console of ESP-IDF can wait for its lock and for its transmit buffer, as it does for NimBLE's own lines in that task.
The host task's stack is 5,120 bytes (`CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE`), which the write callback already uses for a 244-byte copy.
