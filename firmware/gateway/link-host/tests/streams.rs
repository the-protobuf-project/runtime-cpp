// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

//! Streams to a device on a pseudo-terminal: Link's own C core on both sides (tests/device.c).
use std::time::Duration;

use tokio::sync::mpsc;
use tpp_link_host::{Answers, Device, Failure, Kind, Method, Push};

mod common;
use common::{Board, TABLE, host, method};

static ECHO: Method = method("test.Echo", Kind::Unary, 32);
static NUMBERS: Method = method("test.Numbers", Kind::ReplyStream, 36);
static ADD: Method = method("test.Add", Kind::RequestStream, 37);
static BACK: Method = method("test.Back", Kind::BothStreams, 38);
static SEEN: Method = method("test.Seen", Kind::Unary, 39);

/// How many items the device sent in streams of answers, and how many calls it saw cancelled.
async fn seen(device: &Device) -> (u8, u8) {
    let bytes = device.call(&SEEN, vec![], None).await.expect("what it saw");
    (bytes[0], bytes[1])
}

/// Every answer until the end.
async fn all(mut answers: Answers) -> Result<Vec<Vec<u8>>, Failure> {
    let mut items = Vec::new();
    while let Some(item) = answers.next().await {
        items.push(item?);
    }
    assert!(answers.next().await.is_none(), "after the end there is nothing");
    Ok(items)
}

#[tokio::test]
async fn a_stream_of_answers_comes_whole_and_in_order() {
    let (plug, device, _) = host("answers", &TABLE);
    let _board = Board::start(&plug);
    for last in [1, 3, 200] {
        let items = all(device.answers(&NUMBERS, vec![last], None).expect("started")).await.expect("all of them");
        assert_eq!(items, (1..=last).map(|n| vec![n]).collect::<Vec<_>>());
    }
    let late = all(device.answers(&NUMBERS, vec![0], Some(Duration::from_millis(300))).expect("started")).await;
    assert_eq!(late.expect_err("a stream without end").code, Failure::DEADLINE_EXCEEDED);
}

#[tokio::test]
async fn a_slow_caller_slows_the_device_and_others_go_on() {
    let (plug, device, _) = host("slow", &TABLE);
    let _board = Board::start(&plug);
    let mut slow = device.answers(&NUMBERS, vec![0], None).expect("started");
    assert_eq!(slow.next().await, Some(Ok(vec![1])));
    tokio::time::sleep(Duration::from_millis(300)).await;
    assert_eq!(device.call(&ECHO, vec![7], None).await, Ok(vec![7]), "a call beside the stream");
    let (sent, _) = seen(&device).await;
    assert!(sent <= 8, "{sent} items are on their way to a caller who took one");
    for n in 2..=20 {
        assert_eq!(slow.next().await, Some(Ok(vec![n])), "nothing is lost");
    }
    drop(slow);
    tokio::time::sleep(Duration::from_millis(100)).await;
    let (sent, cancelled) = seen(&device).await;
    assert_eq!(cancelled, 1, "the device was told");
    tokio::time::sleep(Duration::from_millis(100)).await;
    assert_eq!(seen(&device).await, (sent, 1), "and has stopped");
}

#[tokio::test]
async fn a_stream_of_requests_has_one_answer() {
    let (plug, device, _) = host("requests", &TABLE);
    let _board = Board::start(&plug);
    let (push, items) = mpsc::channel(1);
    let answers = device.requests(&ADD, items, None).expect("started");
    for _ in 0..100 {
        push.send(Push::Item(vec![2])).await.expect("taken");
    }
    push.send(Push::End).await.expect("taken");
    assert_eq!(answers.last().await, Ok(vec![200, 100]), "each item arrived once");
    let (push, items) = mpsc::channel(1);
    let answers = device.requests(&ADD, items, None).expect("started");
    push.send(Push::End).await.expect("taken");
    assert_eq!(answers.last().await, Ok(vec![0, 0]), "no item at all");
}

#[tokio::test]
async fn streams_in_both_directions_answer_at_once() {
    let (plug, device, _) = host("both", &TABLE);
    let _board = Board::start(&plug);
    let (push, items) = mpsc::channel(1);
    let mut answers = device.requests(&BACK, items, None).expect("started");
    for n in 0..30 {
        push.send(Push::Item(vec![n; 200])).await.expect("taken");
        assert_eq!(answers.next().await, Some(Ok(vec![n; 200])), "before the next request");
    }
    push.send(Push::End).await.expect("taken");
    assert_eq!(answers.next().await, None);
}

#[tokio::test]
async fn requests_that_stop_or_are_wrong_cancel_the_call() {
    let (plug, device, _) = host("stop", &TABLE);
    let _board = Board::start(&plug);
    let wrong = Failure { code: Failure::INVALID_ARGUMENT, message: "wrong".to_owned() };
    let pushes = [None, Some(Push::Fail(wrong)), Some(Push::Item(vec![0; 281]))];
    let codes = [Failure::CANCELLED, Failure::INVALID_ARGUMENT, Failure::INVALID_ARGUMENT];
    for (n, (last, code)) in pushes.into_iter().zip(codes).enumerate() {
        let (push, items) = mpsc::channel(1);
        let answers = device.requests(&ADD, items, None).expect("started");
        push.send(Push::Item(vec![1])).await.expect("taken");
        tokio::time::sleep(Duration::from_millis(100)).await;
        if let Some(last) = last {
            push.send(last).await.expect("taken");
        }
        drop(push);
        assert_eq!(answers.last().await.expect_err("no end").code, code);
        tokio::time::sleep(Duration::from_millis(100)).await;
        assert_eq!(seen(&device).await.1 as usize, n + 1, "the device was told");
    }
}

#[tokio::test]
async fn an_unplugged_device_ends_its_streams() {
    let (plug, device, _) = host("cut", &TABLE);
    let board = Board::start(&plug);
    let mut answers = device.answers(&NUMBERS, vec![0], None).expect("started");
    assert_eq!(answers.next().await, Some(Ok(vec![1])));
    drop(board);
    let failure = all(answers).await.expect_err("unplugged");
    assert_eq!(failure.code, Failure::UNAVAILABLE);
    let answers = device.answers(&NUMBERS, vec![0], None).expect("started");
    device.close();
    assert_eq!(all(answers).await.expect_err("closed").code, Failure::UNAVAILABLE);
}
