//! The thread that owns the link: Link has no locks, so nobody else touches it. It takes the calls from a channel and makes them one after the other.
use std::collections::VecDeque;
use std::sync::mpsc::{Receiver, RecvTimeoutError};
use std::time::{Duration, Instant};

use tokio::sync::oneshot;

use crate::failure::Failure;
use crate::port::{LOOK_MS, Port};
use crate::sys;
use crate::table::Method;

/// How long a call waits for a session, in milliseconds.
const SESSION_WAIT_MS: u64 = 3000;
/// The most calls that wait for their turn.
const MOST_WAITING: usize = 64;

/// How a call ends: the bytes of the answer or a failure.
pub(crate) type Answer = Result<Vec<u8>, Failure>;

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
    pub(crate) request: Vec<u8>,
    pub(crate) arrived: Instant,
    pub(crate) until: Option<Instant>,
    pub(crate) answer: oneshot::Sender<Answer>,
}

/// The call that the device has now: it was sent once and is never sent again.
struct Flight {
    call: u32,
    opening: Option<u64>,
    answer: oneshot::Sender<Answer>,
}

/// Runs until it is asked to close or nobody can ask any more.
pub(crate) fn run(mut port: Port, inbox: &Receiver<Ask>) {
    let start = Instant::now();
    let mut waiting: VecDeque<Job> = VecDeque::new();
    let mut flight: Option<Flight> = None;
    let mut look_at = 0;
    loop {
        let now = millis(start.elapsed());
        if now >= look_at {
            port.look(now);
            look_at = now + LOOK_MS;
        }
        port.step(now);
        flight = flight.and_then(|flying| settle(&mut port, flying, now));
        refuse(&mut port, &mut waiting);
        if flight.is_none() {
            flight = send(&mut port, &mut waiting, now);
        }
        let pause = match (&flight, port.opening()) {
            (Some(_), _) => 1,
            (None, Some(_)) => 2,
            (None, None) => look_at.saturating_sub(now).clamp(1, 50),
        };
        match inbox.recv_timeout(Duration::from_millis(pause)) {
            Ok(Ask::Call(job)) if waiting.len() < MOST_WAITING => waiting.push_back(job),
            Ok(Ask::Call(job)) => drop(job.answer.send(Err(Failure::new(Failure::RESOURCE_EXHAUSTED, "too many calls wait for the device")))),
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

/// Looks whether the call is over. A call whose port was closed is gone with that link.
fn settle(port: &mut Port, flight: Flight, now: u64) -> Option<Flight> {
    let same = flight.opening == port.opening();
    let Some(line) = port.line().filter(|_| same) else {
        drop(flight.answer.send(Err(Failure::from_status(Failure::UNAVAILABLE))));
        return None;
    };
    if let Some(ended) = line.ended().into_iter().find(|ended| ended.call == flight.call) {
        drop(flight.answer.send(if ended.status == 0 { Ok(ended.bytes) } else { Err(Failure::from_status(ended.status)) }));
        return None;
    }
    if flight.answer.is_closed() {
        line.cancel(flight.call, now);
        return None;
    }
    Some(flight)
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
        drop(job.answer.send(Err(failure)));
    }
}

/// Sends the next call, when there is one and a session is open.
fn send(port: &mut Port, waiting: &mut VecDeque<Job>, now: u64) -> Option<Flight> {
    let opening = port.opening();
    let line = port.ready()?;
    let job = waiting.pop_front()?;
    let left = job.until.map_or(u64::MAX, |until| millis(until.saturating_duration_since(Instant::now())));
    let deadline = u32::try_from(left).unwrap_or(u32::MAX).clamp(1, job.method.deadline_ms.max(1));
    match line.start(job.method, &job.request, deadline, now) {
        Ok(call) => return Some(Flight { call, opening, answer: job.answer }),
        Err(sys::E_WOULD_BLOCK | sys::E_NOT_OPEN) => waiting.push_front(job), // nothing was sent, so it may wait on
        Err(code) => {
            let failure = match code {
                sys::E_TOO_LARGE => Failure::new(Failure::INVALID_ARGUMENT, "the request is longer than the device takes"),
                sys::E_UNKNOWN_ID => Failure::new(Failure::UNIMPLEMENTED, format!("the device does not know {}", job.method.name)),
                _ => Failure::new(Failure::INTERNAL, format!("the call could not be sent: Link says {code}")),
            };
            drop(job.answer.send(Err(failure)));
        }
    }
    None
}
