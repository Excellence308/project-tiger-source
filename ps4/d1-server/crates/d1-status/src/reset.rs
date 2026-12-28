// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//! "Reset my Guardian" on a hosted server: the files the relay writes and the responder reads.
//!
//! The relay (which owns the store root but cannot enter a store folder) asks for a reset by writing the time of the
//! request to `<store root>/.reset/<store folder name>/<player name>`. Every responder compares it with the time it last
//! applied before it serves or saves that player's record.

use std::io;
use std::path::{Path, PathBuf};

/// The request file for `player` of the store folder `store`.
pub fn marker(store: &Path, player: &str) -> PathBuf {
    let root = store.parent().unwrap_or(store);
    root.join(".reset").join(store.file_name().unwrap_or_default()).join(player)
}

/// The time (unix seconds) a marker file holds; 0 when there is none.
pub fn stamp(file: &Path) -> io::Result<u64> {
    match std::fs::read_to_string(file) {
        Ok(t) => t.trim().parse().map_err(|_| io::Error::new(io::ErrorKind::InvalidData, "not a reset time")),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(0),
        Err(e) => Err(e),
    }
}

/// Write `at` to `file` ([`write_line`]).
pub fn write(file: &Path, at: u64) -> io::Result<()> {
    write_line(file, &at.to_string())
}

/// Write one line to `file`, whole or not at all, readable by the server sets' account.
pub(crate) fn write_line(file: &Path, line: &str) -> io::Result<()> {
    let dir = file.parent().ok_or_else(|| io::Error::new(io::ErrorKind::InvalidInput, "no folder"))?;
    let made: Vec<&Path> = dir.ancestors().take_while(|d| !d.exists()).collect();
    std::fs::create_dir_all(dir)?;
    let tmp = dir.join(format!(".{}.tmp", file.file_name().unwrap_or_default().to_string_lossy()));
    let mut f = std::fs::File::create(&tmp)?;
    io::Write::write_all(&mut f, format!("{line}\n").as_bytes())?;
    f.sync_all()?;
    drop(f);
    // Not the writer's umask: the sets run as another account.
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        for d in made {
            std::fs::set_permissions(d, std::fs::Permissions::from_mode(0o755))?;
        }
        std::fs::set_permissions(&tmp, std::fs::Permissions::from_mode(0o644))?;
    }
    #[cfg(not(unix))]
    let _ = made;
    std::fs::rename(&tmp, file)
}
