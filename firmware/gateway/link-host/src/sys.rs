// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! Link's C interface as Rust sees it: the constants, the structs and the functions that src/line.rs and src/notes.rs use, written by hand from `tpp/link/codes.h`, `types.h`,
//! `functions.h`, `link/drivers/conn/conn.h` and `link/drivers/serial/connect.h`. The test tests/binding.rs has a C compiler compare every line of it with those headers.
use std::ffi::{c_char, c_int, c_void};

#[cfg(not(target_pointer_width = "64"))]
compile_error!("the structs of this binding are written for 64 bits");

/// `TPP_LINK_ABI_VERSION`.
pub const ABI_VERSION: u32 = 0x0001_0003;
/// `TPP_LINK_ALIGN`.
pub const ALIGN: u32 = 8;
/// `TPP_LINK_OK`.
pub const OK: i32 = 0;
/// `TPP_LINK_E_WOULD_BLOCK`.
pub const E_WOULD_BLOCK: i32 = -1;
/// `TPP_LINK_E_NOT_OPEN`.
pub const E_NOT_OPEN: i32 = -6;
/// `TPP_LINK_E_UNKNOWN_ID`.
pub const E_UNKNOWN_ID: i32 = -7;
/// `TPP_LINK_E_TOO_LARGE`.
pub const E_TOO_LARGE: i32 = -8;
/// `TPP_LINK_E_NOT_FOUND`.
pub const E_NOT_FOUND: i32 = -10;
/// `TPP_LINK_E_IO`.
pub const E_IO: i32 = -14;
/// `TPP_LINK_T_ORDERED`.
pub const T_ORDERED: u32 = 4;
/// `TPP_LINK_STATE_OPEN`.
pub const STATE_OPEN: u32 = 3;
/// `TPP_LINK_CODEC_PROTOBUF`.
pub const CODEC_PROTOBUF: u8 = 1;
/// `TPP_LINK_SIDE_CALLER`.
pub const SIDE_CALLER: u32 = 0;
/// `TPP_LINK_MAX_DEADLINE_MS`.
pub const MAX_DEADLINE_MS: u32 = 2_097_151;
/// `TPP_LINK_EV_NAMES_DIFFER`.
pub const EV_NAMES_DIFFER: u32 = 4;
/// `TPP_LINK_EV_SCHEMAS_DIFFER`.
pub const EV_SCHEMAS_DIFFER: u32 = 5;

/// `tpp_link`: only its address means something.
#[repr(C)]
pub struct Link {
    opaque: [u8; 0],
}

/// `tpp_link_conn`: the caller's storage, whose content belongs to C.
#[repr(C, align(8))]
pub struct Conn {
    /// The bytes of the C struct.
    pub bytes: [u8; 328],
}

/// `tpp_link_result`: how a call ended.
#[repr(C)]
pub struct CallResult {
    pub struct_size: u32,
    pub abi_version: u32,
    pub link: *mut Link,
    pub payload: *const u8,
    pub call_id: u32,
    pub status: u32,
    pub payload_len: u32,
    pub reserved: u32,
}

/// `tpp_link_item`: an item of a stream arrived.
#[repr(C)]
pub struct Item {
    pub struct_size: u32,
    pub abi_version: u32,
    pub link: *mut Link,
    pub payload: *const u8,
    pub channel: u32,
    pub call_id: u32,
    pub payload_len: u32,
    pub reserved: u32,
}

/// `tpp_link_event`: something happened to the session.
#[repr(C)]
pub struct Event {
    pub struct_size: u32,
    pub abi_version: u32,
    pub link: *mut Link,
    pub code: u32,
    pub arg: i32,
    pub arg2: i32,
    pub reserved: u32,
}

