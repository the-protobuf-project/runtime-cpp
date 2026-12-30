// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! The answers of a call as they come.
use std::task::{Context, Poll};

use tokio::sync::mpsc::Receiver;

use crate::failure::Failure;
use crate::flight::Part;

/// The answers of a call. Dropping them cancels it.
#[derive(Debug)]
pub struct Answers {
    parts: Option<Receiver<Part>>,
}

impl Answers {
    /// The answers that come out of this channel.
    pub(crate) fn new(parts: Receiver<Part>) -> Answers {
        Answers { parts: Some(parts) }
    }

    /// The next encoded answer, None when the device ended the stream, or the failure that ended it. After the end it is always None.
    pub fn poll_next(&mut self, context: &mut Context<'_>) -> Poll<Option<Result<Vec<u8>, Failure>>> {
        let Some(parts) = self.parts.as_mut() else { return Poll::Ready(None) };
        let part = match parts.poll_recv(context) {
            Poll::Pending => return Poll::Pending,
            Poll::Ready(part) => part,
        };
        if let Some(Part::Item(bytes)) = part {
            return Poll::Ready(Some(Ok(bytes)));
        }
        self.parts = None;
        match part {
            Some(Part::End(Ok(_))) => Poll::Ready(None),
            Some(Part::End(Err(failure))) => Poll::Ready(Some(Err(failure))),
            _ => Poll::Ready(Some(Err(Failure::gone()))), // the device was closed
        }
    }

    /// As `poll_next`, to wait for.
    pub async fn next(&mut self) -> Option<Result<Vec<u8>, Failure>> {
        std::future::poll_fn(|context| self.poll_next(context)).await
    }

    /// Waits for the end and returns the one encoded answer of a method that has one.
    ///
    /// # Errors
    /// The failure of the device as it is, or `UNAVAILABLE` when the device is not there.
    pub async fn last(mut self) -> Result<Vec<u8>, Failure> {
        let Some(parts) = self.parts.as_mut() else { return Err(Failure::gone()) };
        loop {
            match parts.recv().await {
                Some(Part::Item(_)) => {}
                Some(Part::End(how)) => return how,
                None => return Err(Failure::gone()),
            }
        }
    }
}
