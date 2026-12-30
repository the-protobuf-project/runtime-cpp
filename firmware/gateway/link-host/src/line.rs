// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! One opening of the serial port with a link on it: with src/notes.rs the only module with `unsafe`. Outside the two there are no pointers.
//!
//! Three blocks of memory belong to a `Line` and are given to C by address, so they are allocated once, never moved, and freed only after `tpp_link_conn_close`: the
//! connection, the memory of the link, and what the callbacks write to.
#![allow(unsafe_code)]
use std::ffi::{CString, c_int, c_void};
use std::os::unix::ffi::OsStrExt;
use std::path::Path;
use std::ptr;

use crate::notes::{Heard, Notes, on_event, on_result, on_ritem};
use crate::sys;
use crate::table::{Method, Table};

/// The packet size of a serial line, as the other programs on a computer have it.
const PACKET: u32 = 244;
/// What the peer may encode: protobuf only.
const CODECS: [u8; 1] = [sys::CODEC_PROTOBUF];
/// How many items of a stream may be on their way before somebody took one.
const WINDOW: u32 = 4;

/// An open port with a link on it. It holds raw pointers, so it stays on the thread that made it.
pub(crate) struct Line {
    conn: *mut sys::Conn,
    memory: *mut [u64],
    notes: *mut Notes,
}

/// Why a port could not be opened: the errno of the system, or else Link's code.
pub(crate) enum Refused {
    System(i32),
    Link(i32),
}

impl Line {
    /// Opens the serial device at path. The handshake starts with the first step.
    pub(crate) fn open(path: &Path, table: &'static Table) -> Result<Line, Refused> {
        let path = CString::new(path.as_os_str().as_bytes()).map_err(|_| Refused::Link(-2))?;
        let notes = Box::into_raw(Box::<Notes>::default());
        let config = config(table, notes.cast());
        // SAFETY: config is a whole struct that lives through the call.
        let bytes = unsafe { sys::tpp_link_conn_memory_size(&config) };
        let memory = Box::into_raw(vec![0_u64; bytes.div_ceil(sys::ALIGN) as usize].into_boxed_slice());
        let conn = Box::into_raw(Box::new(sys::Conn { bytes: [0; 328] }));
        let line = Line { conn, memory, notes }; // from here on dropping it closes and frees
        let mut os_error: c_int = 0;
        let options = sys::SerialOptions {
            struct_size: size_of::<sys::SerialOptions>() as u32,
            abi_version: sys::ABI_VERSION,
            mtu: PACKET,
            reserved: 0,
            missing: ptr::null_mut(),
            os_error: &mut os_error,
            wake_signal: ptr::null_mut(),
        };
        // SAFETY: conn and memory are the blocks above, aligned to 8 and as long as said; path ends with a zero byte; options and config live through the call, which
        // copies them, and the digests that config names are static.
        let code = unsafe { sys::tpp_link_serial_connect(conn, path.as_ptr(), &options, &config, memory.cast(), bytes) };
        match code {
            sys::OK => Ok(line),
            sys::E_IO => Err(Refused::System(os_error)),
            other => Err(Refused::Link(other)),
        }
    }

    /// The link of the connection.
    fn link(&self) -> *mut sys::Link {
        // SAFETY: conn is valid as long as self.
        unsafe { sys::tpp_link_conn_link(self.conn) }
    }

    /// Reads, writes and runs what is due. The callbacks run in here.
    pub(crate) fn step(&mut self, now: u64) {
        // SAFETY: conn is valid as long as self; a null pointer says that nobody wants the time of the next step. An error is a line that is silent, which port.rs sees.
        unsafe { sys::tpp_link_conn_step(self.conn, now, ptr::null_mut()) };
    }

    /// True while a session is open.
    pub(crate) fn is_open(&self) -> bool {
        // SAFETY: the link is valid as long as self.
        unsafe { sys::tpp_link_get_state(self.link()) == sys::STATE_OPEN }
    }

    /// Asks the device whether it is there. Link ends the session by itself when nothing answers.
    pub(crate) fn ping(&mut self, now: u64) {
        // SAFETY: the link is valid; without a callback nothing is kept.
        unsafe { sys::tpp_link_ping(self.link(), ptr::null_mut(), None, now) };
    }

