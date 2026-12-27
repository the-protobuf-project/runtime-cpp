# Starter device (C++)

The C++ twin of the starter device: the same proto (`acme.thermo.v1.Thermometer`), the same behaviour, the same host. What it is, how to choose between it and the C device,
and how to build and run both are in the section [C or C++](../README.md#c-or-c) of the README of the folder above. This file only says what is here.

| File | What it is |
| --- | --- |
| `golden/starter_device/` | The three C++ headers that `protoc-gen-link` writes for the starter (target `cpp`, role `device`): `thermo.service.hpp` (the service object), `thermo.link.hpp` (the flat layer, unused) and `link.table.hpp`, as copies with the suffix `.golden`. `golden_test.sh` fails when a copy differs from the golden file of the plugin |
| `acme/thermo/v1/thermo.pb.h` | The messages of `thermo.proto` as C++ structs: the header that the generated one includes |
| `codec.hpp` | `CodecFor<T>` of each message: the protobuf wire format by hand, bounded, no heap; it writes the bytes of `../pbc.c` |
| `device.hpp` | The device: the ring of 60 readings, the publishing, `ConfigureReporting` and `ReplayReadings`, through `Thermometer::Use` and its ports. No platform call. The replay is sent from `Step::Start` and `Step::Ready` only: a send that finds no credit, and a `finish()` that finds no room, are told when they can go on, and no turn of the loop retries them. Only a publish that found no room is tried again at the next turn (within 20 ms): a topic has no credit and no `Step::Ready` |
| `ramp.hpp`, `report.hpp` | The temperature source, and the `device: ...` lines of the transcript |
| `main_posix.cpp` | `starter_device_cpp LOCAL_PORT REMOTE_PORT [SECONDS]`, the device over UDP on 127.0.0.1 |
| `esp32s3/` | The ESP-IDF project of the firmware: `main/main.cpp`, Kconfig and the two `sdkconfig` files |
| `codec_test.cc` | The codecs against the bytes that `protoc --encode` writes, and what they read and refuse |
| `replay_stall_test.cc`, `replay_rig.hpp`, `../c_rig.c` | The replay of the C device and of the C++ device (with one entry for kept replies and with the starter's two) on a wire in memory, with a host that loses an acknowledgement: a `ConfigureReporting` reply is kept at the moment the replay finishes, in both orders. The replay must end OK with every item in a few turns, not at its deadline |

The tests run the host and the two scripts of the C starter (`../run_computer_test.sh`, `../run_starter_cross.sh`), which take the device as an argument; the `BUILD.bazel` of the folder above makes its targets
visible to this package for that. `cross_test` needs the Kotlin jar, as the one of the C device does.

```sh
bazelisk test //link/examples/starter/cpp/...   # codec, golden copies, the C host (about 17 s) and the Kotlin host against this device
```
