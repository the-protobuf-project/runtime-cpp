// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! How a call failed.
use std::fmt;

use crate::table::Method;

/// A failed call: the number of `google.rpc.Code`, which gRPC and Link share, and a sentence for a person.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Failure {
    /// The code, 1 to 16.
    pub code: u32,
    /// What went wrong.
    pub message: String,
}

impl Failure {
    /// The caller gave up.
    pub const CANCELLED: u32 = 1;
    /// The request is wrong.
    pub const INVALID_ARGUMENT: u32 = 3;
    /// No answer in time.
    pub const DEADLINE_EXCEEDED: u32 = 4;
    /// Too much at once.
    pub const RESOURCE_EXHAUSTED: u32 = 8;
    /// Trying again does not help until somebody changes something.
    pub const FAILED_PRECONDITION: u32 = 9;
    /// The device has no such method.
    pub const UNIMPLEMENTED: u32 = 12;
    /// A fault of the gateway or of the device.
    pub const INTERNAL: u32 = 13;
    /// The device is not there.
    pub const UNAVAILABLE: u32 = 14;

    /// A failure with a sentence.
    pub(crate) fn new(code: u32, message: impl Into<String>) -> Failure {
        Failure { code, message: message.into() }
    }

    /// The device that is not there.
    pub(crate) fn gone() -> Failure {
        Failure::new(Failure::UNAVAILABLE, "the device is not there")
    }

    /// A request, or an item of a stream of requests, that has more bytes than the method takes.
    pub(crate) fn too_long(method: &Method) -> Failure {
        Failure::new(Failure::INVALID_ARGUMENT, format!("{} takes at most {} bytes in a request", method.name, method.max_request))
    }

    /// What Link did not take, for a reason that should not happen.
    pub(crate) fn unsent(code: i32) -> Failure {
        Failure::new(Failure::INTERNAL, format!("the call could not be sent: Link says {code}"))
    }

    /// What the device or the link ended a call with; the number stays as it is.
    pub(crate) fn from_status(status: u32) -> Failure {
        let message = match status {
            Failure::UNAVAILABLE => "the device went away during the call",
            Failure::DEADLINE_EXCEEDED => "the device did not answer in time",
            Failure::INVALID_ARGUMENT => "the device refused the request as invalid",
            _ => "the device refused or failed the call",
        };
        Failure::new(if (1..=16).contains(&status) { status } else { 2 }, message)
    }
}

impl fmt::Display for Failure {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{} (code {})", self.message, self.code)
    }
}

impl std::error::Error for Failure {}
