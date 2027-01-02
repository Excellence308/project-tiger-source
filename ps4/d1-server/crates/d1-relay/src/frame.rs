// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//! Binary frames, one per WebSocket binary message: `u8 type | u32 id (BE) | payload`.

use std::fmt;

pub const T_OPEN_TCP: u8 = 0x01;
pub const T_DATA: u8 = 0x02;
pub const T_CLOSE: u8 = 0x03;
pub const T_OPEN_RESULT: u8 = 0x04;
/// Opens an items stream: no payload; the server alone decides where it connects. Only valid when
/// the server's Ack advertised `items`.
pub const T_OPEN_ITEMS: u8 = 0x05;
pub const T_UDP: u8 = 0x10;
/// Game-to-game UDP between two players of the shared set: `u8 peer | u16 sport | u16 port | data`
/// (ports big-endian). Client to server `peer` is the destination, server to client the sender.
pub const T_PEER: u8 = 0x11;
pub const T_PING: u8 = 0x20;
pub const T_PONG: u8 = 0x21;
/// How many kept frames ([`kept`]) of the other side came so far. Only on a session that can move to another line (`crate::ws::Again`).
pub const T_ACK: u8 = 0x22;
/// Server to client only, and only to a client whose Hello asked (`status`): the player's Discord
/// status as JSON (`d1_status::Status`), id 0.
pub const T_STATUS: u8 = 0x30;
/// Server to client only, and only to a client whose Hello named its key (`direct`): who of the shared set can be reached directly,
/// as JSON (`Ways`), id 0. Sent whenever it changes.
pub const T_WAYS: u8 = 0x31;
/// Server to client, only to one whose Hello offered it (`take_over`): the set's players as JSON (`crate::takeover::Company`), id 0, whenever it
/// changes. Client to server: this PC's new score (`{"score":N}`).
pub const T_COMPANY: u8 = 0x32;
/// Server to the same clients: the player's own Guardian in pieces; id 1 marks the last one.
pub const T_GUARDIAN: u8 = 0x33;
/// Server to those whose offer takes it (`Offer::run`): what the record of the player's mission grew by; id 1: a record begins with it, or there
/// is none when it is empty (docs/the-mission-goes-on.md).
pub const T_RUN: u8 = 0x34;
/// Largest COMPANY payload: twelve players.
pub const MAX_COMPANY: usize = 32768;
/// Largest STATUS or WAYS payload.
pub const MAX_STATUS: usize = 2048;

/// Whether an encoded frame is sent again on the next line when it got lost with the last one. The rest is worth nothing later.
pub fn kept(b: &[u8]) -> bool {
    !matches!(b.first(), None | Some(&(T_UDP | T_PEER | T_PING | T_PONG | T_ACK)))
}

/// Largest DATA payload in one frame.
pub const MAX_DATA: usize = 65536;
/// Largest PEER payload.
pub const MAX_PEER_DATA: usize = 2048;

/// OPEN_RESULT status codes.
pub const ST_OK: u8 = 0;
pub const ST_FAILED: u8 = 1;
pub const ST_NOT_ALLOWED: u8 = 2;
pub const ST_TOO_MANY: u8 = 3;

/// Player numbers and their public keys (`crate::direct`).
pub type Ways = Vec<(u8, String)>;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Frame {
    OpenTcp { id: u32, role: u8, port: u16 },
    OpenResult { id: u32, status: u8 },
    OpenItems { id: u32 },
    Data { id: u32, data: Vec<u8> },
    Close { id: u32 },
    Udp { id: u32, role: u8, port: u16, data: Vec<u8> },
    Peer { peer: u8, sport: u16, port: u16, data: Vec<u8> },
    Ping(u64),
    Pong(u64),
    Ack(u64),
    Status(Vec<u8>),
    Ways(Vec<u8>),
    Company(Vec<u8>),
    Guardian { last: bool, data: Vec<u8> },
    Run { first: bool, data: Vec<u8> },
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum FrameError {
    Short,
    UnknownType(u8),
    BadLength(&'static str),
}

impl fmt::Display for FrameError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            FrameError::Short => write!(f, "frame too short"),
            FrameError::UnknownType(t) => write!(f, "unknown frame type 0x{t:02x}"),
            FrameError::BadLength(w) => write!(f, "bad length: {w}"),
        }
    }
}

impl std::error::Error for FrameError {}

fn head(t: u8, id: u32, cap: usize) -> Vec<u8> {
    let mut v = Vec::with_capacity(5 + cap);
    v.push(t);
    v.extend_from_slice(&id.to_be_bytes());
    v
}

