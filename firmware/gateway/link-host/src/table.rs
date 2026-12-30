// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! What the generator writes for a project, from Link's contract: the facts of the link and a row for each method.

/// The facts that both sides of a link must have in common.
#[derive(Debug, Clone, Copy)]
pub struct Table {
    /// The digests of the prefixes of the name table, d(0) to d(n); the last one is the digest of the whole table.
    pub digests: &'static [u32],
    /// The digest of the payload schemas.
    pub schema: u32,
    /// How many channels the services need.
    pub channels: u32,
    /// The largest payload in bytes that this side takes or sends.
    pub max_message: u32,
}

/// What of a method is a stream.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    /// One request, one answer.
    Unary,
    /// One request, a stream of answers.
    ReplyStream,
    /// A stream of requests, one answer.
    RequestStream,
    /// Streams in both directions.
    BothStreams,
}

/// One method of the device.
#[derive(Debug, Clone, Copy)]
pub struct Method {
    /// The full name in the proto, such as `led.v1.LedService.SwitchLed`.
    pub name: &'static str,
    /// What of it is a stream.
    pub kind: Kind,
    /// Its id on the link.
    pub id: u32,
    /// Its channel.
    pub channel: u32,
    /// The longest time in milliseconds that the device may take for one answer. A stream may last as long as Link allows, 34 minutes.
    pub deadline_ms: u32,
    /// The most bytes that a request has, or one item of a stream of requests.
    pub max_request: usize,
}
