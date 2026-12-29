#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The protected-peer tests need the host test provider, which needs an Mbed TLS folder (link/tests/security/provider/README.md); none was given.
echo "interop security tests: SKIPPED, no Mbed TLS folder was given (set TPP_MBEDTLS_DIR with common --repo_env in user.bazelrc)"