impl Frame {
    pub fn encode(&self) -> Vec<u8> {
        match self {
            Frame::OpenTcp { id, role, port } => {
                let mut v = head(T_OPEN_TCP, *id, 3);
                v.push(*role);
                v.extend_from_slice(&port.to_be_bytes());
                v
            }
            Frame::OpenResult { id, status } => {
                let mut v = head(T_OPEN_RESULT, *id, 1);
                v.push(*status);
                v
            }
            Frame::OpenItems { id } => head(T_OPEN_ITEMS, *id, 0),
            Frame::Data { id, data } => {
                let mut v = head(T_DATA, *id, data.len());
                v.extend_from_slice(data);
                v
            }
            Frame::Close { id } => head(T_CLOSE, *id, 0),
            Frame::Udp { id, role, port, data } => {
                let mut v = head(T_UDP, *id, 3 + data.len());
                v.push(*role);
                v.extend_from_slice(&port.to_be_bytes());
                v.extend_from_slice(data);
                v
            }
            Frame::Peer { peer, sport, port, data } => {
                let mut v = head(T_PEER, 0, 5 + data.len());
                v.push(*peer);
                v.extend_from_slice(&sport.to_be_bytes());
                v.extend_from_slice(&port.to_be_bytes());
                v.extend_from_slice(data);
                v
            }
            Frame::Ping(n) | Frame::Pong(n) | Frame::Ack(n) => {
                let t = match self {
                    Frame::Ping(_) => T_PING,
                    Frame::Pong(_) => T_PONG,
                    _ => T_ACK,
                };
                let mut v = head(t, 0, 8);
                v.extend_from_slice(&n.to_be_bytes());
                v
            }
            Frame::Company(json) => {
                let mut v = head(T_COMPANY, 0, json.len());
                v.extend_from_slice(json);
                v
            }
            Frame::Run { first, data } => {
                let mut v = head(T_RUN, u32::from(*first), data.len());
                v.extend_from_slice(data);
                v
            }
            Frame::Guardian { last, data } => {
                let mut v = head(T_GUARDIAN, u32::from(*last), data.len());
                v.extend_from_slice(data);
                v
            }
            Frame::Status(json) | Frame::Ways(json) => {
                let t = if matches!(self, Frame::Ways(_)) { T_WAYS } else { T_STATUS };
                let mut v = head(t, 0, json.len());
                v.extend_from_slice(json);
                v
            }
        }
    }

