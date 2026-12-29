# Migration: the headers that moved in the runtime-cpp run (#33)

Phase 1 of #33 put every module in a folder of its own (`docs/layout.md`). This file lists each header whose include path changed, old → new, for the firmware run and for any project that includes them. The paths that generated code uses did not move: `tpp/link.hpp`, `tpp/link/*.h`, `tpp/firmware.hpp`, `tpp/hw.h` (and `tpp/hw_analog.h`, `tpp/hw_radio.h`, `tpp/hw_store.h`, `tpp/hw_sim.hpp`), `tpp/updates/*.h`, and the drivers `link/drivers/{conn,memory,serial,udp,shared}/...`.

A program that includes `tpp/firmware.hpp` needs no change. A build that names the include directory of the firmware library needs every module's: CMake's `tpp::firmware` and the ESP-IDF component `tpp_firmware` give them; the Arduino library keeps the same folders (`tpp/firmware/<module>/`).

## firmware: include paths

The one header that generated code names, `tpp/firmware/wiring.hpp`, is now `tpp/firmware/parts/wiring.hpp`: **protoc-gen-firmware must write the new path** (`docs/handoff-firmware.md`). `crypto/encryption.cmake`, which writes the key file of a project, already includes `tpp/firmware/crypto/crypto.h`.

| old include | new include |
| --- | --- |
| `tpp/firmware/alarms.hpp` | `tpp/firmware/core/alarms.hpp` |
| `tpp/firmware/analog_sensor.hpp` | `tpp/firmware/parts/analog_sensor.hpp` |
| `tpp/firmware/api.h` | `tpp/firmware/app/api.h` |
| `tpp/firmware/app.h` | `tpp/firmware/app/app.h` |
| `tpp/firmware/app.hpp` | `tpp/firmware/app/app.hpp` |
| `tpp/firmware/app_c.hpp` | `tpp/firmware/app/app_c.hpp` |
| `tpp/firmware/claim.hpp` | `tpp/firmware/claim/claim.hpp` |
| `tpp/firmware/claim_gate.hpp` | `tpp/firmware/core/claim_gate.hpp` |
| `tpp/firmware/claim_serve.hpp` | `tpp/firmware/claim/claim_serve.hpp` |
| `tpp/firmware/colour.hpp` | `tpp/firmware/parts/colour.hpp` |
| `tpp/firmware/counts.hpp` | `tpp/firmware/health/counts.hpp` |
| `tpp/firmware/crypto.h` | `tpp/firmware/crypto/crypto.h` |
| `tpp/firmware/dimmer.hpp` | `tpp/firmware/parts/dimmer.hpp` |
| `tpp/firmware/encryption.hpp` | `tpp/firmware/crypto/encryption.hpp` |
| `tpp/firmware/ending.hpp` | `tpp/firmware/common/ending.hpp` |
| `tpp/firmware/fade.hpp` | `tpp/firmware/effects/fade.hpp` |
| `tpp/firmware/holds.hpp` | `tpp/firmware/core/holds.hpp` |
| `tpp/firmware/hook.hpp` | `tpp/firmware/common/hook.hpp` |
| `tpp/firmware/kept.hpp` | `tpp/firmware/settings/kept.hpp` |
| `tpp/firmware/life.hpp` | `tpp/firmware/health/life.hpp` |
| `tpp/firmware/listener.hpp` | `tpp/firmware/core/listener.hpp` |
| `tpp/firmware/log_ring.hpp` | `tpp/firmware/health/log_ring.hpp` |
| `tpp/firmware/parts.hpp` | `tpp/firmware/parts/parts.hpp` |
| `tpp/firmware/pin_desk.hpp` | `tpp/firmware/pins/pin_desk.hpp` |
| `tpp/firmware/pin_memory.hpp` | `tpp/firmware/pins/pin_memory.hpp` |
| `tpp/firmware/pin_rules.hpp` | `tpp/firmware/pins/pin_rules.hpp` |
| `tpp/firmware/probe.hpp` | `tpp/firmware/parts/probe.hpp` |
| `tpp/firmware/remembered.h` | `tpp/firmware/settings/remembered.h` |
| `tpp/firmware/remembered.hpp` | `tpp/firmware/settings/remembered.hpp` |
| `tpp/firmware/retained.hpp` | `tpp/firmware/health/retained.hpp` |
| `tpp/firmware/rgb_led.hpp` | `tpp/firmware/parts/rgb_led.hpp` |
| `tpp/firmware/runner.hpp` | `tpp/firmware/core/runner.hpp` |
| `tpp/firmware/runner_types.hpp` | `tpp/firmware/core/runner_types.hpp` |
| `tpp/firmware/settings.hpp` | `tpp/firmware/settings/settings.hpp` |
| `tpp/firmware/settings_gate.hpp` | `tpp/firmware/settings/settings_gate.hpp` |
| `tpp/firmware/store.hpp` | `tpp/firmware/store/store.hpp` |
| `tpp/firmware/transport.hpp` | `tpp/firmware/transport/transport.hpp` |
| `tpp/firmware/wiring.hpp` | `tpp/firmware/parts/wiring.hpp` |
| `tpp/firmware/write_budget.hpp` | `tpp/firmware/settings/write_budget.hpp` |

