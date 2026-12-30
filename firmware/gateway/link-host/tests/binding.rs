// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! Compares src/sys.rs with the headers of Link: every constant, every struct member and every function is written out as C and given to a C compiler together with the
//! headers. A size, an offset or a parameter that differs is an error of that compiler. Nothing is run and nothing is made.
use std::io::Write;
use std::path::Path;
use std::process::{Command, Stdio};

/// The text of the binding.
const BINDING: &str = include_str!("../src/sys.rs");

/// The names that differ between Rust and C.
const STRUCTS: [(&str, &str); 8] = [
    ("Link", "tpp_link"),
    ("Conn", "tpp_link_conn"),
    ("CallResult", "tpp_link_result"),
    ("Item", "tpp_link_item"),
    ("Event", "tpp_link_event"),
    ("Config", "tpp_link_config"),
    ("CallArgs", "tpp_link_call_args"),
    ("SerialOptions", "tpp_link_serial_options"),
];

/// A Rust type of the binding as C writes it.
fn c_type(rust: &str) -> String {
    let rust = rust.trim();
    if rust.starts_with("Option<extern") {
        let callback = if rust.contains("CallResult") { "tpp_link_result" } else { "tpp_link_event" };
        return format!("void (*)(void *, const {callback} *)");
    }
    for (mark, before) in [("*mut ", ""), ("*const ", "const ")] {
        if let Some(to) = rust.strip_prefix(mark) {
            return format!("{before}{} *", c_type(to));
        }
    }
    let plain = [
        ("u8", "uint8_t"),
        ("u32", "uint32_t"),
        ("i32", "int32_t"),
        ("u64", "uint64_t"),
        ("c_int", "int"),
        ("c_char", "char"),
        ("c_void", "void"),
        ("Counters", "tpp_link_counters"),
    ];
    let found = plain.iter().chain(&STRUCTS).find(|(name, _)| *name == rust);
    found.unwrap_or_else(|| panic!("no C name for {rust}")).1.to_owned()
}

/// Splits the parameters of a function at the commas that are not inside a callback type.
fn split(text: &str) -> Vec<&str> {
    let (mut parts, mut depth, mut from) = (Vec::new(), 0, 0);
    for (at, c) in text.char_indices() {
        match c {
            '(' => depth += 1,
            ')' => depth -= 1,
            ',' if depth == 0 => {
                parts.push(&text[from..at]);
                from = at + 1;
            }
            _ => {}
        }
    }
    parts.push(&text[from..]);
    parts.into_iter().filter(|part| !part.trim().is_empty()).collect()
}

/// The C line that says that a function has exactly these parameters and this result.
fn function(line: &str) -> String {
    let (name, rest) = line.trim().trim_start_matches("pub fn ").split_once('(').expect("a function");
    let end = rest.rfind(") -> ").or_else(|| rest.rfind(");")).expect("the end of the parameters");
    let result = rest[end..].strip_prefix(") -> ").map_or("void".to_owned(), |r| c_type(r.trim_end_matches(';')));
    let types: Vec<String> = split(&rest[..end]).iter().map(|p| c_type(p.split_once(':').expect("a parameter").1)).collect();
    let types = if types.is_empty() { "void".to_owned() } else { types.join(", ") };
    format!("_Static_assert(_Generic(&{name}, {result} (*)({types}): 1, default: 0), \"{name}\");")
}

/// The C lines for the constants: the C name is the Rust one behind TPP_LINK_.
fn constants(out: &mut Vec<String>) {
    for line in BINDING.lines().filter_map(|line| line.strip_prefix("pub const ")) {
        let (name, rest) = line.split_once(':').expect("a constant");
        let value = rest.split_once('=').expect("a value").1.trim().trim_end_matches(';').replace('_', "");
        out.push(format!("_Static_assert(TPP_LINK_{name} == {value}, \"{name}\");"));
    }
}

