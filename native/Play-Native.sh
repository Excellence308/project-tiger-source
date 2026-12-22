#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Starts Project Tiger: Native, the Project Tiger launcher for d1native. Needs python3 and PyQt6 (the launcher says what is missing).
cd "$(dirname "$0")" || exit 1
exec python3 launcher/d1-native-launcher.py "$@"