    pub fn decode(b: &[u8]) -> Result<Frame, FrameError> {
        if b.len() < 5 {
            return Err(FrameError::Short);
        }
        let t = b[0];
        let id = u32::from_be_bytes([b[1], b[2], b[3], b[4]]);
        let p = &b[5..];
        match t {
            T_OPEN_TCP => {
                if p.len() != 3 {
                    return Err(FrameError::BadLength("OPEN_TCP"));
                }
                Ok(Frame::OpenTcp { id, role: p[0], port: u16::from_be_bytes([p[1], p[2]]) })
            }
            T_OPEN_RESULT => {
                if p.len() != 1 {
                    return Err(FrameError::BadLength("OPEN_RESULT"));
                }
                Ok(Frame::OpenResult { id, status: p[0] })
            }
            T_OPEN_ITEMS => {
                if !p.is_empty() {
                    return Err(FrameError::BadLength("OPEN_ITEMS"));
                }
                Ok(Frame::OpenItems { id })
            }
            T_DATA => {
                if p.len() > MAX_DATA {
                    return Err(FrameError::BadLength("DATA over 65536"));
                }
                Ok(Frame::Data { id, data: p.to_vec() })
            }
            T_CLOSE => {
                if !p.is_empty() {
                    return Err(FrameError::BadLength("CLOSE"));
                }
                Ok(Frame::Close { id })
            }
            T_UDP => {
                if p.len() < 3 {
                    return Err(FrameError::BadLength("UDP"));
                }
                Ok(Frame::Udp {
                    id,
                    role: p[0],
                    port: u16::from_be_bytes([p[1], p[2]]),
                    data: p[3..].to_vec(),
                })
            }
            T_PEER => {
                if p.len() < 5 || p.len() - 5 > MAX_PEER_DATA {
                    return Err(FrameError::BadLength("PEER"));
                }
                Ok(Frame::Peer {
                    peer: p[0],
                    sport: u16::from_be_bytes([p[1], p[2]]),
                    port: u16::from_be_bytes([p[3], p[4]]),
                    data: p[5..].to_vec(),
                })
            }
            T_PING | T_PONG | T_ACK => {
                // 8 bytes, or none (read as 0)
                if p.len() != 8 && !p.is_empty() {
                    return Err(FrameError::BadLength("PING, PONG or ACK"));
                }
                let n = if p.is_empty() { 0 } else { u64::from_be_bytes(p.try_into().unwrap()) };
                Ok(match t {
                    T_PING => Frame::Ping(n),
                    T_PONG => Frame::Pong(n),
                    _ => Frame::Ack(n),
                })
            }
            T_STATUS | T_WAYS => {
                if p.len() > MAX_STATUS {
                    return Err(FrameError::BadLength("STATUS or WAYS"));
                }
                Ok(if t == T_WAYS { Frame::Ways(p.to_vec()) } else { Frame::Status(p.to_vec()) })
            }
            T_COMPANY if p.len() <= MAX_COMPANY => Ok(Frame::Company(p.to_vec())),
            T_GUARDIAN if p.len() <= MAX_DATA => Ok(Frame::Guardian { last: id == 1, data: p.to_vec() }),
            T_RUN if p.len() <= MAX_DATA => Ok(Frame::Run { first: id == 1, data: p.to_vec() }),
            T_COMPANY | T_GUARDIAN | T_RUN => Err(FrameError::BadLength("COMPANY, GUARDIAN or RUN")),
            other => Err(FrameError::UnknownType(other)),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rt(f: Frame) {
        assert_eq!(Frame::decode(&f.encode()).unwrap(), f);
    }

    #[test]
    fn round_trips() {
        rt(Frame::Run { first: true, data: Vec::new() });
        rt(Frame::OpenTcp { id: 1, role: 1, port: 31313 });
        rt(Frame::OpenResult { id: 0xdead_beef, status: ST_NOT_ALLOWED });
        rt(Frame::Data { id: 7, data: vec![1, 2, 3] });
        rt(Frame::Data { id: 7, data: vec![9; MAX_DATA] });
        rt(Frame::Close { id: 9 });
        rt(Frame::OpenItems { id: 11 });
        rt(Frame::Udp { id: 3, role: 0, port: 3075, data: vec![0xaa; 100] });
        rt(Frame::Udp { id: 3, role: 0, port: 3075, data: vec![] });
        rt(Frame::Peer { peer: 3, sport: 2001, port: 3074, data: vec![7; MAX_PEER_DATA] });
        rt(Frame::Peer { peer: 3, sport: 2001, port: 3074, data: vec![] });
        rt(Frame::Ping(u64::MAX));
        rt(Frame::Pong(5));
        rt(Frame::Ack(6));
        rt(Frame::Status(b"{}".to_vec()));
    }

    #[test]
    fn layout_is_type_id_payload() {
        let b = Frame::OpenTcp { id: 0x0102_0304, role: 1, port: 0x7a51 }.encode();
        assert_eq!(b, [0x01, 1, 2, 3, 4, 1, 0x7a, 0x51]);
        let b = Frame::Ping(1).encode();
        assert_eq!(b, [0x20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1]);
    }

    #[test]
    fn open_items_carries_no_address_or_port() {
        assert_eq!(Frame::OpenItems { id: 0x0102_0304 }.encode(), [0x05, 1, 2, 3, 4]);
        // any payload (a client trying to name a target) is a bad frame
        assert!(Frame::decode(&[T_OPEN_ITEMS, 0, 0, 0, 1, 127, 0, 0, 1, 0, 80]).is_err());
        assert!(Frame::decode(&[T_OPEN_ITEMS, 0, 0, 0, 1, 0]).is_err());
    }

    #[test]
    fn rejects_bad_frames() {
        assert_eq!(Frame::decode(&[1, 0, 0]), Err(FrameError::Short));
        assert_eq!(Frame::decode(&[0x77, 0, 0, 0, 1]), Err(FrameError::UnknownType(0x77)));
        assert!(Frame::decode(&[T_CLOSE, 0, 0, 0, 1, 9]).is_err());
        assert!(Frame::decode(&[T_PING, 0, 0, 0, 0, 1, 2]).is_err());
        assert_eq!(Frame::decode(&[T_PING, 0, 0, 0, 0]), Ok(Frame::Ping(0)));
        assert!(Frame::decode(&[T_OPEN_TCP, 0, 0, 0, 1, 0]).is_err());
        assert!(Frame::decode(&[T_UDP, 0, 0, 0, 1, 0, 0]).is_err());
        assert_eq!(
            Frame::Peer { peer: 2, sport: 0x07d1, port: 0x0bf2, data: vec![9] }.encode(),
            [0x11, 0, 0, 0, 0, 2, 0x07, 0xd1, 0x0b, 0xf2, 9]
        );
        assert!(Frame::decode(&[T_PEER, 0, 0, 0, 0, 1, 7, 0xd1, 7]).is_err());
        let mut big_peer = vec![T_PEER, 0, 0, 0, 0, 1, 7, 0xd1, 7, 0xd1];
        big_peer.extend(vec![0u8; MAX_PEER_DATA + 1]);
        assert!(Frame::decode(&big_peer).is_err());
        let mut big = vec![T_DATA, 0, 0, 0, 1];
        big.extend(vec![0u8; MAX_DATA + 1]);
        assert!(Frame::decode(&big).is_err());
        let mut big_status = vec![T_STATUS, 0, 0, 0, 0];
        big_status.extend(vec![0u8; MAX_STATUS + 1]);
        assert!(Frame::decode(&big_status).is_err());
    }
}