/// The C lines for the members of the structs, by their offsets as Rust has them, and for the sizes.
macro_rules! offsets {
    ($out:ident, $rust:ident as $c:literal: $($field:ident)*) => {
        $($out.push(format!("_Static_assert(offsetof({}, {}) == {}, \"{}.{}\");", $c, stringify!($field), std::mem::offset_of!(tpp_link_host::sys::$rust, $field), $c, stringify!($field)));)*
        $out.push(format!("_Static_assert(sizeof({}) == {} && _Alignof({}) == {}, \"{}\");", $c, size_of::<tpp_link_host::sys::$rust>(), $c, align_of::<tpp_link_host::sys::$rust>(), $c));
    };
}

#[test]
fn the_binding_is_what_the_headers_say() {
    let mut out = vec![
        "#include <stddef.h>".to_owned(),
        "#include <tpp/link.h>".to_owned(),
        "#include <tpp/link/core/limits.h>".to_owned(),
        "#include \"link/drivers/serial/connect.h\"".to_owned(),
    ];
    constants(&mut out);
    offsets!(out, Conn as "tpp_link_conn":);
    offsets!(out, CallResult as "tpp_link_result": struct_size abi_version link payload call_id status payload_len reserved);
    offsets!(out, Item as "tpp_link_item": struct_size abi_version link payload channel call_id payload_len reserved);
    offsets!(out, Event as "tpp_link_event": struct_size abi_version link code arg arg2 reserved);
    offsets!(out, Config as "tpp_link_config": struct_size abi_version names_prefix_digests codecs user on_message on_request on_event nonce transport_flags max_packet mtu
        channels max_message rx_slots tx_slots max_calls frag_window ack_timeout_ms retries reassembly_timeout_ms setup_timeout_ms names_count names_digest schema_digest
        codecs_len reserved stream_window reserved2 on_item on_ritem);
    offsets!(out, CallArgs as "tpp_link_call_args": struct_size abi_version payload user on_result channel id deadline_ms payload_len);
    offsets!(out, Counters as "tpp_link_counters": struct_size abi_version refused_unsupported);
    offsets!(out, SerialOptions as "tpp_link_serial_options": struct_size abi_version mtu reserved missing os_error wake_signal);
    let block = BINDING.split_once("unsafe extern \"C\" {").expect("the functions").1;
    // rustfmt may break a long line, so a function ends at its semicolon.
    let functions: Vec<String> = block
        .split_inclusive(';')
        .map(|f| f.split_whitespace().collect::<Vec<_>>().join(" "))
        .filter(|f| f.starts_with("pub fn "))
        .map(|f| function(&f))
        .collect();
    assert_eq!(functions.len(), 14, "a function was not read");
    out.extend(functions);
    let text = out.join("\n") + "\n";
    assert!(compiles(&text, Stdio::inherit()), "src/sys.rs and the headers of Link differ, see above:\n{text}");
    // The check itself is checked: one wrong number and one wrong parameter must be found.
    assert!(!compiles(&text.replacen("== 328", "== 336", 1), Stdio::null()), "a wrong size was not found");
    assert!(
        !compiles(&text.replacen("const tpp_link_call_args *, uint32_t *", "const tpp_link_call_args *, uint64_t *", 1), Stdio::null()),
        "a wrong parameter was not found"
    );
}

#[test]
fn the_library_has_the_version_of_the_headers() {
    #[allow(unsafe_code)]
    // SAFETY: the function takes nothing and returns a constant.
    let version = unsafe { tpp_link_host::sys::tpp_link_abi_version() };
    assert_eq!(version, tpp_link_host::sys::ABI_VERSION);
}

/// True when the C compiler takes the text; its complaints go where the caller says.
fn compiles(text: &str, complaints: Stdio) -> bool {
    let root = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../..");
    let mut cc = Command::new("cc")
        .args(["-std=c11", "-Wall", "-Werror", "-fsyntax-only", "-x", "c", "-"])
        .arg(format!("-I{}", root.display()))
        .arg(format!("-I{}", root.join("link/include").display()))
        .stdin(Stdio::piped())
        .stderr(complaints)
        .spawn()
        .expect("a C compiler named cc");
    cc.stdin.take().expect("its input").write_all(text.as_bytes()).expect("to write");
    cc.wait().expect("cc").success()
}
