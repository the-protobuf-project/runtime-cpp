// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! Calls to a device on a pseudo-terminal: Link's own C core on both sides (tests/device.c).
use std::time::{Duration, Instant};

use tpp_link_host::{Failure, Kind, Method, Table};

mod common;
use common::{Board, TABLE, host, method};

static OTHER: Table = Table { digests: &[0, 1, 2], schema: 8, channels: 3, max_message: 300 };
static ECHO: Method = method("test.Echo", Kind::Unary, 32);
static SILENT: Method = Method { deadline_ms: 700, ..method("test.Silent", Kind::Unary, 33) };
static COUNT: Method = method("test.Count", Kind::Unary, 34);
static REFUSE: Method = method("test.Refuse", Kind::Unary, 35);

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
