//! What Link's callbacks write down for the owner of the line. They only push to a list: nothing of the program runs inside Link.
#![allow(unsafe_code)]
use std::cell::RefCell;
use std::ffi::c_void;

use crate::sys;

/// A call that ended: its id, its status, and the bytes of the answer when the status is 0.
pub(crate) struct Ended {
    pub(crate) call: u32,
    pub(crate) status: u32,
    pub(crate) bytes: Vec<u8>,
}

/// What the callbacks leave for the owner of the line.
#[derive(Default)]
pub(crate) struct Notes {
    events: RefCell<Vec<u32>>,
    ended: RefCell<Vec<Ended>>,
}

impl Notes {
    /// The events since the last look.
    pub(crate) fn events(&self) -> Vec<u32> {
        self.events.take()
    }

    /// The calls that ended since the last look.
    pub(crate) fn ended(&self) -> Vec<Ended> {
        self.ended.take()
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
    let bytes = if result.status != 0 || result.payload.is_null() {
        Vec::new()
    } else {
        // SAFETY: Link gives payload_len bytes at payload, valid until this returns.
        unsafe { std::slice::from_raw_parts(result.payload, result.payload_len as usize) }.to_vec()
    };
    notes.ended.borrow_mut().push(Ended { call: result.call_id, status: result.status, bytes });
}
