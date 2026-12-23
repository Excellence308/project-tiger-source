# Launcher capability inventory

The native client is selectable on Windows and on Linux with its source present, not on macOS. Source parity is not a runtime or service check. macOS packages the Linux Python GUI and bridge, but calls a separate shell backend. Matching buttons do not prove identical behavior behind them.

| Surface | Windows | Linux | macOS |
|---|---|---|---|
| Home | Play, Settings, Setup, report send/save actions, activities, known issues | Same actions | Same shared GUI |
| Modes and sessions | Our servers, This PC, Test, Test This PC; Test Orbit, Mission 1 with optional activity, Tower; shared Test session in hosted Test only | Same | Same |
| Social, tools, window | Friends refresh/request/accept/decline/remove; Test teleport and items; open Discord/logs/data; update retry and close | Same bridge actions | Same buttons; This PC item manager cannot start because the Mac backend lacks items-env |
| Settings present on both persistence surfaces | Resolution, window mode, FPS target/guard/floor, 60 Hz, FPS overlay, PC layout, keyboard labels, look/ADS sensitivity, invert Y, language, start items, Tower NPCs, teleport | Same concepts and persisted dimension/60 Hz keys; native client option when its source is installed | Same form except no native client option; the Tower NPC switch is shown and saved but the Mac backend does not read it |
| Other persisted keys | Auto reports; derived video, mouse layers and pad-keyboard keys | Paths, network, own-checkout and update controls; clears old Guardian creation setting | Same form; the network is saved as D1_MAC_NET |
| Command interface | --orbit, --mission1, --tower, --activity, --test, --report, --dry-run and snapshot/terms/size/scale switches | Shell prepare, net-up/down, config, run, hosted, status, perfcheck; also items-env, store-dir and running | Same core shell commands; tune instead of items-env |
| Packaging | Windows executable/UI | Python GUI and distro package discovery | Python GUI, text menu fallback and Rosetta on Apple Silicon; Intel marked experimental |

Sources: tools/launcher/src/ui_bridge.cpp, destiny_main.cpp and session.cpp (Windows actions, switches and settingsToKnobs); linux/d1_ui_bridge.py and linux/d1-launcher.py (shared contracts, handlers and settings); linux/d1-linux.sh and macos/d1-mac.sh (shell dispatch); macos/make-macos-release.sh and Play-macOS.command (shared host and fallback).

Run: python -I tests/test_launcher_parity.py. Expected differences are scoped to each surface (a path saved by the Unix form need not be absent from Windows Setup). The test checks literal action, choice, setting and command declarations, not every manually wired dialog, CLI spelling, updater behavior, platform gate, report transport or runtime capability.
Literal choices for window mode, resolution, FPS and guards are compared to Windows declarations. Match-monitor FPS (`D1_FPS=monitor`) is offered on all three; on Linux and macOS the launcher passes the monitor's rate to the script (`D1_LAUNCHER_MONITOR_HZ`). The GUI network selector is checked against each shell reader and its accepted values.
