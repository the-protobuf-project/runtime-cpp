// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! One device on a serial line, for a program on a computer: `Device` keeps the line open and makes calls that carry bytes, not fields. Link's C core does the talking.
//!
//! The gateway that `fw` makes from a proto is the user of this crate; see the README beside it.

mod answers;
mod device;
mod failure;
mod flight;
mod line;
mod notes;
mod port;
#[allow(missing_docs, unreachable_pub)] // the names are those of Link's headers, which say what they mean
#[doc(hidden)]
pub mod sys;
mod table;
mod thread;

pub use answers::Answers;
pub use device::Device;
pub use failure::Failure;
pub use flight::Push;
pub use table::{Kind, Method, Table};
