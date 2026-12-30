// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! What Link's callbacks write down for the owner of the line. They only push to a list: nothing of the program runs inside Link.
#![allow(unsafe_code)]
use std::cell::RefCell;
use std::ffi::c_void;

use crate::sys;

/// What was heard of a call.
pub(crate) enum Heard {
    /// An item of its answers.
    Item(Vec<u8>),
    /// It ended with this status, and with the bytes of the answer when the status is 0.
    Ended(u32, Vec<u8>),
}

/// What the callbacks leave for the owner of the line.
#[derive(Default)]
pub(crate) struct Notes {
    events: RefCell<Vec<u32>>,
    heard: RefCell<Vec<(u32, Heard)>>,
}

impl Notes {
    /// The events since the last look.
    pub(crate) fn events(&self) -> Vec<u32> {
        self.events.take()
    }

    /// What was heard of the calls since the last look, each with the id of its call, in the order in which it came.
    pub(crate) fn heard(&self) -> Vec<(u32, Heard)> {
        self.heard.take()
    }
}

/// Link's callback for an event.
pub(crate) extern "C" fn on_event(user: *mut c_void, event: *const sys::Event) {
    // SAFETY: user is the notes of the line that is stepped now, and event is valid until this returns; both are what open and Link's header say.
    let (notes, event) = unsafe { (&*user.cast::<Notes>(), &*event) };
    notes.events.borrow_mut().push(event.code);
}

/// Link's callback for the end of a call.
pub(crate) extern "C" fn on_result(user: *mut c_void, result: *const sys::CallResult) {
    // SAFETY: as in on_event.
    let (notes, result) = unsafe { (&*user.cast::<Notes>(), &*result) };
    let len = if result.status == 0 { result.payload_len } else { 0 };
    // SAFETY: Link gives payload_len bytes at payload, valid until this returns.
    let bytes = unsafe { copy(result.payload, len) };
    notes.heard.borrow_mut().push((result.call_id, Heard::Ended(result.status, bytes)));
}

/// Link's callback for an item of the answers. OK says that it arrived; that it was taken is said later, by `Line::taken`.
pub(crate) extern "C" fn on_ritem(user: *mut c_void, item: *const sys::Item) -> i32 {
    // SAFETY: as in on_event.
    let (notes, item) = unsafe { (&*user.cast::<Notes>(), &*item) };
    // SAFETY: as in on_result.
    let bytes = unsafe { copy(item.payload, item.payload_len) };
    notes.heard.borrow_mut().push((item.call_id, Heard::Item(bytes)));
    sys::OK
}

/// Copies len bytes.
///
/// # Safety
/// payload must be null or point to len bytes.
unsafe fn copy(payload: *const u8, len: u32) -> Vec<u8> {
    if payload.is_null() || len == 0 {
        return Vec::new();
    }
    // SAFETY: the caller says so.
    unsafe { std::slice::from_raw_parts(payload, len as usize) }.to_vec()
}
