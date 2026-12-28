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

/// One method of the device.
#[derive(Debug, Clone, Copy)]
pub struct Method {
    /// The full name in the proto, such as `led.v1.LedService.SwitchLed`.
    pub name: &'static str,
    /// Its id on the link.
    pub id: u32,
    /// Its channel.
    pub channel: u32,
    /// The longest time in milliseconds that the device may take.
    pub deadline_ms: u32,
    /// The most bytes that a request has.
    pub max_request: usize,
}
