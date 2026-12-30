// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/include/tpp/firmware/device_codec.hpp device_codec.hpp: the
 * messages of the standard service (tpp.firmware.v1.Device) as nanopb made them for this
 * project, Link's generated service, and the codecs that join the two. It is compiled in
 * a project, not in the library: the include path must have the project's gen/nanopb and
 * gen/link. @ingroup fw_device */
#ifndef TPP_FIRMWARE_DEVICE_CODEC_HPP_
#define TPP_FIRMWARE_DEVICE_CODEC_HPP_

#include <cstdint>

#include "tpp/firmware/v1/device.pb.h"
#include "tpp/link/nanopb.hpp"

namespace tpp::firmware::v1 {
/// One command.
using ExecuteCommandRequest = ::tpp_firmware_v1_ExecuteCommandRequest;
/// The result of one command.
using ExecuteCommandResponse = ::tpp_firmware_v1_ExecuteCommandResponse;
using PublishEventRequest = ::tpp_firmware_v1_PublishEventRequest;  ///< One event.
}  // namespace tpp::firmware::v1

#include "tpp/firmware/v1/Device.service.hpp"  // Link's output, role=device; its bounds are used below

/// The codec of ExecuteCommandRequest.
TPP_LINK_NANOPB_CODEC_FOR(tpp::firmware::v1::ExecuteCommandRequest,
                          tpp_firmware_v1_ExecuteCommandRequest,
                          tpp::firmware::v1::link::kExecuteCommandRequestMaxSize);

/// The codec of ExecuteCommandResponse.
TPP_LINK_NANOPB_CODEC_FOR(tpp::firmware::v1::ExecuteCommandResponse,
                          tpp_firmware_v1_ExecuteCommandResponse,
                          tpp::firmware::v1::link::kExecuteCommandResponseMaxSize);

/// The codec of PublishEventRequest.
TPP_LINK_NANOPB_CODEC_FOR(tpp::firmware::v1::PublishEventRequest,
                          tpp_firmware_v1_PublishEventRequest,
                          tpp::firmware::v1::link::kPublishEventRequestMaxSize);

#endif  // TPP_FIRMWARE_DEVICE_CODEC_HPP_
