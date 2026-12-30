// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! One call that the device has now: it was sent once and is never sent again.
use std::collections::VecDeque;

use tokio::sync::mpsc::error::{TryRecvError, TrySendError};
use tokio::sync::mpsc::{Receiver, Sender};

use crate::failure::Failure;
use crate::line::Line;
use crate::notes::Heard;
use crate::sys;
use crate::table::Method;

/// What goes back to the caller.
#[derive(Debug)]
pub(crate) enum Part {
    /// An item of the answers.
    Item(Vec<u8>),
    /// The end, with the bytes of the one answer; a stream of answers ends with none.
    End(Result<Vec<u8>, Failure>),
}

/// What a caller gives to a stream of requests. A stream that is dropped without `End` cancels the call.
#[derive(Debug)]
pub enum Push {
    /// One encoded request.
    Item(Vec<u8>),
    /// No more requests come.
    End,
    /// The call is given up and ends with this failure.
    Fail(Failure),
}

/// A call on its way.
pub(crate) struct Flight {
    /// Its id, until it has ended on the link.
    call: Option<u32>,
    /// The opening of the port that it belongs to.
    opening: Option<u64>,
    method: &'static Method,
    /// The requests that come, and the one that Link had no room for.
    items: Option<Receiver<Push>>,
    held: Option<Push>,
    /// The answers that the caller has not taken: at most the window of Link and the end.
    parts: VecDeque<Part>,
    answer: Sender<Part>,
}

impl Flight {
    /// A call that was sent.
    pub(crate) fn new(call: u32, opening: Option<u64>, method: &'static Method, items: Option<Receiver<Push>>, answer: Sender<Part>) -> Flight {
        Flight { call: Some(call), opening, method, items, held: None, parts: VecDeque::new(), answer }
    }

    /// True for a call with one request and one answer.
    pub(crate) fn is_unary(&self) -> bool {
        self.method.kind == crate::table::Kind::Unary
    }

    /// True when the call has this id.
    pub(crate) fn is(&self, call: u32) -> bool {
        self.call == Some(call)
    }

    /// Keeps what the link heard of this call.
    pub(crate) fn hear(&mut self, heard: Heard) {
        match heard {
            Heard::Item(bytes) => self.parts.push_back(Part::Item(bytes)),
            Heard::Ended(0, bytes) => self.end(Ok(bytes)),
            Heard::Ended(status, _) => self.end(Err(Failure::from_status(status))),
        }
    }

    /// Moves what can be moved, and is false when the call is over. line is the line now, and opening its number: a call whose port was closed is gone with that link.
    pub(crate) fn go_on(&mut self, line: Option<&mut Line>, opening: Option<u64>, now: u64) -> bool {
        let mut line = line.filter(|_| self.opening == opening);
        if line.is_none() && self.call.is_some() {
            self.end(Err(Failure::from_status(Failure::UNAVAILABLE)));
        }
        if let Some(line) = line.as_deref_mut() {
            self.send(line, now);
        }
        while !self.parts.is_empty() {
            let part = match self.answer.try_reserve() {
                Ok(room) => {
                    let Some(part) = self.parts.pop_front() else { break };
                    let is_end = matches!(part, Part::End(_));
                    room.send(part);
                    if is_end {
                        return false;
                    }
                    Ok(())
                }
                Err(TrySendError::Full(())) => break,
                Err(TrySendError::Closed(())) => Err(()),
            };
            match (part, self.call, line.as_deref_mut()) {
                (Ok(()), Some(call), Some(line)) => line.taken(call, now), // now the device may send one more: a slow caller slows the device
                (Ok(()), ..) => {}
                (Err(()), ..) => break,
            }
        }
        if !self.answer.is_closed() {
            return true;
        }
        self.cancel(line, now);
        false
    }

    /// Sends the requests that came, as far as Link has room.
    fn send(&mut self, line: &mut Line, now: u64) {
        while let (Some(call), Some(items)) = (self.call, self.items.as_mut()) {
            let push = match self.held.take().map_or_else(|| items.try_recv(), Ok) {
                Ok(push) => push,
                Err(TryRecvError::Empty) => return,
                Err(TryRecvError::Disconnected) => Push::Fail(Failure::new(Failure::CANCELLED, "the requests stopped without an end")),
            };
            let most = self.method.max_request;
            let code = match &push {
                Push::Item(bytes) if bytes.len() > most => sys::E_TOO_LARGE,
                Push::Item(bytes) => line.item(call, bytes, now),
                Push::End => line.end(call, now),
                Push::Fail(_) => sys::OK,
            };
            match (code, push) {
                (sys::OK, Push::Item(_)) => {}
                (sys::OK, Push::End) | (sys::E_NOT_FOUND | sys::E_NOT_OPEN, _) => self.items = None, // over, or the end of the call is on its way
                (sys::OK, Push::Fail(failure)) => self.fail(line, failure, now),
                (sys::E_WOULD_BLOCK, push) => {
                    self.held = Some(push);
                    return;
                }
                (sys::E_TOO_LARGE, _) => self.fail(line, Failure::too_long(self.method), now),
                (code, _) => self.fail(line, Failure::unsent(code), now),
            }
        }
    }

    /// Gives the call up because of this side.
    fn fail(&mut self, line: &mut Line, failure: Failure, now: u64) {
        self.cancel(Some(line), now);
        self.end(Err(failure));
    }

    /// Tells the device that nobody waits any more.
    fn cancel(&mut self, line: Option<&mut Line>, now: u64) {
        if let (Some(call), Some(line)) = (self.call.take(), line) {
            line.cancel(call, now);
        }
    }

    /// Notes the end of the call.
    fn end(&mut self, how: Result<Vec<u8>, Failure>) {
        self.call = None;
        self.items = None;
        self.parts.push_back(Part::End(how));
    }
}
