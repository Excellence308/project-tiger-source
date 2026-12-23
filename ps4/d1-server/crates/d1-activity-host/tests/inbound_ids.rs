// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Inbound direction conformance, without a codec, socket or game.
use d1_activity_host::protocol::{check_receivable, AH_MESSAGE_COUNT, CLIENT_TO_AH};

#[test]
fn inbound_message_ids_match_the_declared_receive_set_without_narrowing() {
    for id in 0..AH_MESSAGE_COUNT {
        assert_eq!(check_receivable(id as u32).is_ok(), CLIENT_TO_AH.contains(&(id as u8)), "id {id}");
    }
    for id in [AH_MESSAGE_COUNT as u32, u32::from(u8::MAX) + 1, u32::MAX] {
        assert!(check_receivable(id).is_err(), "out-of-range id {id}");
    }
}