## firmware: folders

| old | new |
| --- | --- |
| `firmware/include/tpp/firmware/` | `firmware/<module>/include/tpp/firmware/<module>/` |
| `firmware/src/` | `firmware/<module>/src/` (the C functions of `tpp_fw_use_bluetooth` and `tpp_fw_on_bluetooth` moved from `transport.cpp` to `app/src/app_c_transport.cpp`) |
| `firmware/tests/` | `firmware/<module>/tests/`; what they share is in `firmware/testing/` (with `testing/fixture/`) |
| `firmware/tests/arduino/` | `firmware/hw/arduino/tests/` |
| `firmware/crypto/*.c`, `random.h`, `host_config.h` | `firmware/crypto/src/` |
| `firmware/hw/sim/*.cpp`, `state.hpp` | `firmware/hw/sim/src/` |

## link: the core's own headers

These are the headers of `link/src/tpp/link/core/`, which only the core and Link's own tests include (the include root `link/src`); the C ABI headers (`tpp/link.h`, `tpp/link/*.h`, and `tpp/link/core/limits.h`, `options.h`, `state.h` under `link/include`) did not move. A build that compiles the core from a list of files names the new paths (`link/sources.bzl`, `link/CMakeLists.txt`, `firmware/boards/esp32s3/arduino/libraries.txt`); the ESP-IDF, Zephyr and Pico builds and the Rust gateway find the sources recursively. `api.h`, `layout.h` and `mem.h` stay in `core/`.

| old include | new include |
| --- | --- |
| `tpp/link/core/calls_in.h` | `tpp/link/core/data/call/calls_in.h` |
| `tpp/link/core/calls_out.h` | `tpp/link/core/data/call/calls_out.h` |
| `tpp/link/core/calls_out_int.h` | `tpp/link/core/data/call/calls_out_int.h` |
| `tpp/link/core/chan_rx.h` | `tpp/link/core/data/channel/chan_rx.h` |
| `tpp/link/core/chan_rx_int.h` | `tpp/link/core/data/channel/chan_rx_int.h` |
| `tpp/link/core/chan_tx.h` | `tpp/link/core/data/channel/chan_tx.h` |
| `tpp/link/core/chan_tx_int.h` | `tpp/link/core/data/channel/chan_tx_int.h` |
| `tpp/link/core/events.h` | `tpp/link/core/events/events.h` |
| `tpp/link/core/hello.h` | `tpp/link/core/session/hello.h` |
| `tpp/link/core/messages.h` | `tpp/link/core/data/message/messages.h` |
| `tpp/link/core/packet.h` | `tpp/link/core/packet/packet.h` |
| `tpp/link/core/packet_wire.h` | `tpp/link/core/packet/packet_wire.h` |
| `tpp/link/core/receive.h` | `tpp/link/core/io/receive/receive.h` |
| `tpp/link/core/report.h` | `tpp/link/core/io/receive/report.h` |
| `tpp/link/core/rx_data.h` | `tpp/link/core/io/receive/rx_data.h` |
| `tpp/link/core/scheduler.h` | `tpp/link/core/io/schedule/scheduler.h` |
| `tpp/link/core/setup.h` | `tpp/link/core/session/setup.h` |
| `tpp/link/core/setup_int.h` | `tpp/link/core/session/setup_int.h` |
| `tpp/link/core/strm.h` | `tpp/link/core/data/stream/strm.h` |
| `tpp/link/core/strm_int.h` | `tpp/link/core/data/stream/strm_int.h` |
| `tpp/link/core/timers.h` | `tpp/link/core/io/schedule/timers.h` |
| `tpp/link/core/trace.h` | `tpp/link/core/events/trace.h` |
| `tpp/link/core/trace_msg.h` | `tpp/link/core/data/trace_msg.h` |
| `tpp/link/core/trace_pkt.h` | `tpp/link/core/io/trace_pkt.h` |
