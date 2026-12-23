// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Conformance of the generated sign-in message; never opens a connection.
use prost::Message;
use shadnet_proto::LoginRequest;

#[test]
fn login_messages_preserve_display_fields_and_legacy_empty_shape() {
    // Field numbers come from the vendored LoginRequest schema. Only synthetic display data.
    let named: &[u8] = b"\x0a\x07Fixture\x2a\x07Example\x30\x01";
    for (expected, req) in [(&[][..], LoginRequest::default()), (named, LoginRequest {
        npid: "Fixture".into(),
        title_name: "Example".into(),
        appear_offline: true,
        ..Default::default()
    })] {
        let encoded = req.encode_to_vec();
        assert_eq!(encoded.as_slice(), expected);
        let decoded = LoginRequest::decode(expected).unwrap();
        assert_eq!(decoded, req);
        assert_eq!(decoded.encode_to_vec(), encoded);
    }
}
