//! Calls to a device on a pseudo-terminal: Link's own C core on both sides (tests/device.c).
use std::io::{BufRead, BufReader, Write};
use std::path::{Path, PathBuf};
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant};

use tpp_link_host::{Device, Failure, Method, Table};

static DIGESTS: [u32; 5] = [0, 0x1111_1111, 0x2222_2222, 0x3333_3333, 0x4444_4444];
static TABLE: Table = Table { digests: &DIGESTS, schema: 7, channels: 3, max_message: 300 };
static OTHER: Table = Table { digests: &[0, 1, 2], schema: 8, channels: 3, max_message: 300 };
static ECHO: Method = Method { name: "test.Echo", id: 32, channel: 2, deadline_ms: 5000, max_request: 280 };
static SILENT: Method = Method { name: "test.Silent", id: 33, channel: 2, deadline_ms: 700, max_request: 280 };
static COUNT: Method = Method { name: "test.Count", id: 34, channel: 2, deadline_ms: 5000, max_request: 280 };
static REFUSE: Method = Method { name: "test.Refuse", id: 35, channel: 2, deadline_ms: 5000, max_request: 280 };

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
struct Board {
    child: Child,
    input: Option<ChildStdin>,
    plug: PathBuf,
}

impl Board {
    /// Starts a device and plugs it in: plug is a symbolic link to its terminal.
    fn start(plug: &Path) -> Board {
        let mut child = Command::new(program()).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().expect("the device");
        let mut line = String::new();
        BufReader::new(child.stdout.take().expect("its output")).read_line(&mut line).expect("its path");
        assert!(line.starts_with('/'), "the device did not start");
        std::os::unix::fs::symlink(line.trim(), plug).expect("a plug");
        let input = child.stdin.take();
        Board { child, input, plug: plug.to_owned() }
    }

    /// Tells the device something.
    fn tell(&mut self, word: &str) {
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
fn host(name: &str, table: &'static Table) -> (PathBuf, Device, Arc<Mutex<Vec<String>>>) {
    let plug = std::env::temp_dir().join(format!("tpp-link-host-{}-{name}", std::process::id()));
    let said = Arc::new(Mutex::new(Vec::new()));
    let ears = Arc::clone(&said);
    let device = Device::open(&plug, table, move |sentence: &str| ears.lock().expect("ears").push(sentence.to_owned())).expect("a thread");
    (plug, device, said)
}

#[tokio::test]
async fn bytes_go_there_and_come_back() {
    let (plug, device, said) = host("echo", &TABLE);
    let _board = Board::start(&plug);
    for length in [0_usize, 1, 240, 280] {
        let bytes: Vec<u8> = (0..length).map(|n| n as u8).collect();
        assert_eq!(device.call(&ECHO, bytes.clone(), None).await, Ok(bytes));
    }
    assert_eq!(device.call(&ECHO, vec![0; 281], None).await.expect_err("too long").code, Failure::INVALID_ARGUMENT);
    assert_eq!(device.call(&REFUSE, vec![1], None).await.expect_err("refused").code, 9, "the status of the device");
    let calls = (0..8_u8)
        .map(|n| {
            let device = device.clone();
            tokio::spawn(async move { device.call(&ECHO, vec![n], None).await })
        })
        .collect::<Vec<_>>();
    for (n, call) in calls.into_iter().enumerate() {
        assert_eq!(call.await.expect("a task"), Ok(vec![n as u8]), "eight at once");
    }
    device.close();
    assert_eq!(device.call(&ECHO, vec![1], None).await.expect_err("closed").code, Failure::UNAVAILABLE);
    assert_eq!(*said.lock().expect("said"), ["the device is there"]);
}

#[tokio::test]
async fn a_call_without_an_answer_is_sent_once() {
    let (plug, device, _) = host("once", &TABLE);
    let _board = Board::start(&plug);
    assert_eq!(device.call(&SILENT, vec![1], None).await.expect_err("silent").code, Failure::DEADLINE_EXCEEDED);
    let start = Instant::now();
    assert_eq!(device.call(&SILENT, vec![1], Some(Duration::from_millis(200))).await.expect_err("silent").code, Failure::DEADLINE_EXCEEDED);
    assert!(start.elapsed() < Duration::from_millis(600), "the caller's deadline is the shorter one");
    let given_up = tokio::time::timeout(Duration::from_millis(100), device.call(&SILENT, vec![1], None)).await;
    assert!(given_up.is_err(), "the caller went away");
    assert_eq!(device.call(&COUNT, vec![], None).await, Ok(vec![3]), "three calls, each seen once");
}

#[tokio::test]
async fn a_device_that_is_not_there() {
    let (plug, device, said) = host("absent", &TABLE);
    let start = Instant::now();
    assert_eq!(device.call(&ECHO, vec![1], None).await.expect_err("absent").code, Failure::UNAVAILABLE);
    assert!(start.elapsed() >= Duration::from_secs(3), "a call waits for a session");
    let board = Board::start(&plug);
    assert_eq!(device.call(&ECHO, vec![1], None).await, Ok(vec![1]), "plugged in");
    drop(board);
    assert_eq!(device.call(&ECHO, vec![1], None).await.expect_err("unplugged").code, Failure::UNAVAILABLE);
    let _other = Board::start(&plug);
    assert_eq!(device.call(&ECHO, vec![2], None).await, Ok(vec![2]), "another device under the same name");
    assert_eq!(*said.lock().expect("said"), ["the device is there", "the device is gone", "the device is there"]);
}

#[tokio::test]
async fn a_device_that_hangs_during_a_call() {
    let (plug, device, _) = host("hang", &TABLE);
    let mut board = Board::start(&plug);
    assert_eq!(device.call(&ECHO, vec![1], None).await, Ok(vec![1]));
    board.tell("mute");
    let code = device.call(&ECHO, vec![1], None).await.expect_err("mute").code;
    assert!([Failure::UNAVAILABLE, Failure::DEADLINE_EXCEEDED].contains(&code), "code {code}");
    board.tell("talk");
    let mut last = device.call(&ECHO, vec![2], None).await;
    for _ in 0..5 {
        if last.is_ok() {
            break;
        }
        last = device.call(&ECHO, vec![2], None).await;
    }
    assert_eq!(last, Ok(vec![2]), "back again");
}

#[tokio::test]
async fn a_device_of_another_proto_gets_a_clear_message() {
    let (plug, device, said) = host("other", &OTHER);
    let _board = Board::start(&plug);
    let failure = device.call(&ECHO, vec![1], None).await.expect_err("another proto");
    assert_eq!((failure.code, failure.message.contains("another proto")), (Failure::FAILED_PRECONDITION, true), "{failure}; said {said:?}");
}
