// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! Compiles Link's C core, its connection layer and its serial driver for a computer: the sources that link/CMakeLists.txt builds with TPP_LINK_BOARD=host. Nothing is
//! copied: the files are read where they lie, in link/ of the same checkout.
use std::fs;
use std::path::{Path, PathBuf};

/// The folders whose C files are all part of the core.
const CORE: [&str; 3] = ["src/tpp/link/core", "src/tpp/link/frame", "src/tpp/link/security"];

/// The other sources: the connection, the serial driver, and the parts of the platform "host" under them.
const HOST: [&str; 9] = [
    "drivers/shared/pump.c",
    "drivers/conn/conn.c",
    "drivers/conn/hooks.c",
    "drivers/conn/step.c",
    "drivers/serial/pty.c",
    "drivers/serial/pty_io.c",
    "drivers/serial/connect.c",
    "platforms/os/posix/os.c",
    "platforms/boards/host/board.c",
];

/// The UART of a computer.
const UART: &str = "platforms/stacks/uart/termios";

fn main() {
    let here = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").expect("cargo sets CARGO_MANIFEST_DIR"));
    // The crate may be reached through a symbolic link, so its real place decides where link/ is.
    let here = here.canonicalize().expect("the folder of this crate");
    let root = here.ancestors().nth(3).expect("this crate lies in firmware/gateway/link-host of runtime-cpp");
    let link = root.join("link");
    let mut sources: Vec<PathBuf> = HOST.iter().map(|name| link.join(name)).collect();
    for folder in CORE.iter().chain([&UART]) {
        sources.extend(c_files(&link.join(folder)));
    }
    cc::Build::new()
        .std("c11")
        .include(root)
        .include(link.join("include"))
        .include(link.join("src"))
        .include(link.join("platforms/boards/host"))
        .files(&sources)
        .compile("tpp_link_host_c");
    for folder in ["include", "src", "drivers", "platforms"] {
        println!("cargo:rerun-if-changed={}", link.join(folder).display());
    }
}

/// The C files of a folder and of its subfolders (the core has one per submodule, docs/layout.md), in the order of their paths.
fn c_files(folder: &Path) -> Vec<PathBuf> {
    let entries = fs::read_dir(folder).unwrap_or_else(|e| panic!("{}: {e}", folder.display()));
    let mut found = Vec::new();
    for path in entries.map(|entry| entry.expect("a file of link").path()) {
        if path.is_dir() {
            found.extend(c_files(&path));
        } else if path.extension().is_some_and(|x| x == "c") {
            found.push(path);
        }
    }
    found.sort();
    found
}
