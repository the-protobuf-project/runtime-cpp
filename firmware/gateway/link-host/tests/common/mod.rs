// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! What the tests share: the device program (tests/device.c) on a pseudo-terminal, and the device of the host.
use std::io::{BufRead, BufReader, Write};
use std::path::{Path, PathBuf};
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::{Arc, Mutex, OnceLock};

use tpp_link_host::{Device, Kind, Method, Table};

static DIGESTS: [u32; 9] = [0, 0x1111_1111, 0x2222_2222, 0x3333_3333, 0x4444_4444, 0x5555_5555, 0x6666_6666, 0x7777_7777, 0x8888_8888];
/// The table of the device program.
pub static TABLE: Table = Table { digests: &DIGESTS, schema: 7, channels: 3, max_message: 300 };

/// A method of the device program.
pub const fn method(name: &'static str, kind: Kind, id: u32) -> Method {
    Method { name, kind, id, channel: 2, deadline_ms: 5000, max_request: 280 }
}

/// The device program, compiled once against the C core that the build script of the crate made.
fn program() -> &'static Path {
    static PROGRAM: OnceLock<PathBuf> = OnceLock::new();
    PROGRAM.get_or_init(|| {
        let here = Path::new(env!("CARGO_MANIFEST_DIR"));
        let out = Path::new(env!("CARGO_TARGET_TMPDIR")).join("device");
        let root = here.join("../../..");
        let mut cc = Command::new("cc");
        cc.args(["-std=c11", "-Wall", "-Wextra", "-Werror", "-o"]).arg(&out).arg(here.join("tests/device.c"));
        cc.arg(format!("-I{}", root.display())).arg(format!("-I{}", root.join("link/include").display()));
        cc.args(["-L", env!("OUT_DIR"), "-ltpp_link_host_c"]);
        let done = cc.output().expect("a C compiler named cc");
        assert!(done.status.success(), "tests/device.c does not compile: {}", String::from_utf8_lossy(&done.stderr));
        out
    })
}

/// A device that runs, plugged in at a path of its own.
pub struct Board {
    child: Child,
    input: Option<ChildStdin>,
    plug: PathBuf,
}

impl Board {
    /// Starts a device and plugs it in: plug is a symbolic link to its terminal.
    pub fn start(plug: &Path) -> Board {
        let mut child = Command::new(program()).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().expect("the device");
        let mut line = String::new();
        BufReader::new(child.stdout.take().expect("its output")).read_line(&mut line).expect("its path");
        assert!(line.starts_with('/'), "the device did not start");
        std::os::unix::fs::symlink(line.trim(), plug).expect("a plug");
        let input = child.stdin.take();
        Board { child, input, plug: plug.to_owned() }
    }

    /// Tells the device something.
    #[allow(dead_code)] // not every test program tells it something
    pub fn tell(&mut self, word: &str) {
        writeln!(self.input.as_mut().expect("its input"), "{word}").expect("to tell");
    }
}

impl Drop for Board {
    fn drop(&mut self) {
        drop(std::fs::remove_file(&self.plug));
        drop(self.input.take());
        drop(self.child.wait());
    }
}

/// The path of a plug, and the device of the host with the sentences that it says.
pub fn host(name: &str, table: &'static Table) -> (PathBuf, Device, Arc<Mutex<Vec<String>>>) {
    let plug = std::env::temp_dir().join(format!("tpp-link-host-{}-{name}", std::process::id()));
    let said = Arc::new(Mutex::new(Vec::new()));
    let ears = Arc::clone(&said);
    let device = Device::open(&plug, table, move |sentence: &str| ears.lock().expect("ears").push(sentence.to_owned())).expect("a thread");
    (plug, device, said)
}
