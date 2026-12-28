// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! Whose Guardian name is whose on a shared server: the relay knows the tester behind a key and writes it, the responder
//! reads it, so a player who takes another name keeps their Guardian.
//!
//! `<store root>/.names/<store folder name>/<player name>` holds the owner: the tester id, with `-2` for a second PC.

use std::io;
use std::path::{Path, PathBuf};

fn folder(store: &Path) -> PathBuf {
    store.parent().unwrap_or(store).join(".names").join(store.file_name().unwrap_or_default())
}

/// The owner of `player` in the store folder `store`, if the relay named one.
pub fn owner(store: &Path, player: &str) -> Option<String> {
    let text = std::fs::read_to_string(folder(store).join(player)).ok()?;
    Some(text.trim().to_string()).filter(|o| !o.is_empty())
}

/// Every player name with an owner.
pub fn all(store: &Path) -> Vec<String> {
    let dir = std::fs::read_dir(folder(store)).into_iter().flatten().flatten();
    dir.filter_map(|e| e.file_name().into_string().ok()).filter(|n| !n.starts_with('.')).collect()
}

/// `player` belongs to `who` from now on.
pub fn write(store: &Path, player: &str, who: &str) -> io::Result<()> {
    if owner(store, player).as_deref() == Some(who) {
        return Ok(());
    }
    crate::reset::write_line(&folder(store).join(player), who)
}
