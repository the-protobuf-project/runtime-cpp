<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Feature grants (runtime-cpp#29): the format

The owner answered the questions of the draft on 31 December 2026 (the decisions at the end). The code is the module `firmware/grant`: the bytes
and their checks (`grant.hpp`), the kept grant (`grants.hpp`), `FeatureCheck` (`call_check.hpp`), and the chip's id (`tpp/hw_identity.h`).

A grant turns features on for one device without flashing it again. The fleet backend makes it and signs it (proposals#3), a host app hands it to the
device, and the device checks it and keeps it. A feature is one bit; the firmware's generated code asks `FeatureCheck` before a method that needs one,
and a method whose bit is not set answers `PermissionDenied` with the reason `"feature not granted"` (link#14), and its hook never runs.

```mermaid
sequenceDiagram
  participant F as Fleet backend
  participant H as Host app
  participant D as Device
  F->>F: sign the body: device id, features, serial, key id
  F->>H: the grant (128 bytes)
  H->>D: CreateGrant (grants/current)
  D->>D: verify (crypto table), check device id, product, serial
  D->>D: store it (write_budget), set the granted bits
  H->>D: FadeLed
  D->>D: FeatureCheck: bit set, so the hook runs
```

## The bytes

A grant is 128 bytes: a body of 64 bytes, then the signature of 64. Numbers are little endian, as in the update manifest (`updates/include/tpp/updates/manifest.h`).

| Offset | Size | Field | Version 1 |
| --- | --- | --- | --- |
| 0 | 1 | `version` | 1. A device refuses any other value |
| 1 | 1 | `sig_alg` | the numbers of the update manifest: 1, Ed25519 (RFC 8032), the only one (decision 4) |
| 2 | 2 | `flags` | 0. Bit 0 will say that `not_after` counts; a device without a trusted clock refuses a grant that sets it |
| 4 | 4 | `key_id` | which public key of the device verifies it; the application gives the number its meaning, as for manifests |
| 8 | 16 | `device_id` | the one device it is for: the chip's factory id (decision 1) |
| 24 | 16 | `product_id` | the build family, the same 16 bytes as the update manifest's |
| 40 | 4 | `serial` | the number of this grant for this device, from 1; a later grant has a larger one |
| 44 | 8 | `features` | bit i is feature i; the firmware's `firmware.yaml` numbers its features, and the device sheet lists them |
| 52 | 8 | `not_after` | 0. Room for an expiry, in seconds since 1970, once the device has a trusted clock (`LINK-NEEDS.md` entry 2) |
| 60 | 4 | `reserved` | 0 |
| 64 | 64 | `signature` | over the context string `tpp.firmware.grant.v1` (21 bytes, no terminator) followed by the 64 bytes of the body |

The context string keeps a grant's signature from being valid as a manifest's, or the other way round, when one key signs both.
A grant replaces the one before it. It is the whole set of features, never an addition, so taking a feature back is a grant without that bit.

## What is refused

Each answer is the status of `CreateGrant`, with its reason (link#14). Nothing is stored and the features stay as they were.

| The grant | Status | Reason |
| --- | --- | --- |
| not 128 bytes | `InvalidArgument` | `"grant size"` |
| `version` other than 1 (a newer format) | `FailedPrecondition` | `"grant version"` |
| `flags`, `not_after` or `reserved` not 0 | `FailedPrecondition` | `"grant needs a clock"` or `"grant reserved"` |
| `sig_alg` other than Ed25519, or no signature check in the build | `FailedPrecondition` | `"grant algorithm"` |
| `key_id` that the device does not know, or a key of another algorithm | `PermissionDenied` | `"grant key"` |
| a signature that does not verify | `PermissionDenied` | `"grant signature"` |
| `device_id` of another device, or `product_id` of another family | `PermissionDenied` | `"grant device"` |
| `serial` lower than the kept grant's | `FailedPrecondition` | `"grant older"` |
| `serial` equal to the kept grant's, other bytes | `FailedPrecondition` | `"grant serial"` |
| the same bytes as the kept grant | `Ok` | (nothing written: it is already there) |
| the store refused the write, or the write budget is spent | `Unavailable` / `ResourceExhausted` | `"store"` / `"too often"` |

The checks run in the order of the table, so a grant for another device is reported as such only after its signature verified. An unsigned
grant tells nothing about which devices exist.

## On the device

- **Verification** goes through a crypto table like that of updates (`verify(alg, key_id, msg, sig)`). The device holds public keys only. The tests use
  the TEST key of RFC 8032 (section 7.1, test 1). No production key is made here; the real keys wait for firmware#32 (E3).
- **Storage**: one value under a new library key, `kKeyGrant = 5` (`store.hpp`), the 128 bytes as received. It is read once at start, verified again,
  and a grant that no longer verifies (another key set after an update) grants nothing. A write counts against `write_budget` like a setting.
- **The resource**: `grants/current`, a singleton (AIP-156): `GetGrant` gives the kept grant, `CreateGrant` replaces it, and `DeleteGrant` removes it
  (no features). The resource holds the fields above, decoded, and the 128 bytes.
- **FeatureCheck**: a server check (#28) that the generated code puts in front of a method with `feature: N` in `firmware.yaml`. It reads the bits
  that the start or the last accepted grant set, and never the store.

## Decisions of the owner (31 December 2026)

1. **The device id** is the chip's factory id: on the ESP32-S3 the 6-byte base MAC that Espressif wrote into the eFuses, read only
   (`esp_efuse_mac_get_default`, never a write), padded with zeros to 16 (`tpp_hw_device_id`, `ChipDeviceId`). A factory reset cannot change it.
2. **One grant per device** (`grants/current`), holding every feature.
3. **64 features** are enough; more is a version 2.
4. **Ed25519 only.** A grant with `sig_alg` 2 (ECDSA P-256) is refused with `"grant algorithm"`.
5. **A factory reset keeps the grant**: a paid feature stays paid. The claim's reset erases the settings, the remembered values, the hold time and
   the owner flag, and leaves `kKeyGrant` (tested in `claim_store_test`).

## Not here yet

- The generated resource `grants/current` (`GetGrant`, `CreateGrant`, `DeleteGrant`) and the `feature: N` of `firmware.yaml` are the plugin's
  (the firmware repository). The library gives them `Grants::create`, `remove`, `bytes`, and `Server::granted_by` with `FeatureCheck`.
- A `CallCheck` answers an `Rpc` only, so the reason `"feature not granted"` (`kFeatureNotGranted`) reaches the caller once the server carries
  reasons.
- The Ed25519 check is the application's (`GrantVerify`), as for updates; the tests use a stand-in. The production keys wait for firmware#32 (E3).
