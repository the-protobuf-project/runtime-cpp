// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! The thread that owns the link: Link has no locks, so nobody else touches it. It takes the calls from a channel and makes them.
use std::collections::VecDeque;
use std::sync::mpsc::{Receiver, RecvTimeoutError};
use std::time::{Duration, Instant};

use tokio::sync::mpsc;

use crate::failure::Failure;
use crate::flight::{Flight, Part, Push};
use crate::line::Line;
use crate::port::{LOOK_MS, Port};
use crate::sys;
use crate::table::{Kind, Method};

/// How long a call waits for a session, in milliseconds.
const SESSION_WAIT_MS: u64 = 3000;
/// The most calls that wait for their turn.
const MOST_WAITING: usize = 64;

/// The most streams at a time. A device with room for fewer calls says so itself.
const MOST_STREAMS: usize = 3;

/// What the thread is asked for.
pub(crate) enum Ask {
    /// A call.
    Call(Job),
    /// To say goodbye to the device and end.
    Close,
}

/// A call that somebody waits for. Whoever drops the other end of answer has given it up.
pub(crate) struct Job {
    pub(crate) method: &'static Method,
    /// The request; empty when the requests are a stream.
    pub(crate) request: Vec<u8>,
    pub(crate) items: Option<mpsc::Receiver<Push>>,
    pub(crate) arrived: Instant,
    pub(crate) until: Option<Instant>,
    pub(crate) answer: mpsc::Sender<Part>,
}

impl Job {
    /// Ends a call that was not sent.
    fn refuse(self, failure: Failure) {
        drop(self.answer.try_send(Part::End(Err(failure)))); // there is room: nothing was put in before
    }
}

/// Runs until it is asked to close or nobody can ask any more.
pub(crate) fn run(mut port: Port, inbox: &Receiver<Ask>) {
    let start = Instant::now();
    let mut waiting: VecDeque<Job> = VecDeque::new();
    let mut flights: Vec<Flight> = Vec::new();
    let mut look_at = 0;
    loop {
        let now = millis(start.elapsed());
        if now >= look_at {
            port.look(now);
            look_at = now + LOOK_MS;
        }
        port.step(now);
        for (call, heard) in port.line().map(Line::heard).unwrap_or_default() {
            if let Some(flight) = flights.iter_mut().find(|flight| flight.is(call)) {
                flight.hear(heard); // else it was given up
            }
        }
        let opening = port.opening();
        flights.retain_mut(|flight| flight.go_on(port.line(), opening, now));
        refuse(&mut port, &mut waiting);
        while let Some(flight) = send(&mut port, &mut waiting, &flights, now) {
            flights.push(flight);
        }
        let pause = match (flights.is_empty(), port.opening()) {
            (false, _) => 1,
            (true, Some(_)) => 2,
            (true, None) => look_at.saturating_sub(now).clamp(1, 50),
        };
        match inbox.recv_timeout(Duration::from_millis(pause)) {
            Ok(Ask::Call(job)) if waiting.len() < MOST_WAITING => waiting.push_back(job),
            Ok(Ask::Call(job)) => job.refuse(Failure::new(Failure::RESOURCE_EXHAUSTED, "too many calls wait for the device")),
            Err(RecvTimeoutError::Timeout) => {}
            Ok(Ask::Close) | Err(RecvTimeoutError::Disconnected) => break,
        }
    }
    port.close();
}

/// Milliseconds as Link counts them.
fn millis(time: Duration) -> u64 {
    u64::try_from(time.as_millis()).unwrap_or(u64::MAX)
}

/// Ends the waiting calls that nobody wants any more, that are late, or that have waited long enough for a session. None of them was sent.
fn refuse(port: &mut Port, waiting: &mut VecDeque<Job>) {
    let open = port.ready().is_some();
    for _ in 0..waiting.len() {
        let Some(job) = waiting.pop_front() else { return };
        let failure = if job.answer.is_closed() {
            continue;
        } else if job.until.is_some_and(|until| Instant::now() >= until) {
            Failure::new(Failure::DEADLINE_EXCEEDED, "the time was over before the call was sent")
        } else if open {
            waiting.push_back(job);
            continue;
        } else if let Some(barred) = port.barred() {
            barred
        } else if job.arrived.elapsed() >= Duration::from_millis(SESSION_WAIT_MS) {
            Failure::gone()
        } else {
            waiting.push_back(job);
            continue;
        };
        job.refuse(failure);
    }
}

/// Sends the next call that may go, when there is one and a session is open. Calls with one answer go one after the other; streams run beside them.
fn send(port: &mut Port, waiting: &mut VecDeque<Job>, flights: &[Flight], now: u64) -> Option<Flight> {
    let opening = port.opening();
    let line = port.ready()?;
    let busy = flights.iter().any(Flight::is_unary);
    let streams = flights.iter().filter(|flight| !flight.is_unary()).count();
    loop {
        let next = waiting.iter().position(|job| !busy || job.method.kind != Kind::Unary)?;
        let job = waiting.remove(next)?;
        let is_stream = job.method.kind != Kind::Unary;
        if is_stream && streams >= MOST_STREAMS {
            job.refuse(Failure::new(Failure::RESOURCE_EXHAUSTED, "too many streams run at once"));
            continue;
        }
        let left = job.until.map_or(u64::MAX, |until| millis(until.saturating_duration_since(Instant::now())));
        let most = if is_stream { sys::MAX_DEADLINE_MS } else { job.method.deadline_ms.max(1) };
        let deadline = u32::try_from(left).unwrap_or(u32::MAX).clamp(1, most);
        match line.start(job.method, &job.request, deadline, now) {
            Ok(call) => return Some(Flight::new(call, opening, job.method, job.items, job.answer)),
            Err(sys::E_WOULD_BLOCK | sys::E_NOT_OPEN) => {
                waiting.insert(next, job); // nothing was sent, so it may wait on
                return None;
            }
            Err(sys::E_TOO_LARGE) => {
                let failure = Failure::too_long(job.method);
                job.refuse(failure);
            }
            Err(sys::E_UNKNOWN_ID) => {
                let failure = Failure::new(Failure::UNIMPLEMENTED, format!("the device does not know {}", job.method.name));
                job.refuse(failure);
            }
            Err(code) => job.refuse(Failure::unsent(code)),
        }
    }
}
