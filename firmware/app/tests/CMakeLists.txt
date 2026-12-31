# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the app module: the C interface, each with the owner's half of it, which is C; the message Remembered; NumberOf; the Server and its checks. Over the support of firmware/testing.
tpp_firmware_test(app_c_test app_c_owner.c)
tpp_firmware_test(app_c_parts_test app_c_parts_owner.c)
tpp_firmware_test(app_c_settings_test app_c_settings_owner.c)
tpp_firmware_test(remembered_test app_c_remembered_owner.c)  # the message Remembered of a product, with an owner in C
tpp_firmware_test(claim_remembered_test app_c_remembered_owner.c)  # and the claim: a factory reset erases them
tpp_firmware_test(number_test)
tpp_firmware_test(server_test)  # the rule of LifeCheck and the chain of a Server, without a link
tpp_firmware_test(server_rig_test)  # a Server over a real session
tpp_firmware_test(feature_check_test)  # the check of the features that a grant sells