    /// Starts a call and returns its id, or Link's code when nothing was sent.
    pub(crate) fn start(&mut self, method: &Method, request: &[u8], deadline_ms: u32, now: u64) -> Result<u32, i32> {
        let args = sys::CallArgs {
            struct_size: size_of::<sys::CallArgs>() as u32,
            abi_version: sys::ABI_VERSION,
            payload: request.as_ptr(),
            user: self.notes.cast(),
            on_result: Some(on_result),
            channel: method.channel,
            id: method.id,
            deadline_ms,
            payload_len: u32::try_from(request.len()).map_err(|_| sys::E_TOO_LARGE)?,
        };
        let mut call = 0;
        // SAFETY: the link is valid; Link copies the arguments and the bytes before it returns; the notes outlive every call, because closing the line ends them all.
        let code = unsafe { sys::tpp_link_call(self.link(), &args, &mut call, now) };
        if code == sys::OK { Ok(call) } else { Err(code) }
    }

    /// Sends an item of the requests of a call. Link copies the bytes.
    pub(crate) fn item(&mut self, call: u32, bytes: &[u8], now: u64) -> i32 {
        let Ok(len) = u32::try_from(bytes.len()) else { return sys::E_TOO_LARGE };
        // SAFETY: the link is valid, and bytes has len bytes that live through the call.
        unsafe { sys::tpp_link_send_item(self.link(), call, bytes.as_ptr(), len, now) }
    }

    /// Says that no more requests come.
    pub(crate) fn end(&mut self, call: u32, now: u64) -> i32 {
        // SAFETY: the link is valid; an id that is over is refused by Link.
        unsafe { sys::tpp_link_end(self.link(), call, now) }
    }

    /// Says that one item of the answers was taken, so that the device may send another.
    pub(crate) fn taken(&mut self, call: u32, now: u64) {
        // SAFETY: as in end.
        unsafe { sys::tpp_link_consume(self.link(), sys::SIDE_CALLER, call, 1, now) };
    }

    /// Gives a call up and tells the device.
    pub(crate) fn cancel(&mut self, call: u32, now: u64) {
        // SAFETY: the link is valid; an id that is over is refused by Link.
        unsafe { sys::tpp_link_cancel(self.link(), call, now) };
    }

    /// How often this side answered "not supported" on this line. Without encryption that is the answer to a device that wants it.
    pub(crate) fn unsupported(&self) -> u32 {
        let (struct_size, abi_version) = (size_of::<sys::Counters>() as u32, sys::ABI_VERSION);
        let mut counters = sys::Counters { struct_size, abi_version, before: [0; 30], refused_unsupported: 0, after: [0; 5] };
        // SAFETY: the link is valid and counters is a whole struct of the size it says.
        unsafe { sys::tpp_link_get_counters(self.link(), &mut counters) };
        counters.refused_unsupported
    }

    /// The events since the last look.
    pub(crate) fn events(&mut self) -> Vec<u32> {
        // SAFETY: the notes are valid as long as self, and no callback runs now, because only the functions above run them.
        unsafe { (*self.notes).events() }
    }

    /// What was heard of the calls since the last look.
    pub(crate) fn heard(&mut self) -> Vec<(u32, Heard)> {
        // SAFETY: as in events.
        unsafe { (*self.notes).heard() }
    }
}

impl Drop for Line {
    fn drop(&mut self) {
        // SAFETY: the three blocks came from Box::into_raw in open and are freed once, here. Closing comes first: it says goodbye to the device, closes the port and ends
        // Link's use of all three. A connection that was never opened is zeroed, which Link takes as empty.
        unsafe {
            sys::tpp_link_conn_close(self.conn);
            drop(Box::from_raw(self.conn));
            drop(Box::from_raw(self.memory));
            drop(Box::from_raw(self.notes));
        }
    }
}

/// The configuration of a link of this table, with the callbacks writing to user.
fn config(table: &'static Table, user: *mut c_void) -> sys::Config {
    // SAFETY: zero is a valid value of every field: a number, a null pointer or None. For Link it means the default or nothing.
    let zero: sys::Config = unsafe { std::mem::zeroed() };
    sys::Config {
        struct_size: size_of::<sys::Config>() as u32,
        abi_version: sys::ABI_VERSION,
        names_prefix_digests: table.digests.as_ptr(),
        codecs: CODECS.as_ptr(),
        user,
        on_event: Some(on_event),
        on_ritem: Some(on_ritem),
        stream_window: WINDOW,
        transport_flags: sys::T_ORDERED,
        max_packet: PACKET,
        mtu: PACKET,
        channels: table.channels,
        max_message: table.max_message,
        rx_slots: 1,
        tx_slots: 1,
        max_calls: 4,
        names_count: table.digests.len().saturating_sub(1) as u32,
        names_digest: table.digests.last().copied().unwrap_or(0),
        schema_digest: table.schema,
        codecs_len: CODECS.len() as u32,
        ..zero
    }
}
