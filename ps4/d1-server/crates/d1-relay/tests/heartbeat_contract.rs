// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Offline wire-shape conformance for the documented empty/full heartbeat forms.
use d1_relay::frame::{Frame, FrameError};

#[test]
fn heartbeat_accepts_empty_or_complete_counter_in_both_directions() {
    let n = 0x0102_0304_0506_0708;
    for (frame, empty) in [(Frame::Ping(n), Frame::Ping(0)), (Frame::Pong(n), Frame::Pong(0))] {
        let bytes = frame.encode();
        assert_eq!(bytes.len(), 13);
        assert_eq!(Frame::decode(&bytes[..5]), Ok(empty));
        for count in 6..13 {
            assert!(matches!(Frame::decode(&bytes[..count]), Err(FrameError::BadLength(_))));
        }
        assert_eq!(Frame::decode(&bytes), Ok(frame));
    }
}
