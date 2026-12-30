// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! The handle that a program has of its device.
use std::io;
use std::path::PathBuf;
use std::sync::mpsc::{Sender, channel};
use std::sync::{Arc, Mutex, PoisonError};
use std::thread::{Builder, JoinHandle};
use std::time::{Duration, Instant};

use tokio::sync::mpsc;

use crate::answers::Answers;
use crate::failure::Failure;
use crate::flight::Push;
use crate::port::Port;
use crate::table::{Method, Table};
use crate::thread::{Ask, Job, run};

/// The device on a serial port. A thread of its own keeps the link open, opens the port again when the device was unplugged and is back, and asks every two seconds
/// whether it is there. A clone is the same device. The thread ends with `close`, or with the last clone.
#[derive(Clone)]
pub struct Device {
    inner: Arc<Inner>,
}

/// What the clones share.
struct Inner {
    asks: Sender<Ask>,
    thread: Mutex<Option<JoinHandle<()>>>,
}

impl Device {
    /// Takes the port by its path, such as `/dev/NAME`. The port need not be there yet. say gets a sentence when the device comes, goes or cannot be talked to.
    ///
    /// # Errors
    /// When the system gives no thread.
    pub fn open(path: impl Into<PathBuf>, table: &'static Table, say: impl Fn(&str) + Send + 'static) -> io::Result<Device> {
        let (asks, inbox) = channel();
        let (path, say) = (path.into(), Box::new(say));
        // The port is made on its thread: it holds a line, which never leaves it.
        let thread = Builder::new().name("tpp-link".to_owned()).spawn(move || run(Port::new(path, table, say), &inbox))?;
        Ok(Device { inner: Arc::new(Inner { asks, thread: Mutex::new(Some(thread)) }) })
    }

    /// Makes a call with the encoded request and returns the encoded answer. patience is how long the caller waits at most; without it the deadline of the method counts
    /// alone. The call waits up to 3 seconds for a session. It is sent at most once, whatever happens. Dropping the future cancels it.
    ///
    /// # Errors
    /// The failure of the device as it is, or `UNAVAILABLE` when the device is not there.
    pub async fn call(&self, method: &'static Method, request: Vec<u8>, patience: Option<Duration>) -> Result<Vec<u8>, Failure> {
        self.start(method, request, None, patience)?.last().await
    }

    /// Starts a call with a stream of answers and one encoded request. What `call` says holds here too, but the time is that of the whole stream: 34 minutes without patience.
    /// The device sends as fast as the answers are taken, and at most five are kept here. Dropping the answers cancels the call.
    ///
    /// # Errors
    /// When the request is too long. Every other failure is the last thing that the answers give.
    pub fn answers(&self, method: &'static Method, request: Vec<u8>, patience: Option<Duration>) -> Result<Answers, Failure> {
        self.start(method, request, None, patience)
    }

    /// Starts a call with a stream of requests. They are taken from the channel as fast as the device takes them; `Push::End` ends them. The answers are those of
    /// `answers`, or one, which `Answers::last` waits for.
    ///
    /// # Errors
    /// When the device was closed.
    pub fn requests(&self, method: &'static Method, items: mpsc::Receiver<Push>, patience: Option<Duration>) -> Result<Answers, Failure> {
        self.start(method, Vec::new(), Some(items), patience)
    }

    /// Hands a call to the thread.
    fn start(&self, method: &'static Method, request: Vec<u8>, items: Option<mpsc::Receiver<Push>>, patience: Option<Duration>) -> Result<Answers, Failure> {
        if request.len() > method.max_request {
            return Err(Failure::too_long(method));
        }
        let (answer, answers) = mpsc::channel(1);
        let arrived = Instant::now();
        let until = patience.and_then(|time| arrived.checked_add(time));
        self.inner.asks.send(Ask::Call(Job { method, request, items, arrived, until, answer })).map_err(|_| Failure::gone())?;
        Ok(Answers::new(answers))
    }

    /// Says goodbye to the device, closes the port and waits until that is done. Calls that are still open end with `UNAVAILABLE`.
    pub fn close(&self) {
        self.inner.close();
    }
}

impl Inner {
    /// Ends the thread, once.
    fn close(&self) {
        let thread = self.thread.lock().unwrap_or_else(PoisonError::into_inner).take();
        if let Some(thread) = thread {
            drop(self.asks.send(Ask::Close));
            drop(thread.join());
        }
    }
}

impl Drop for Inner {
    fn drop(&mut self) {
        self.close();
    }
}
