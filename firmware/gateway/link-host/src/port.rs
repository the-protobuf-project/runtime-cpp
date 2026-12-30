// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! The life of the port: a device may be unplugged, come back, or fall silent, and the program goes on.
use std::io;
use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};

use crate::failure::Failure;
use crate::line::{Line, Refused};
use crate::sys;
use crate::table::Table;

/// Milliseconds between two looks at the port.
pub(crate) const LOOK_MS: u64 = 500;
/// Milliseconds between two questions whether the device is there.
const PING_MS: u64 = 2000;
/// A port with no session for so many milliseconds is closed and opened again.
const STUCK_MS: u64 = 15_000;

/// Which device a path names: its file system, its number there, and the number of the device itself.
type Place = (u64, u64, u64);

/// The port and the line on it, when there is one.
pub(crate) struct Port {
    path: PathBuf,
    table: &'static Table,
    say: Box<dyn Fn(&str) + Send>,
    said: String,
    line: Option<Line>,
    place: Option<Place>,
    openings: u64,
    alive_at: u64,
    ping_at: u64,
    there: bool,
    barred: Option<&'static str>,
}

impl Port {
    /// The port at path. It need not be there yet. say gets a sentence for a person when something changes.
    pub(crate) fn new(path: PathBuf, table: &'static Table, say: Box<dyn Fn(&str) + Send>) -> Port {
        Port { path, table, say, said: String::new(), line: None, place: None, openings: 0, alive_at: 0, ping_at: 0, there: false, barred: None }
    }

    /// The number of this opening of the port, or None while it is closed. A call belongs to one opening.
    pub(crate) fn opening(&self) -> Option<u64> {
        self.line.as_ref().map(|_| self.openings)
    }

    /// The line, when a session is open on it.
    pub(crate) fn ready(&mut self) -> Option<&mut Line> {
        self.line.as_mut().filter(|line| line.is_open())
    }

    /// The line, with or without a session.
    pub(crate) fn line(&mut self) -> Option<&mut Line> {
        self.line.as_mut()
    }

    /// Why no session can open with this device, however long one waits.
    pub(crate) fn barred(&self) -> Option<Failure> {
        self.barred.map(|why| Failure::new(Failure::FAILED_PRECONDITION, why))
    }

    /// Moves bytes, and hears what the link has to say.
    pub(crate) fn step(&mut self, now: u64) {
        let Some(line) = self.line.as_mut() else { return };
        line.step(now);
        if line.is_open() {
            self.alive_at = now;
            self.barred = None;
        }
        let events = line.events();
        if events.contains(&sys::EV_NAMES_DIFFER) {
            self.bar("the device was built from another proto: build this program and the firmware from the same one");
        } else if events.contains(&sys::EV_SCHEMAS_DIFFER) {
            self.tell("the device was built from another version of the proto; the calls go on");
        }
        self.notice();
    }

    /// Looks after the port; to be called every LOOK_MS.
    pub(crate) fn look(&mut self, now: u64) {
        // Reading does not tell that a serial line is gone: it reads as silence. So the path is looked at.
        let gone = self.line.is_some() && place(&self.path).ok() != self.place;
        if gone || (self.line.is_some() && now.saturating_sub(self.alive_at) > STUCK_MS) {
            self.line = None;
        }
        if gone {
            self.barred = None; // the next device may be another one
        }
        if self.line.is_none() {
            self.open(now);
        }
        let due = now >= self.ping_at;
        if let Some(line) = self.ready() {
            if due {
                line.ping(now);
                self.ping_at = now + PING_MS;
            }
        } else if self.line.as_ref().is_some_and(|line| line.unsupported() > 0) {
            self.bar("the device has encryption, which this program cannot do yet: no session");
        }
        self.notice();
    }

    /// Says when the device came or went.
    fn notice(&mut self) {
        let open = self.ready().is_some();
        if open != self.there {
            self.there = open;
            self.tell(if open { "the device is there" } else { "the device is gone" });
        }
    }

    /// Closes the port and says goodbye to the device, which then knows that nobody listens.
    pub(crate) fn close(&mut self) {
        self.line = None;
    }

    /// Opens the port when it is there. A port that is not there yet is no fault: the next look tries again.
    fn open(&mut self, now: u64) {
        let Ok(place) = place(&self.path) else { return };
        match Line::open(&self.path, self.table) {
            Ok(line) => {
                self.line = Some(line);
                self.place = Some(place);
                self.openings += 1;
                self.alive_at = now;
                self.ping_at = now;
            }
            Err(Refused::System(errno)) => self.tell(&format!("cannot open {}: {}", self.path.display(), io::Error::from_raw_os_error(errno))),
            Err(Refused::Link(code)) => self.tell(&format!("cannot open {}: Link says {code}", self.path.display())),
        }
    }

    /// Notes that this device and this program cannot talk.
    fn bar(&mut self, why: &'static str) {
        self.barred = Some(why);
        self.tell(why);
    }

    /// Says a sentence, once in a row.
    fn tell(&mut self, sentence: &str) {
        if self.said != sentence {
            self.said = sentence.to_owned();
            (self.say)(sentence);
        }
    }
}

/// Which device the path names now.
fn place(path: &Path) -> io::Result<Place> {
    let found = std::fs::metadata(path)?;
    Ok((found.dev(), found.ino(), found.rdev()))
}