/// `tpp_link_config`. The callbacks that this binding never sets are pointers to nothing.
#[repr(C)]
pub struct Config {
    pub struct_size: u32,
    pub abi_version: u32,
    pub names_prefix_digests: *const u32,
    pub codecs: *const u8,
    pub user: *mut c_void,
    pub on_message: *const c_void,
    pub on_request: *const c_void,
    pub on_event: Option<extern "C" fn(*mut c_void, *const Event)>,
    pub nonce: *const c_void,
    pub transport_flags: u32,
    pub max_packet: u32,
    pub mtu: u32,
    pub channels: u32,
    pub max_message: u32,
    pub rx_slots: u32,
    pub tx_slots: u32,
    pub max_calls: u32,
    pub frag_window: u32,
    pub ack_timeout_ms: u32,
    pub retries: u32,
    pub reassembly_timeout_ms: u32,
    pub setup_timeout_ms: u32,
    pub names_count: u32,
    pub names_digest: u32,
    pub schema_digest: u32,
    pub codecs_len: u32,
    pub reserved: u32,
    pub stream_window: u32,
    pub reserved2: u32,
    pub on_item: *const c_void,
    pub on_ritem: Option<extern "C" fn(*mut c_void, *const Item) -> i32>,
}

/// `tpp_link_call_args`: what a call is started with.
#[repr(C)]
pub struct CallArgs {
    pub struct_size: u32,
    pub abi_version: u32,
    pub payload: *const u8,
    pub user: *mut c_void,
    pub on_result: Option<extern "C" fn(*mut c_void, *const CallResult)>,
    pub channel: u32,
    pub id: u32,
    pub deadline_ms: u32,
    pub payload_len: u32,
}

/// `tpp_link_counters`: only the counter that this binding reads has a name of its own.
#[repr(C)]
pub struct Counters {
    pub struct_size: u32,
    pub abi_version: u32,
    pub before: [u32; 30],
    pub refused_unsupported: u32,
    pub after: [u32; 5],
}

/// `tpp_link_serial_options`.
#[repr(C)]
pub struct SerialOptions {
    pub struct_size: u32,
    pub abi_version: u32,
    pub mtu: u32,
    pub reserved: u32,
    pub missing: *mut u32,
    pub os_error: *mut c_int,
    pub wake_signal: *mut c_void,
}

// SAFETY: the test tests/binding.rs has a C compiler check that each of these is the function that the headers of Link declare.
#[allow(unsafe_code)]
unsafe extern "C" {
    pub fn tpp_link_abi_version() -> u32;
    pub fn tpp_link_conn_memory_size(config: *const Config) -> u32;
    pub fn tpp_link_conn_link(conn: *const Conn) -> *mut Link;
    pub fn tpp_link_conn_step(conn: *mut Conn, now_ms: u64, next_ms: *mut u64) -> i32;
    pub fn tpp_link_conn_close(conn: *mut Conn);
    pub fn tpp_link_serial_connect(
        conn: *mut Conn,
        path: *const c_char,
        options: *const SerialOptions,
        config: *const Config,
        memory: *mut c_void,
        memory_len: u32,
    ) -> i32;
    pub fn tpp_link_call(l: *mut Link, a: *const CallArgs, call_id: *mut u32, now_ms: u64) -> i32;
    pub fn tpp_link_cancel(l: *mut Link, call_id: u32, now_ms: u64) -> i32;
    pub fn tpp_link_send_item(l: *mut Link, call_id: u32, payload: *const u8, len: u32, now_ms: u64) -> i32;
    pub fn tpp_link_end(l: *mut Link, call_id: u32, now_ms: u64) -> i32;
    pub fn tpp_link_consume(l: *mut Link, side: u32, call_id: u32, n: u32, now_ms: u64) -> i32;
    pub fn tpp_link_ping(l: *mut Link, user: *mut c_void, on_result: Option<extern "C" fn(*mut c_void, *const CallResult)>, now_ms: u64) -> i32;
    pub fn tpp_link_get_state(l: *const Link) -> u32;
    pub fn tpp_link_get_counters(l: *const Link, out: *mut Counters) -> i32;
}
