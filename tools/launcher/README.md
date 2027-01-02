<!-- SPDX-FileCopyrightText: Copyright 2026 xpbeats00-sudo (Platinum Banner) -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Destiny.exe: the one-click launcher

A small Windows program that starts Project Tiger the way the lab does, without a console window: the
servers, the emulator and the game, one double-click. It stops everything it started when the game window
closes. It is a front end for this repository's own scripts. It does not replace them, and it does not
change what they check (the contained boot still refuses to start unless the lab network is in place).

It is adapted from the launcher of **Platinum Banner** by
[xpbeats00-sudo](https://github.com/xpbeats00-sudo) (the window, the job object, the game-window watch, the
error dialogs, the key-binding editor and the PowerShell session logic are theirs). See [CREDITS.md](../../CREDITS.md)
and [THIRD_PARTY.md](../../THIRD_PARTY.md). The parts that came from Project Tiger stay GPL-2.0-or-later, and so
does this folder.

## What you need

- The lab set up as in [tools/ps4_setup/README.md](../ps4_setup/README.md): your own 56578 copy, the project's
  shadPS4 fork, `D1_ROOT` (or `%APPDATA%\ProjectTiger\paths.json`), and the contained lab network
  (`tools/ps4_setup/d1-lab-net.cmd`, run once by you; see [docs/full-game-test.md](../../docs/full-game-test.md)).
  Destiny.exe changes none of that: no firewall rule, no hosts entry. Destiny.exe never elevates itself; in a tester release the Setup window can start tools\ps4_setup\d1-lab-net.cmd as administrator through Windows' own UAC prompt, only when the tester presses "Set up network (administrator)".
- PowerShell 7 (`pwsh.exe`): the lab scripts start `pwsh` themselves. A tester release carries the official portable
  build in `bin\pwsh\` beside Destiny.exe; `findPwsh()` (`src/win_util.h`) uses `bin\pwsh\pwsh.exe` first and, when it
  does, puts `bin\pwsh` first on Destiny.exe's own `PATH` once at start, so every process it starts finds `pwsh` by
  name. Nothing is written to your user or system environment. Outside a release (no such file) it looks on `PATH`,
  then under `%ProgramFiles%\PowerShell\7`, as before. The pure part is `include/d1l/pwsh_path.h`.
- To build it: the Visual Studio (or Build Tools) C++ workload. Nothing else is installed.

## First run on the hosted servers (the tester release's default)

In tester mode the game plays on the project's hosted servers (the VPS) unless `launcher.env` says `D1_SERVERS=local`
(`d1l::serversFor`, `include/d1l/hosted.h`; a developer checkout is local unless `D1_SERVERS=hosted`). A new tester needs
no network setup, no game-data preparation and no PowerShell install (`bin\pwsh` comes with the release):

1. Unzip, run `Destiny.exe`. **Setup** opens by itself only when something is missing. It shows two steps, **Find your game**
   and **Check everything**. With the game found it does not open, and the home screen opens on **Play**.
2. Nobody needs a key. At the first Play this PC gets a secret of its own from `POST https://d1reimagined.com/api/tester/new`
   (`d1_hosted::ownKey`), saved before it is used in `%LOCALAPPDATA%\ProjectTiger\tester-key.txt` (one line, UTF-8, readable by this
   Windows user only, replaced atomically). It says who plays, not what they may do. It is never logged, shown, put in a report (it is
   in the report redaction), on a command line or in the environment. When the servers do not know it, the launcher asks **Who is
   playing?**: **Sign in**, or **Start new** (the old file becomes `tester-key-before.txt`; one that is there already gets a name of its own).
   **Project Tiger account** (Settings > Servers) is a name and a password, never needed to play, for a Guardian on another PC and the
   website's players' pages. The window is the launcher's own (ImGui; `d1l_account::Mode::SignIn`), also over the web UI, so the password never
   crosses the bridge. `https://d1reimagined.com/api/account` (`d1_hosted::login`, this PC's secret as Bearer):
   `GET` says who is signed in; `POST /create` makes the account of this PC's Guardian and answers with the recovery code, shown once;
   `POST /sign-in` gives this PC a secret of its own for the account's Guardian, and with `"kept":true` the secret it had goes to
   `tester-key-before.txt`; `POST /sign-out` switches this PC's secret off, and the one before comes back. Changing the password, the
   recovery code, signing out on all PCs and deleting the account are on `https://d1reimagined.com/account`. The full contract is in
   `website/worker/player-accounts.mjs`.
3. The checks are the list `d1-tester-setup.ps1 -Json` returns (first line `{"servers":"hosted"}`; without it the mode is the
   launcher's own rule). Nothing else is listed or offered: **Prepare data** and **Set up network** appear only when the list has
   a `manifest`/`eboot_elf` or `network` check (an older emulator), and an id the launcher does not know is shown as a plain row
   (`relay` is "Server connection program"). Counts such as "9 of 9 checks" are the number of checks returned.
4. **Play** first runs the checks that need no address (PowerShell, leftovers of an earlier start, the game and emulator folders, the
   setup's own checks), so a broken game folder spends no request; the session's `-DryRun` needs the address (it is given it in its
   environment), so it runs after the request. Then it asks `GET https://d1reimagined.com/api/tester/relay` (`Authorization: Bearer <key>`; `src/hosted_win.cpp`, WinHTTP
   with TLS checks, no redirects, the answer read up to 16 KB, off the UI thread; **Cancel** returns to Home). `relay_url` is taken
   only when it starts with `wss://`, is at most 512 characters and has no blanks, quotes or control characters. It is handed to
   `Start-D1Session.ps1` as `D1_LAUNCHER_RELAY_URL` in that child's environment block alone (and to the preflight's `-DryRun`), kept in
   memory for the retries, never in this process' environment, a file, a log or a report (`d1_hosted::childEnvironment`). The answer also carries `tester`, the tester id (`t` and 8 lowercase letters or digits, for example `t0abc1234`); it is kept for the report only when it has exactly that shape, and a missing or odd one never stops the start. It is not the secret. 401 and
   403 show the server's `message` (untrusted: cleaned and cut at 200 characters) with **Who is playing?**; 429 and 503 show it, with
   Retry-After in minutes for 429; no connection says "Can't reach d1reimagined.com. Check your internet connection and try again."
5. Exit code 75 (servers full): the Starting screen counts down from 30 s and starts the script again with the same address, until
   Cancel. Exit code 76 (a PC the VPS has not learned yet): "Getting ready…", every 5 s for at most 3 minutes, then **Who is playing?**. Neither is a
   crash: no error dialog and no crash-report offer (`d1l::nextRetry`). Cancel during a countdown returns to Home at once.
6. **Settings > Servers** (tester release): "Our servers (recommended)" or "This PC", written as `D1_SERVERS` in `launcher.env`;
   "This PC" needs prepared game data (the steps below) and changes nothing in Windows. The tab also has **Project Tiger account**.
   Our servers are multiplayer only, as the original game is: every Play on Our servers (Home tiles, `--orbit` / `--mission1` / `--tower`,
   the Missions & strikes list) starts the session `together`, the shared server set where testers invite each other from the game's own
   roster. The relay client's `d1-relay: peer address=10.78.0.<n>
   player=<NAME>` line gives the game its address (`D1_NET_SELF`) and Guardian name; a relay that prints none stops the start with "Our
   servers can't do Play together yet. Try again later."

## First run on this PC's own servers (local mode)

The tester release is a zip whose root is a snapshot of this repository with `Destiny.exe` at the root, plus
`bin\shadPS4\shadPS4.exe` and `bin\servers\*.exe` (our prebuilt binaries). When `bin\shadPS4\shadPS4.exe` sits next
to `Destiny.exe` the launcher is in **tester mode**. You bring your own PS4 dump of CUSA00219 build 56578; nothing
of the game is in the zip.

1. Unzip anywhere and run `Destiny.exe`. With no game dump set, the **Setup** screen opens by itself and looks for the
   dump (it is also the **Setup** tile and the status pill at the top right of the home screen, to run it again).
   The home screen shows **one** primary button, the next step from the failing checks (`d1l::nextStepFor`):
   **Find your game**, **Prepare game data**, then **Play**. The network steps below appear only with an older emulator, which
   has no network of its own: **Set up the network (needs admin once)**.
   **Set up everything** (the big button at the top of Setup) does those steps in order and stops when one needs the tester:
   it finds the game (`-FindGame`), runs **Prepare game data** (`-MakeManifest`), then, for an older emulator, the network
   setup (`d1-lab-net.cmd`, one Windows administrator prompt), then checks again; a row of marks (Find your game, Prepare game
   data, Set up the network when it is listed, Check everything) shows done, running and needs-you. Each step never repeats in one run (`d1l::guidedNext`), so a step that
   did not work stops the run with a plain sentence instead of looping. When every check passes, Setup closes by itself and the
   home screen opens with **Play** focused. Each step also has its own button (**Find my game**, **Prepare data**, **Set up
   network**, **Check again**) and its own **Fix** button on the failing check.
2. **Find my game** runs `d1-tester-setup.ps1 -FindGame -Json` (`tools/ps4_setup/d1-find-game.ps1`): the folder above the
   release, the Desktop, Downloads and Documents, then fixed and removable drives, depth about 3, at most about 20 s, never
   a network or CD drive. It returns `{"candidates":[{"path","title_id","version","region","supported","reason"}],"searched":[...],"timed_out":bool}`.
   One supported candidate fills the **Game dump** box and the checks run; several are listed in the right-hand panel
   ("Use this"); unsupported ones are listed with the region message. A dump chosen with **Browse** is treated the same.
   **Data folder**: where game data and run files go (default `%LOCALAPPDATA%\ProjectTiger`). The folders under `%APPDATA%` and
   `%LOCALAPPDATA%` that launchers up to 0.1.39 used are renamed to `ProjectTiger` at the first start, with a hidden junction left at the
   old name, so saved paths and an older launcher keep using the same files. Nothing is copied or deleted; a folder that cannot be
   renamed stays in use under its old name and is tried again at the next start (`src/folders.cpp`). Going back to an older release: its
   network-rule removal does not know the new firewall group name (`Project Tiger servers`), so remove the rules with this release first.
   **Game dump**: the `CUSA00219` folder (it holds `eboot.bin`, `sce_sys\param.sfo` and `packages\`), or the folder
   that contains exactly one `CUSA00219` folder. Choosing one writes
   `%APPDATA%\ProjectTiger\paths.json`, or the file `D1_PATHS_CONFIG` names as in `tools/ps4_setup/D1Paths.ps1` (`root`, `game`, `shadps4`, `server_bin`; other keys already in it are kept) and runs
   `pwsh -NoProfile -ExecutionPolicy Bypass -File tools\ps4_setup\d1-tester-setup.ps1 -Json`. Each check (pwsh, game, eboot_pin, param_sfo,
   packages, manifest, eboot_elf, emulator, emulator_config, servers, network; an id the launcher does not know is shown as a plain row) is a row: a tick or a cross, what was found, and the fix.
3. **Prepare game data** runs by itself after a supported dump is chosen, when the manifest or eboot_elf check fails (it runs the same script with `-MakeManifest`; it can take a
   while, the window stays responsive). Before it, the data folder's drive is checked: under 1 GB free shows a warning.
4. **Set up the network (needs admin once)** appears when the network check fails. It runs `tools\ps4_setup\d1-lab-net.cmd`
   with the Windows administrator prompt (you approve it), waits, then checks again. Destiny.exe never elevates itself; in a tester release the Setup window can start tools\ps4_setup\d1-lab-net.cmd as administrator through Windows' own UAC prompt, only when the tester presses "Set up network (administrator)".
5. If PowerShell 7 is missing (a tester release carries its own in `bin\pwsh`, so this only happens when running from source or
   when the release is damaged and that folder is gone), the primary button becomes **Install PowerShell 7**. With `winget` on the PC it opens a visible console
   that runs `winget install --id Microsoft.PowerShell -e --source winget` (it may ask a question; a failure keeps the console open
   to read) and, when that console ends, Setup finds `pwsh.exe` again (also under `%ProgramFiles%\PowerShell\7`, which this
   process' PATH does not list yet) and checks everything by itself. Without `winget` it opens the download page (https://aka.ms/powershell)
   and says so. Destiny.exe elevates nothing for this: `winget` asks Windows itself if it needs to.
6. When every row passes, close the Setup screen (Esc) and press **Play** on **Orbit** or **Mission 1** (the last session you
   started is selected next time; it is kept in `%APPDATA%\ProjectTiger\launcher-state.txt`). In tester mode
   **The Tower** plays with either servers (Settings > Servers): it runs a short Mission 1 that finishes by itself after a few
   minutes (`lab-agr-quick-only-steps.txt`, as our servers' tower session) and you hold CONTINUE on the rewards screen to go
   to the Tower (#660).
7. **Save bug report** (home screen, and Setup's panel) writes `ProjectTiger-report-<time>.zip` to the Desktop and opens the
   folder. It is meant to be enough to see why a start failed. It holds:
   - `report.txt`: a summary first (release, mode, session, last outcome, the emulator's exit code, seconds until it ended, whether a game
     window was seen), then the launcher label, `RELEASE.txt`, the check results, the list of files and what was left out and why;
   - `system.txt` (`src/diag_win.cpp`, format `d1l/diag.h`): Windows edition, version and build; processor name, cores and threads, AVX, AVX2,
     BMI1/2, F16C, FMA, SSE4.2; memory total, free and commit limit; every graphics adapter (name, vendor and device id, dedicated memory,
     driver version and date, which is the main one); the Vulkan loader and the Visual C++ runtime DLLs with their versions; monitors (size,
     refresh rate, HDR); the release, emulator, data and game folders (drive type, file system, free space, path length, non-ASCII characters,
     inside OneDrive, online-only program files, and for the game folder the count of online-only package files); whether the launcher is elevated; the known `launcher.env` settings; the mode and session. Before a start the launcher also counts the
     game dump's online-only package files (the base's and the update's `packages` folders, as the setup finds them; attributes only, nothing is downloaded; system.txt says "packages folder not found" when there is none); if any are, it logs it and shows a warning on the
     start screen ("N game files are stored online only in OneDrive ... choose Always keep on this device, or move it out of OneDrive"). The
     warning never blocks Play: a package OneDrive fetches while the game reads it can fail the game's own package check.
     Never the computer name, user name, e-mail, serial numbers, network addresses, the list of installed programs or window titles. A fact that
     cannot be read says so and why. It is read on its own thread with a 10 second limit;
   - `packages.txt` (`d1l::packageListingText`): the `.pkg` files of the game dump's `packages` folders (the base's and, in a split dump, the update's,
     found as `system.txt` finds them): the folders, count and total bytes of each, then one line per package, `<base|update> <name> <bytes>`, sorted. Directory
     entries and sizes only; no file is opened or hashed. With no game folder it says so in one line;
   - `windows-events.txt`: from the Windows Application log of the last 14 days (at most 40 newest) the Application Error (1000), Windows Error
     Reporting (1001), Application Hang (1002) and .NET Runtime (1026) records that name our programs (`shadPS4.exe`, `Destiny.exe`, `d1-*.exe`,
     `shadnet-server.exe`, and `pwsh.exe` only from the release folder), with time (UTC), faulting module, exception code and offset; and from the
     System log the display-driver resets (4101, `nvlddmkm`, `amdwddmg`, `amdkmdag`, `igfx`). Other programs' crashes are never included;
   - the run folder's logs and small files (`.log` such as `boot-progress.log`, which times each step before the emulator starts, `.err`, `.console`, and exactly `plan.txt`, `receipt.json`, `listeners.txt`,
     `servers-stopped.txt`, `boot-refused.txt`, `emulator.env`, `server.env`, `server-environment.txt`, `relay-session.txt`, `crash_info.txt`,
     `settings-<name>.env`), the session's `launcher.log` and `<name>.console` (the mission1 sibling folder; both the run folder's own folder and the one above it are searched, and report.txt says when neither holds them), and the two runs before it under `previous-1/` and
     `previous-2/` (only their small files and the last 256 KB of `emulator.log`); the emulator log is whole whenever the report fits;
   - the launcher's own logs: the start log, the previous start log, and the timeline `destiny-launcher-events.log` (and `.prev.log`).
   Anything outside that list is never taken: the name list is an allow-list (`d1l::reportFileAllowed`), and the manifest, ELF, eboot, frames,
   screenshots, `config.json`, `paths.json`, keys, the tester key, the server address, the player store and `launcher-state` are on the exclusion list.
   `%USERPROFILE%` replaces the user's home folder, and likewise %LOCALAPPDATA%, %APPDATA%, %HOMESHARE%, OneDrive, a Desktop, Documents or Downloads moved elsewhere, and the bare user name and computer name (%USERNAME%, %COMPUTERNAME%; in UTF-8 and in the ANSI code page); the tester key and the server address are hidden as `(hidden)` in every file. Only a run folder inside the data folder (or beside paths.json) is read, junctions and links are not followed; otherwise report.txt says the run's logs were left out. Its members are deflated (`src/deflate.cpp`, a standard zip any tool opens). The zip is at most 25 MB as written, compressed: when it is larger the previous runs go first, then the beginnings of the server logs, then the middle of the emulator log (its start and end stay, the gap is marked), then the largest file whole; report.txt names each cut. **Logs folder** and **Data folder** open those folders. Saving a report sends nothing anywhere. `Destiny.exe --report <file.zip>` writes the same report to a file of your choice without opening a window or starting anything.
   How the files are read. A log in UTF-16 (with a byte order mark, or recognised by its zero bytes) is converted to UTF-8, and a UTF-8
   byte order mark is dropped, before anything is hidden. A file read from its end drops its partial first line (up to the first line end,
   else the first blank, else the first 4096 bytes), so a key or a path cut in two is never left half visible. User folders and the PC name
   are also hidden when written with `%5C`, `%2F`, `%3A` or `%20`, as a `file:///` URL or with doubled backslashes. In every log except the
   emulator's own, a ws, wss, http or https URL whose host is not d1reimagined.com, github.com or this PC, and any address with a port, is
   hidden, and so is any bare host that stood in one anywhere in the report (the game's host names in the emulator's logs stay). A file that
   Windows marks online-only (OneDrive and the like) is never opened, not even for its version: report.txt lists it as "online only, not read".
   A bare user name or PC name shorter than 3 characters is only hidden inside a path (as a bare word it would match ordinary text). The names
   of the files in the zip are hidden like their contents. The files are gathered on a worker thread (Save bug report shows a
   message and then the result; the Send dialog shows "Gathering the files..." with Send disabled until they are ready), so the window keeps
   drawing; closing the dialog or the launcher meanwhile is safe.
8. **Send report…** (home screen, next to Save bug report) sends that same report to the project, only after you press **Send**. The dialog has a box for what happened, an optional contact, the list of files that go (one zip, at most 25 MB; if it is larger, the largest logs are left out first and report.txt says so), **Open the zip** to look at exactly what is sent, and this sentence: "Logs can contain details about your PC. User folders and the PC name are replaced before sending. Reports are kept for 90 days, then deleted; quote the report id to have one deleted." With it goes a small JSON `meta` part: launcher version, release and emulator commit (from `RELEASE.txt`), Windows version, CPU, graphics adapter and RAM (through the same redaction as the logs), the last session started, the time, your description and contact, and an install id: a random UUID made once and kept in `%LOCALAPPDATA%/ProjectTiger/install-id.txt` (not from any hardware or account); `relay_session` is read from the last run folder's `relay-session.txt` when a hosted-server session wrote one, else null; `tester` is the tester id from that start's relay answer, sent as the last key only for a hosted-server start of this launcher run whose report is about the latest start (a This PC start, or a run folder from an earlier start, sends none, and the key is left out rather than sent empty). The Send dialog shows "tester id: t........" when it is sent, so you see what goes out. The request is `POST https://d1reimagined.com/api/reports` over TLS with the normal certificate checks (WinHTTP, `src/report_upload.cpp`; the pure parts are `include/d1l/upload.h`, tested by `tests/upload_tests.cpp`). On success it shows the report id with a Copy button. After a start that failed the dialog that explains it also offers **Send a crash report…**, which opens the same dialog. When the network or the server is not available, **Send later** keeps the zip and meta in `%LOCALAPPDATA%/ProjectTiger/pending-reports/`; the next start tries once, at most 3 attempts per report in all (the first Send counts), then deletes it and says so once. A rejected report (400, 413) is not retried; a rate limit (429) is kept for the next start. Automatic reports (crash, run end) are written to that folder first (attempts 0) and deleted only once the server stores them (201), so a launcher that closes mid-send loses nothing: the next start sends it again. Every report carries a random `upload_uid` (UUID v4, made once and kept in the queued meta, so each retry sends the same one) after `tester`. The emulator's `user\log\d1_crash.txt` is renamed to `d1_crash.previous.txt` when a session starts, so a report only carries a crash from that run; the report never includes the `.previous` file. Nothing is sent except the reports you send with Send and, while the tester terms are accepted, the automatic reports (a failed start, a crash, a session ending); **Withdraw** or the **Automatic reports** switch in Settings turns those off. When an automatic report goes, the home screen shows a small "Report sent (id)" note. The Send dialog lists the files, the play trace and the install id.

The portable logic (dump-folder pick, `paths.json` merge, check-line parsing, plain check labels, tester-mode detection) is in
`src/setup.cpp` and tested by `tests/setup_tests.cpp`; the Setup screen is `src/setup_wizard.cpp`.

## The look

`Destiny.exe` draws its own window (Dear ImGui with the Win32 and Direct3D 11 backends, vendored in
`third_party/imgui/`; Direct3D 11 is needed, the software WARP device is the fallback). It is 1280x720 and
resizable (960x600 at least; the layout scales with the window), per-monitor DPI aware, vsync, and idle it draws
only when something changes (input, the timer, the clock once a minute; about 30 frames a second while a tile
grows or a spinner turns).

- **Design system** (`src/ui_draw.h`, namespaces `ds` and `colour`): one 8 px spacing scale, a type scale (display 56,
  title 40, heading 22, subhead 17, body 16, small 14, caption 13), three control heights (52, 44, 36), three corner radii
  and the colours (white at low alpha over the gradient, cream for the primary action, gold for kickers and fixes). Text is
  placed by the middle of its capital letters (`drawTextMid`, `drawTextCentre`, `drawTextIn`), so labels in buttons, pills,
  tiles, rows and keycaps are optically centred; paragraphs are wrapped and centred by `drawParagraph`. The layout is written for
  1280x720 and scales with the window (960x600 at least, any size and display scale above it).
- **Home**: a dark gradient window. Top: the project logo, "Project Tiger", a pill ("Tester release <version>",
  read from the release's `RELEASE.txt`; "Developer checkout" otherwise), then on the right a status pill ("Setup
  complete" or "Setup needed", from the last setup check; tester release only), the gear (Settings) and the clock.
  Then one large **Play** card with **What works now** beside it (the file `tools/launcher/what-works.txt`, read at start from the release;
  three headings, Works, Experimental, Not yet; a missing file leaves the panel out without a message). Play is the only way into the game
  from the home screen, and it **signs in to Orbit**, as the original game does; the player uses the Director. Where a new Guardian starts is up to the game and the servers,
  not the launcher. **Settings > Servers > Start over on This PC** (with This PC chosen; after a confirm) renames `%LOCALAPPDATA%\ProjectTiger\player-store` to `player-store.<time>` beside it, so the next Play on This PC finds no Guardian and the game opens its character creation. Nothing is deleted: rename the folder back to return to that Guardian. It refuses while the game, This PC's servers or the item manager run. There is no button that replays A Guardian Rises on its own, as in the original game: it is played again by creating a new Guardian in an empty character slot, and the Play card says so. First run, in order: Setup (game data), the account name ("the name other players see, like your PSN name"; on our servers the first Play does not start the game until the servers have a name for the tester: no name opens the Create dialog, and a rate limit, a pause or no connection shows the message with Retry; once a name is saved Play goes on without the answer. A This PC session has no name step: its session never takes a name; the tester terms are not a step: the first Play with no answer shows them, in `start()` in `src/destiny_main.cpp`), then Play.
  Under the cards: **Options**, **Setup** (tester release, with "N of M" once checked), the two report buttons
  (tester release) and **Known issues** (the project's docs/KNOWN-ISSUES.md page in the browser). With This PC chosen there are also **Open TIM**, **Give items** and **Missions & strikes**. The command-line starts below
  (`--orbit`, `--mission1`, `--tower`, `--activity`) are unchanged. The footer shows the build, the Discord status
  (`D1_DISCORD` in `launcher.env`) and the keys. Keys: Enter plays, Tab walks Play, Options, the status pill and the gear.
- **Setup**: two columns. Left: the first-time-setup text, the primary button (**Set up everything**, **Install PowerShell 7** One more check, added by the launcher itself, looks at the chosen game folder's `sku_config.txt` (the update folder's copy when the dump has one). The game itself checks only the file's first two header words and its signature, so a missing file, or one that does not start with `01 00 00 00 00 00 00 00`, stops a start (row `sku_file`: "sku_config.txt in your game folder is damaged or missing ..."). A size the format cannot have (264 bytes plus blocks of 16), or a file that exists but could not be read, is only a warning row (`sku_size`) that never blocks. No hash is kept. A second warning row, `old_network`, appears only on our servers with a current emulator when the hosts file still holds the whole block the old network setup wrote: it says the block is no longer needed and can stop other games signing in, and its **Remove it** button runs `d1-lab-net-remove.cmd` as administrator (only on that click). It never blocks either. With no paths.json, or none that names a game folder, the row is left out (the script's own game checks already say so). The crash text for a log with `failed to validate signature` gives the same sku_config text; a guest `ud2` trap says "The game stopped itself after an error." There is no automatic relaunch after a crash, so no relaunch limit.
  or **Go to Play**), the four steps, **Game dump** and **Data folder** boxes with Browse buttons, a status line and the four
  single-step buttons. Right: the **Checks** panel: the failing checks first, each with its plain label, one plain sentence, the one
  button that fixes it where the launcher can (Install PowerShell 7, Find my game, Choose folder, Prepare, Set up) and **Details** (what
  the script found and its fix text, with **Copy**); the passing ones below, one line each. Esc or Close leaves it; not while a step is
  running.
- **Starting**: while the files are checked and the game starts, a progress screen with the last status line and
  **Cancel** (the same stop as closing the window).
- **Settings**: three tabs (Display, Controls, Keys) in the same look, opened from the gear or **Options**; **Save** writes the files
  described under "Settings" below, **Cancel** or Esc leaves without saving. In the web UI, **Options** opens the settings
  pages, the same on Windows, Linux and macOS: Display, Controls, Keys, Game and, in a tester release, Servers (`ui/src/screens/DisplayScreen.tsx`, `ControlsScreen.tsx`, `KeysScreen.tsx`, `GameScreen.tsx`, `ServersScreen.tsx`). Each saves
  its own keys only; **Other settings** opens this screen for the groups that have no page yet.
- **Events** (web UI): which public event, enemies on the move or Taken invasion comes in which patrol area, and when
  (`ui/src/screens/EventsScreen.tsx`). The servers have them by the clock alone, so the page works them out itself (`ui/src/events/`)
  and asks no server; `event_times.rs` in the activity host writes its table and a test there holds the two together. A server that is
  told otherwise for a test (`D1_SCRIPTHOST_EVENT_WAIT`, `D1_SCRIPTHOST_EVENT_KIND`), or runs without `D1_AH_PUBLIC_AMBIENT`, does not follow it.
  On Windows, **Events** on the "game is running" screen opens the same page over it, with nothing else of the home; **Back** returns to
  **End session**, and so does the game ending.
- **Messages**: what used to be Windows message boxes (a start that failed, the bug report written, a step still running) are
  dialogs in the same look, with **Copy details** for the long ones; Enter or Esc presses the main button.

The logo is the project's emblem (`branding/mark-512.png`, embedded by `src/destiny.rc`, drawn as a texture and served to the web UI as `/assets/mark.png`; see [branding/README.md](../../branding/README.md)), and `branding/logo.ico` is the exe, taskbar and window icon.

Fonts (Inter and Space Grotesk, SIL OFL 1.1) are embedded in `Destiny.exe` as resources, so a tester release is still
one exe. Licences and checksums: `third_party/` and [THIRD_PARTY.md](../../THIRD_PARTY.md).

## Build

```powershell
pwsh tools/launcher/build.ps1 -Test
```

It finds Visual Studio with `vswhere`, loads the x64 build environment into that one process, configures
CMake with Ninja (the ones on `PATH`, or the ones Visual Studio ships) and builds at BelowNormal priority.
The result is `tools/launcher/build/Release/bin/Destiny.exe`; `-Test` also builds and runs
`launcher_tests` (the portable core: settings, session commands, key bindings, JSON). `-Config Debug` or
`RelWithDebInfo` builds those instead.

`-Version 0.1.8` stamps the release version into the exe (its user-agent `ProjectTigerLauncher/0.1.8`, bug reports and log;
CMake variable `D1L_RELEASE_VERSION`, default CMake's placeholder project version). The exe holds the text `D1L-VERSION=<version>`;
`tools/release/New-TesterRelease.ps1` refuses a `-LauncherExe` whose text differs from its `-Version`. The updater reads the installed
version from `RELEASE.txt`, not from the exe, and is unchanged.
The same version, the project's name and the licence are in the exe's Properties > Details (`src/version.rc.in`).

The opt-in WebView2 Update screen is milestone 1 of [DESIGN-WEBVIEW2-UI.md](DESIGN-WEBVIEW2-UI.md):

```powershell
pwsh tools/launcher/build.ps1 -Test -WebViewUi
```

That command requires Node.js on `PATH`. It runs `npm ci`, the TypeScript check and Vitest tests in `ui/`, embeds the
production HTML/JS/CSS as resources, and downloads the pinned Microsoft.Web.WebView2 SDK into the ignored
`.generated/` directory. `-UiDist <folder>` uses prebuilt assets instead; `D1L_WEBVIEW2_SDK` or `-WebView2Sdk`
selects an existing SDK package. When the WebView2 runtime is missing at start, the launcher downloads Microsoft's Evergreen bootstrapper
(`go.microsoft.com/fwlink/p/?LinkId=2124703`), runs it with `/silent /install` only if WinVerifyTrust accepts its signature and the signer is Microsoft
Corporation, and tries again; the message box remains the fallback. The default build remains the existing ImGui UI. In the WebView2 build only the
mandatory Update screen changes; all other screens and the Update screen fallback remain ImGui.

`Destiny.exe` finds the repository by looking up from its own folder for `tools/launcher/Start-D1Session.ps1`,
so keep it inside the checkout (or set `D1_REPO` to it). A shortcut works from anywhere.

## Use

| Start | What it runs |
|---|---|
| double-click, then choose | the home screen: the large **Play** card (Orbit), What works now, **Options** (Settings), **Setup** (tester release), the gear |
| `Destiny.exe --orbit` | at once: the geared Guardian at orbit, the Director open |
| `Destiny.exe --mission1` | at once: A Guardian Rises, hand-played |
| `Destiny.exe --tower` | at once: the Tower, by the route lab run ec1 proved |
| `Destiny.exe --dry-run [--orbit \| --mission1 \| --tower]` | prints the exact commands each session would run (all three by default), starts nothing |
| `Destiny.exe --snapshot <folder> [--size WxH[,WxH...]] [--scale 1.0\|1.5]` | draws every screen from fixed sample data into one PNG each (`<screen>_<W>x<H>[@<scale>x].png`) and exits 0; no window is shown, no session starts, and `paths.json`, `launcher.env` and your dump are not read or written. `--size` is the window in pixels at 100% (several, comma separated: `1280x720,960x600,1920x1080`), `--scale` the display scale (the PNG is size x scale pixels). It is how the design is reviewed. |

When the game ends, the launcher comes back to the home screen, so you can play again or report a problem. A start from
the command line (`--orbit`, `--mission1`, `--tower`, `--activity`) closes the launcher with the game.

The sessions, and the scripts behind each (all in `tools/launcher/Start-D1Session.ps1`):

- **orbit**: `tools/ps4_setup/d1-full-game.ps1 -Profile tools/launcher/session-base.env`. That profile is
  `ps4/profiles/full-game.env` (the geared Guardian, vendors, the Activity Host following the launched
  activity, and the gameplay subsystems it switches on: multiplayer and matchmaking, the activity framework,
  social, rewards, the player store, the unlock clock) with the PC client's emulator knobs, so a new full-game
  knob reaches testers by default. It turns off only the script bridge, whose inputs a release folder lacks (node,
  the tiger checkout, the bundle export), and the emulator's measurement knobs; `tests/test_tester_mode.py`
  (`OrbitProfileParity`) names each exclusion. The player store keeps its own default folder. The geared profile is first given its missing completion flags once with
  `tools/ps4_setup/d1-geared-profile-flags.ps1` (so the character screen draws the Guardian); if that cannot be
  built, the stock geared profile is served. The first start builds the servers (cargo on `PATH`), which takes a while.
- **mission1**: `tools/ps4_setup/d1-agr-run.ps1` with `ps4/fixtures/56578/mission/agr-steps-hand-played.txt`, and
  `tools/ps4_setup/d1-agr-postgame-watch.ps1` beside it so the post-game screens fill. Take the pad when the
  mission starts; hold CONTINUE (triangle, about 3 s) at the post-game screens to leave for the Tower. In a tester
  session (a game folder is configured) the script gets `-NoAutoSkip`: it presses no skip key, so the Mars opening, the
  revival and the wake-up cutscenes play until the player skips them (the script only presses X at the title to start).
  Lab runs keep the unattended skips.
- **tower on hosted servers** (tester release, our servers): `Start-D1Session.ps1 -Session tower` takes **mission1's** branch
  (`d1-agr-run.ps1 -Hosted`) with `-RelaySession tower` and mission1's profile (`session-base.env`). The relay's own set for
  "tower" decides what the servers serve; the local schedule, unlock list and world table that branch builds are inputs
  `d1-agr-run.ps1` requires and the hosted servers do not read. No node, tiger or bundle export is needed on the PC.
- **Missions & strikes** (This PC only; the **Missions & strikes** button under its tools opens the picker; the command line is `--activity <index>`):
  `Start-D1Session.ps1 -Session mission1 -Activity <index>`, with the index from `tools/launcher/activities.tsv` (index, kind, name,
  game identifier, unlock flags for the operator, how the lab played it). Valid only with mission1. On This PC it is an
  Orbit start whose scripts (`d1-this-pc-scripts.py --activity <index>`) send a ready-made Guardian with full gear straight into the mission: your own
  Guardians are not in it and do not change. The Discord status is the activity's name; a bug report's session line reads `mission1 activity <index>`.
  On hosted servers it goes to the relay client as `--activity <index>`, which only the project's own test keys may ask for.
- **Mission scripts on This PC** (orbit): before the servers start, `tools/ps4_setup/d1-this-pc-scripts.py` reads the mission rows from the
  player's own copy when they are not there yet (the Mission sandbox's setup and folder, `sandbox/bundles` in the Project Tiger data folder:
  about 50 MB, once per game copy and row reader) and puts our servers' script values (`ps4/hosting/d1-orbit-env`) after `session-base.env`. The
  release's own Node runs the scripts; the activity host starts one per activity and it ends with it. When anything is missing the session
  starts as `session-base.env` alone has it (missions load, nothing in them happens) and the launcher shows "Mission scripts: off" with the
  reason. The same on Linux and macOS (`mission_scripts` in `linux/d1-folders.sh`).
  On Windows and macOS the same step starts `lab/script-runner/tools/worldexport.py`, which reads the patrols' beacons, chests and material
  nodes into `sandbox/patrols` once, at low priority beside the game: no start waits for it. It reads a planet at a time and keeps each
  one it finished; the next start goes on with the rest. A patrol has them from its first start after its planet is there, in the same
  session too (the launcher says so under its status until all are there). The log is `patrol-content.log` in the run's folder. When it
  fails the missions and the patrols' enemies still play. On Linux `d1-linux.sh` does the same itself (`D1_PATROL_ENEMIES`).
  A mission picked here has no Orbit to go on to (the Activity Rewards screen's hold-triangle wants it). On every route the launcher stays reachable
  while the game runs: it is minimised, not hidden (taskbar, Alt+Tab), and its Playing screen shows a hint and an **End session** button (plus **Items**
  on Our servers). End session stops the session's
  processes like Cancel does (the job and the tracked process ids, the config files put back) and returns to the menu (#808).
  The label after each mission is its live status: at startup the launcher asks `GET <origin>/api/mission-status` (3 s, on a thread of its own,
  `D1_MISSION_STATUS_URL` overrides, `D1_NO_REMOTE_KNOBS=1` switches it off) and shows `(works)`, `(issues: note)`, `(broken: note)`,
  `(crashes: note)` or `(untested)` in place of the lab label baked into the build. Any failure (network, bad JSON, version other than 1, a body over
  256 KiB, an unknown status or index) keeps the baked label; nothing is cached (`tools/launcher/src/mission_status.h`, `tests/test_launcher_mission_status.py`).
- **tower** (This PC servers, the lab): the route lab run ec1 proved (build 56578, emulator fork d1 b5088541): A Guardian Rises started at its
  last phase, its real scripted completion, the rewards screen, CONTINUE, the reveal (165), Tower North. It is
  `tools/ps4_setup/d1-full-game.ps1` on `ps4/profiles/full-game.env` (the script bridge), with
  `D1_AH_SCRIPTS_START_PHASE=164:6`, `D1_AH_SCRIPTS_LIST_RETRY=0`, `D1_AH_SCRIPTS_START_DELAY=5` and the tutorial
  Guardian served as the lab's `gh2.ps1` serves it. **It needs the full-game profile's inputs**: node, the tiger
  checkout, and the private bundle export (`D1_BUNDLES_DIR`); the start check says which is missing. The start-phase
  activity table is the committed `ps4/fixtures/56578/scripts/activities.txt` with `regions=5:104,6:105` (the bridge's own
  phase-log regions for A Guardian Rises' phases 5 and 6, as in `docs/STATUS.md`) added to its row 164, written to the
  staging folder; if that row is not found the start stops and says so. Cutscenes are skippable as usual; hold CONTINUE
  (triangle, about 3 s) on the rewards screen. **Tower characters (on by default)** in Settings also places the characters of all
  three Tower areas, in this session and in an **orbit** or **Mission 1** session on This PC servers (whose Tower otherwise has Tower North's characters only): `tools/ps4_setup/d1-tower-npcs.py` (PR #438) writes the list into a staged copy of the mission folder whose
  world table (`world-table-cine-live.txt`, or `world-table-tower.txt` in Mission 1) names it in its Tower rows, and the session adds `D1_AH_WORLD_TABLE` (the staged table) and
  `D1_AH_SENSOR_AUTHORITY=3,1,0`. A checkout without that script says so and does not start.

Each start checks first (the lab's path resolver, then the session's own `-DryRun`) and shows a dialog naming what
is missing: PowerShell, `D1_ROOT`, the emulator, an input file, a running lab. It then runs the session hidden in
a job object with kill-on-close, shows a start window with the last line of the start log, and minimises it (taskbar, Alt+Tab) when the
game window appears. Closing the game window ends the job: every server, helper and the emulator it started. Closing
the start window or pressing Cancel does the same, and so does the launcher being killed.
The log is `%LOCALAPPDATA%\ProjectTiger\destiny-launcher.log`; the lab's own run folders hold the rest.
Before a start truncates the log, the previous one is kept as `destiny-launcher.prev.log` when it named a run folder (one
generation; a start that got nowhere does not push it out). The bug report takes the run folder from the current log, else from
the previous one, says which in `report.txt`, and includes both logs. Every session script says its run folder as soon as it
is known (`run folder: <path> (manifest.json ...`: the report reads up to ` (manifest.json`); mission1 says the contained
boot's own folder once it exists (not earlier: a start that fails in its first seconds names no run, so it does not replace the
previous run's log). `relay-session.txt` is read beside the logs or in `boot\`; the report's relay_session comes only from the
current log's run, and one found through the previous log is named in `report.txt` as the previous run's. While the run has no `emulator.log` (the boot copies it when it ends), the report adds the tail of
`<emulator folder>\user\log\shad_log.txt` as `emulator/shad_log.txt`, only from the emulator folder the launcher resolved (a link
is never followed; unknown folder: left out, with a note). A shadPS4.exe outside the session's job is taken as the session's only
when its full path is the configured emulator's and it started after the session did; it is then ended with the session (path
and start time re-checked) and one line goes to `destiny-launcher-events.log`. Programs of the session that Windows took out of the
job (a Microsoft Store PowerShell's children) are found by parentage: every process started by the script, by a job member or by
an already exited one of them, created after the session started, is held by handle and ended by that handle, never by name, when
the session ends (servers first, the emulator last); an event-log line names them. In tester mode the Starting screen has
**Save bug report** next to Cancel; it does not stop the session.

## Tester terms and the play trace

A tester release asks about its terms (`tools/launcher/terms.txt`; read them there or in the launcher, they are the text that counts) the first
time you press Play (and again when the terms change). The terms never lock Play: **Accept** turns on the recording and the automatic reports, and **Don't accept**
turns it all off and Play goes ahead either way. Settings -> Servers has an **Automatic reports** switch (on by default while the terms are accepted)
that turns just the automatic reports off; **Withdraw** turns off the play trace and the automatic reports. Accepting turns on:

- **A play trace** of every session (Orbit, Mission 1, the Tower, on our servers and on This PC): your pad, keyboard and mouse input as the game
  receives it, where your Guardian is and which way it faces, and which screen or activity you are in with timings, frame rate and hitches. Nothing
  outside the game window. The emulator writes `playtrace.txt` when `D1_PLAYTRACE=<path>` is set; the launcher sets it for each session (Orbit and
  the Tower into the run folder beside the emulator log, Mission 1 into its session folder) exactly while the terms are accepted
  (`Start-D1Session.ps1 -PlayTrace`).
- **Automatic reports** at the end of a session and on a crash, with the trace in the report: `playtrace.txt` is on the report allow-list,
  deflated like the other files; when the report would pass the upload limit the trace is the first thing cut (its first 2 MB and last 8 MB stay,
  with the line `E <t> note trimmed <n> bytes` between them, where t is the last time in the kept start so the trace stays in time order). A
trace over 10 MB is always cut that way when it is read for a report, whatever the zip size. **Save bug report** includes the newest session's trace too.
  Logs, system details and the trace are kept for 90 days, then deleted.

**Not accepting is the opt-out, and the game stays playable.** With no answer, **Don't accept** or **Withdraw**, no `D1_PLAYTRACE` is set, nothing is
sent automatically, and a report you save or send by hand has no play trace in it (the report itself is still allowed: you chose to send it). The
answer is stored in `%APPDATA%/ProjectTiger/launcher-state.txt`: `terms_accepted_version=<version>` and `terms_accepted_utc`, or
`terms_declined_version=<version>` and `terms_declined_utc`; writing one pair removes the other (the latest decision wins), and a decision counts
only while its version equals the `version` line of `terms.txt`, so a changed version asks again. **Settings > Servers > Tester terms** has **Read**
(with **Accept** while they are not accepted) and **Withdraw** (it asks first, and is a decline). Withdrawing takes effect from the next Play:
a session that is already running keeps its trace. On a decline or withdraw the queued automatic reports and any queued report that holds a play
trace are deleted; a queued report you sent by hand without a trace stays and is still sent. At each start the quiet retry sends an automatic
report (or one with a trace) only while the terms are accepted. The lab (a developer checkout) is never asked and records nothing unless a
`D1_PLAYTRACE` setting asks.
`Destiny.exe --snapshot <folder> --terms <terms.txt>` draws the terms screens from that file.

## Settings

The Settings screen writes `%APPDATA%/ProjectTiger/launcher.env`, next to the lab's `paths.json`: one
`D1_KEY=VALUE` line per emulator knob (an empty value unsets the knob), and these launcher-only keys,
`D1_LAUNCHER_WIDTH`, `D1_LAUNCHER_HEIGHT` (the render size), `D1_LAUNCHER_TOWER_NPCS`, `D1_LAUNCHER_FPS60`, `D1_LAUNCHER_NATIVE`, `D1_LAUNCHER_NO_IDLE_KICK`, `D1_LAUNCHER_ASCEND_TO_LIGHT` and `D1_LAUNCHER_START_ITEMS`, which are not passed on.
`D1_LAUNCHER_NO_IDLE_KICK=1` ("Never kick for inactivity (This PC)", off by default) has the servers on This PC give both of the game's idle limits (`D1_INACTIVITY_MS`, `D1_SOCIAL_INACTIVITY_MS`) as 2147483647 ms, 24 days. Without it they are one day in activities and the game's own 60 minutes in social places. Every game that joins those servers gets the same.
`D1_LAUNCHER_ASCEND_TO_LIGHT=1` ("Year 1 gear can reach your Light (This PC)", off by default) sets the servers' `D1_ASCEND_TO_LIGHT=1` on This PC: "Ascend" takes a Year 1 item to the Light of the gear the Guardian wears, at most 400, instead of 170. Ours, not the original's. Every game that joins those servers gets the same.
`D1_LAUNCHER_START_ITEMS` ("Start the item manager with the game", on unless it is `0`) starts the item manager with every Play on This PC (bundled Python, no console) and ends it with the game, without a message box and without opening the page: F10 > Tester does, which gets its address in `D1_ITEMS_URL`. The launcher's log says when it was not started and why. Our servers never start it.
`D1_LAUNCHER_NATIVE=1` ("Run without the emulator (experimental)", off by default) makes Play run d1native (`native/`) instead of
shadPS4. The release's `bin/native/` holds it under the emulator's file name (`shadPS4.exe`, with `SDL3.dll`, `libssl-3.dll` and `libcrypto-3.dll` beside it; `New-TesterRelease.ps1 -NativeExe -SdlZip`),
and the launcher points `D1_SHADPS4` there for the start, so the relay, the Guardian name (`D1_PLAYER_NAME`), the patch (the 60 Hz lab-orbit file, which carries the unsigned-manifest flag) and the
window are the emulator's own start (`Start-D1ContainedBoot.ps1` runs it as `-p PATCH -g eboot.bin`). Settings shows the option only when the release has `bin/native/`; without it Play uses the emulator. The option always uses the 60 Hz client patch (the Settings text says so). The two variables reach only that start's processes, and the Linux launcher has no toggle yet (`native/Play-Native.sh`).
`D1_LAUNCHER_FPS60=1` ("Frame rate above 30 (experimental)", off by default) swaps the session's client patch for the 60 Hz engine clock one,
`ps4/patches/CUSA00219-56578-lab-orbit-60hz.xml` (`launch:CLIENT_PATCH` for orbit and tower, `-ClientPatch` for mission1); without it the stock 30 Hz clock runs,
because above 30 the first mission's Breach to Divide transition crashes (#662). 
`Start-D1Session.ps1` gives the emulator knobs to `d1-full-game.ps1` as the optional (`?`) lines of a generated
profile that includes the session's own, so an emulator build that lacks a knob drops it and reports it instead of
refusing to start; the mission1 session sets them as environment variables of the emulator. Nothing else is stored.
The knob names are the fork's (`d1/README.md`, `d1/PC-CONTROLS.md`).

| Setting | Knob | Notes |
|---|---|---|
| Render size (1920x1080, 2560x1440, 3840x2160) | `D1_VIDEO=1` (at every size, so the settings panel (F10 unless you changed it) opens at 1920x1080 too) with `D1_LAUNCHER_WIDTH`/`HEIGHT`, applied as `D1Video.width`/`height` in the emulator's `user/config.json` **for one session** | The fork's D1 Video controls read the size from `D1Video`; the lab keeps them off (`D1_VIDEO=0`). When the size in `config.json` differs from the one chosen, the launcher saves the original `config.json` bytes beside it (`config.json.d1launcher-backup`), writes the size, and when the session ends (game closed, Cancel, an error, the job kill) waits for the emulator to be gone and puts the original bytes back, checking the hash. If the launcher itself is killed, the backup is restored at the next start. The chosen size is always checked, 1920x1080 included: `config.json` is edited (and restored) only when its `D1Video` size differs from it, so a size the panel saved never beats the Settings choice, and with no size saved at 1920x1080 it is never touched. At 1920x1080 a `config.json` the launcher cannot read or parse (empty, cut short, edited by hand) is left as it is, with a note in the launcher's event log, and the game starts; at another size it stops the start with the reason. `D1_VIDEO` in `launcher.env` is ignored for launcher sessions (always on). The frame rate is not written to `config.json`: the emulator takes `D1_FPS` over a rate saved there, so the Settings choice wins. Changes made in the F10 panel are kept for the next start: when a session ends, before `config.json` is put back, the launcher writes a changed size and frame rate to `launcher.env` (the Settings values, so a later Settings change still wins) and the field of view, look and aim sensitivity, invert Y and stats mode to `%APPDATA%/ProjectTiger/d1video.json`, which the next start merges into `D1Video` with the size. A `config.json` that does not parse carries nothing over. A look or aim sensitivity or invert Y changed in the Settings screen replaces the kept value. If the game or the PC is killed mid-session, that session's panel changes are not kept. |
| Render size, Run without the emulator | `D1_RESOLUTION=2560x1440` (set by the session from the same Settings choice) | d1native renders at it from the start; `D1Video` is the emulator's. |
| Window mode | `D1_FULLSCREEN` = `off`, `borderless`, `exclusive` (unset: the emulator's own setting) | |
| Frame rate target | `D1_FPS` (no line or empty: the session's default, 60; `monitor`: "Match my monitor", at each start the primary monitor's refresh rate minus 3 (97 on 100 Hz), written as a number to `launcher.session.env` so the emulator never sees "monitor", and no cap when Windows reports no rate; `0`: uncapped; Settings writes no line for Default and an empty `D1_FPS=` is skipped, unlike other knobs where empty unsets) | |
| Show the frame rate | `D1_OVERLAY=1` | |
| Keep game speed | `D1_FPS_FAST_GUARD` (`1` or `2`) and `D1_FPS_FLOOR` (10 to 60) | The guard from `d1/README.md`: `2` keeps game time at real time without lowering the frame rate. |
| The PC layout | `D1_PC_LAYOUT=1` with `D1_MOUSE_CURSOR`, `D1_MOUSE_BUTTONS`, `D1_MOUSE_LOOK`, `D1_PAD_KEEP_KEYBOARD` | Off unsets all five. |
| Keyboard keys in the game's prompts | `D1_KBM_PROMPTS=1` | Experimental in the fork. d1native (Run without the emulator) follows it too: off shows the controller's buttons, which the session says with `D1_KBM_PROMPTS=0`. |
| Test teleport (F1) | `D1_TELEPORT=1` | This PC only: Teleport forward in the settings panel (#671), also on F1 by default (the switch names your key; Keys, Shortcuts). Start-D1Session.ps1 drops it unless D1_LAUNCHER_SERVERS is `this-pc`. |
| Look and aim sensitivity, invert look | `D1_MOUSE_LOOK_SENS`, `D1_MOUSE_ADS_SENS`, `D1_MOUSE_INVERT_Y=1` | Empty is the fork's default. |
| Discord status | `D1_DISCORD` (set to `1` by every session; `0` in `launcher.env` turns it off), `D1_DISCORD_STATE` (the state line, up to 127 bytes; the session sets "In orbit", "A Guardian Rises" or "The Tower"; a value in `launcher.env` wins), `D1_DISCORD_APP_ID` (optional, 17 to 20 digits: another Discord application), `D1_DISCORD_STATUS_FILE` (optional path for the live activity status, written by the servers on This PC and by the relay client on hosted servers; empty disables it). d1native reads the same knobs | Discord rich presence from the emulator, with the image `branding/mark-512.png` (rendered by `tools/branding/render-mark.py` from `branding/emblem-1024.png`). The header line reads "Playing <Discord application name>": since fork `d1` 45029954 (tester build 0.1.3) the emulator's default application is the project's own, so it reads "Playing Project Tiger" (older builds used shadPS4's); `D1_DISCORD_APP_ID` picks another application. The local servers and emulator use the same status-file override. Discord's activity sharing (User Settings, Activity Privacy) must be on. An emulator build without these knobs ignores them. **Settings -> Display -> Show what I'm playing in Discord** (default on) writes `D1_LAUNCHER_DISCORD=0` when off, which the session reads (`Start-D1Session.ps1`); a `D1_DISCORD=0` already in `launcher.env` still turns it off. |
| Straight connections | `D1_DIRECT` for the relay client: `1`, or `0` with `D1_LAUNCHER_DIRECT=0` (Settings > "Connect straight to other players"). Players' PCs then see each other's internet address |
| Key bindings | `%APPDATA%/ProjectTiger/input/d1-pc.ini` and `d1-kbm-prompts.ini` (the launcher's own copies), applied to the emulator's `user/input_config` for the session | The files the fork reads (F8 reloads them in game). Nothing is stored in the emulator's folder: at the start of a session the launcher copies your two files into `user/input_config` only if they differ from what is there, after saving the originals (or the fact that a file was absent) beside them, and puts the originals back byte for byte when the session ends. Back at the default keys, your copies are removed and the emulator's files are never touched. Side buttons (Mouse 4 and 5) and the wheel can be bound; with the PC layout on, Mouse 4 also presses square and Mouse 5 circle (the game layer's own buttons). Esc, F2 to F6, F9, Delete, keypad + and - (the emulator's own hotkeys) and the left, right and middle buttons cannot be bound. The page's **Shortcuts** group moves the emulator's hotkeys: `hotkey_d1_teleport` (F1 by default), `hotkey_d1_panel` (F10), `hotkey_fullscreen` (F11), `hotkey_capture_frame` (the screenshot, F12; Alt+F12 stays as it is), `hotkey_toggle_mouse_to_joystick` (F7) and `hotkey_reload_inputs` (F8). The teleport and the panel take keyboard keys only. With the panel off F10 and something else on it, `hotkey_show_fps = unmapped` is written too. A line is written only for a changed one; a shortcut whose key goes to another action is written `unmapped` (the settings panel's never is: it goes back to F10); an emulator build that does not read a name ignores its line. d1native has its own keys (its settings panel, Controls). |

The emulator's folder is where `tools/ps4_setup/D1Paths.ps1 ShadPS4` puts it. The fork's `d1/README.md` lists `D1_OVERLAY`,
`D1_FULLSCREEN`, `D1_FPS_FAST_GUARD` and `D1_FPS_FLOOR`; an older emulator build drops any it lacks.

## Hosted servers

Outside a tester release every session starts the game's servers on this PC (a tester release plays on the hosted servers by default, see above). With `D1_SERVERS=hosted` in `launcher.env` it starts the
local `d1-relay client` instead (`bin/servers/d1-relay.exe` in the release), which carries the game's traffic to the hosted
servers; the emulator side is the same (the D1 Lab adapter, the hosts redirects, the firewall scope, the emulator config).
No `shadnet-server`, `d1-responder`, `d1-activity-host`, script host or `d1-oracle` is started.

| Key or file | Meaning |
|---|---|
| `D1_SERVERS` | `local` (also missing or empty) or `hosted`; anything else stops the session before it starts. Not an emulator knob. |
| `D1_RELAY_URL` | The relay's `wss://` address (the launcher gives it as `D1_LAUNCHER_RELAY_URL` in the child environment, which wins; this line is the older way). No default; hosted with none set stops with "Hosted servers: no relay address set." |
| `D1_LOCAL_RELAY_URL` | Hosted mode only: a relay on this PC (the local servers kit). `ws://` or `wss://` (any letter case), host exactly `127.0.0.1`, `localhost` or `[::1]`, an optional `:port` (1 to 65535; default 80 / 443), then nothing or a path starting with `/`; printable ASCII, no blanks, quotes or backslash, at most 512 bytes (`d1l::parseLocalRelay`; the same rule for a plain `ws://` in `d1-relay client --url`, `Start-D1Session.ps1` and `Start-D1ContainedBoot.ps1`). When set, Play does not ask the website for an address, and no request that carries the tester key is made at all (Settings > Change name says "Not available while you play on your own local servers."); it uses the address exactly as it uses the website's (`D1_LAUNCHER_RELAY_URL` in the child environment) and reads the tester key from the same file; the maintenance notice is not polled and the emulator is given none; the update check and the public mission-status and client-knob requests (no key) are unchanged. Home says "Servers: your own local servers (host:port)". Reports made after a local session (meta `"servers":"local"`, session mode "local servers") are saved in `%LOCALAPPDATA%/ProjectTiger/pending-reports/` with no attempt counted and are never uploaded, now or later: they stay there for the tester to hand over. A value that is wrong, a key written in another letter case (`d1_local_relay_url`), a `launcher.env` saved as UTF-16 or one that cannot be read is never taken for "not set": Home says "Servers: D1_LOCAL_RELAY_URL in launcher.env is not a local address (<reason>). Play will not start until it is fixed or removed." and Play stops with "D1_LOCAL_RELAY_URL in launcher.env is not a local address: <reason>"; there is no fallback to the hosted relay. No GUI field yet. |
| `%LOCALAPPDATA%\ProjectTiger\tester-key.txt` | One line, the secret this PC plays with (made at the first Play). Missing or empty stops with "Hosted servers: no Guardian on this PC yet." The session never prints, logs or copies it: the relay gets the file's path (`--key-file`). |
| `%LOCALAPPDATA%\ProjectTiger\install-id.txt` | One lowercase UUIDv4 line. Made on the first hosted start and kept; a missing or invalid file is replaced. A `-DryRun` makes none. |

`Start-D1Session.ps1` passes these to `d1-full-game.ps1` (`launch:HOSTED=1`, `RELAY_KEY_FILE`,
`RELAY_INSTALL_ID`, `RELAY_RELEASE`, `RELAY_SESSION`; the relay's address is not among them: it travels in the child environment only, as
`D1_LAUNCHER_RELAY_URL`, which the boot reads and removes before anything starts), which starts `Start-D1ContainedBoot.ps1 -Hosted`. After the usual containment checks the
boot starts `d1-relay.exe client --url <D1_RELAY_URL> --key-file <tester-key.txt> --install-id <uuid> --release <version from RELEASE.txt, or ""> --session <orbit|mission1|tower>`
with its output in `relay.log` and `relay.err.log` of the run's `boot` folder, and waits up to 300 s for the line
`d1-relay: ready session=<s> slot=<n>`. On that line it writes the session id to `relay-session.txt` (and the process id to
`relay.pid`) and starts the emulator. A `d1-relay: refused: ...` line (exit 3), a bind failure (`d1-relay: cannot bind ...`, exit 2),
an early exit or the timeout stops the relay by its exact process id, shows the reason line in the boot's refusal message
(`boot-refused.txt`) and does not start the emulator. When the session ends the relay is stopped by process id where the servers
were (`servers-stopped.txt`). When the game closes on the hosted servers, the launcher reads `relay.log` and `relay.err.log`: if the last `d1-relay: ended:` or `d1-relay: refused:` line comes after a `ready` line (staff ended the session, a newer session from the same install replaced it, or a reconnect was refused), the launcher comes back to its home screen with a "Your session ended" dialog of fixed text (`d1l::sessionEndedText`, never log text) and Play works again; any other end closes the launcher as before. The relay needs its own inbound firewall rule, made by the network setup (`d1-lab-net.ps1`, the same group as the servers'); a setup from before the relay existed has none, and the session stops with "Hosted servers: re-run setup (the relay has no firewall rule yet)." before it starts anything. The relay refuses if one of its own socket binds fails. Contained hosted sessions use only TCP 31313 and 31315 on host loopback, so unrelated applications on other loopback ports can stay running. After the ready line, the boot checks that the relay listens only on loopback and the lab address (`listeners.txt`). Every stop, including a refusal, leaves `servers-stopped.txt`.

The hand-played mission1 session starts its servers through `d1-agr-run.ps1` and `d1-lab-served.ps1`: with hosted servers `Start-D1Session.ps1` passes `-Hosted` and the relay's key file, install id and session down as parameters (the relay's address only in the child environment, `D1_LAUNCHER_RELAY_URL`, never as an argument; an ambient `D1_SERVERS` or `D1_RELAY_*` variable is ignored and removed), `d1-lab-served.ps1` starts the same `Start-D1ContainedBoot.ps1 -Hosted`, `d1-agr-run.ps1` does not wait for a local activity host and ends at once with the boot's refusal text when the boot refuses, and the post-game watch is not started (the hosted servers run their own copy). The Tower session's server-side settings do not apply to hosted servers.

## The emulator's files stay as they were

`user/config.json` (the render size) and the two `user/input_config` ini files (your key bindings) are the deployed
emulator's own. A session changes them only through `FileGuard` (`include/d1l/file_guard.h`): the original bytes (or the
fact that the file was absent) go beside the file with their length and hash, every write is to a temporary name, flushed
to disk and renamed, and when the session ends (game closed, Cancel, an error, the job kill, Windows shutting down)
the launcher waits for every process of the job to be gone (up to 30 s) and then puts the originals back and checks
length and hash. If the launcher itself is killed, the next start restores them, but only when the stored length and
hash of the backup verify: a partial, empty or mismatching backup leaves the file alone and keeps the backup for a person
to look at. The start window says when a recovery ran, and `%LOCALAPPDATA%/ProjectTiger/destiny-launcher-events.log`
keeps a line for it, for a settings value that was ignored, and for a restore that failed.

## The memory check before a start

The emulator asks Windows to commit about 8.3 GB at once (7936 MB + 512 MB, plus `extra_dmem_in_mbytes` and
`extra_fmem_in_mbytes` from `user/config.json`); when Windows cannot, it ends at boot with no window. Before a start
changes anything, `d1l::commitPreflight` (`include/d1l/preflight.h`) compares that need plus a 512 MB margin with the free
commit and with how far the page files can grow (the registry's `PagingFiles` list and the free space of their drives). It
refuses, saying how much to free, only when it is known not to fit, and only once per launcher session: pressing Play
again starts anyway (logged), so a wrong reading cannot lock a player out. When the fit depends on the page file growing, the
launcher also tries the allocation itself (a page-file-backed mapping of the need without the margin, closed at once); if Windows
refuses it, that is the same refusal, with the Windows error in the log. When the page-file growth cannot be read it
logs a line in the events log and starts anyway.

## Free space and old session folders

Before a Play starts any script, the launcher removes old session folders and then checks the drive of its data folder and of the
emulator: under 1 GB free it says which drive and stops (a second press of Play starts anyway).

Removed: `full-game\` and `contained-boot\` folders in the staging folder named `<stamp>-play-<date>-<time>`, with their play-trace folder
(on Linux and macOS, `runs/<stamp>[-hosted]`). Kept: the newest 10, the ones a bug report reads, the newest refused start and anything
changed in the last 24 hours; with less than 5 GB free, only the newest 3 and the ones a bug report reads. Nothing is removed in a lab or
developer workspace, and caches, player stores, saves and downloads are never touched.
Players' sessions take no pictures of the window; only lab runs do.

## Updates while you play, and client knobs from the server

**Background updates** (the tester release; `update.h`, `update_win.cpp`). While the launcher runs it asks the project's server for the
latest release every 30 minutes, give or take up to 5 (the same request as the start check, `D1_UPDATE_API` overrides the address). A release newer than the
running one is downloaded to `update-staging\<tag>\` beside `Destiny.exe`, checked exactly as the start check does (SHA256SUMS.txt and
the release's digest, the archive's paths) and unpacked there; `update-staging\ready.json` (`{"tag", "dir", "sha256"}`) is written
last, after a `manifest.txt` of every unpacked file's size and SHA-256. The installed files are never touched while the game runs. The log says `update: <tag> ready: applies next time you start`.
At the next start, before anything else, a `ready.json` whose tag is newer than the running version is applied with the same swap
as the start update (the staged zip's SHA-256 and every unpacked file against the manifest written when it was staged are checked again first), with no prompt, and Destiny restarts. Staged
files that fail the check, are not newer, or have no `ready.json` are deleted and the start goes on with the running version.
`D1_NO_UPDATE_CHECK=1` turns the start check, the background check and applying a staged update off.

**Client knobs.** At every game start, before the session script runs, the launcher asks `https://d1reimagined.com/api/client-knobs`
(the origin of the releases address; `D1_CLIENT_KNOBS_URL` sets the whole address, `D1_NO_REMOTE_KNOBS=1` turns it off) with a 3 s
timeout, so a client fix switch such as `D1_GROUND_CAST_INLINE` can be flipped for every tester without a download. The answer is

```json
{"version": 1, "env": {"D1_SOME_KNOB": "1", "D1_OTHER": ""}}
```

Other top-level fields are ignored; any other `version` makes the document unusable. A key is taken only when it is on the release's own allow list, `tools/launcher/remote-knobs.allow` (one name per line, each with a
`#NNN` reason; a missing file allows nothing; seeded only with emulator crash-guard and fix switches, so a new switch becomes remotely flippable in the release that adds
it); any other key is dropped and logged as `not allowed`. Each entry is also checked, and an entry that fails is
dropped and logged by key: the key must be `^D1_[A-Z0-9_]{1,60}$`, the value `^[A-Za-z0-9_.,+-]{0,64}$`, at most 64 entries, and
never `D1_UPDATE_API`, `D1_CLIENT_KNOBS_URL`, `D1_NO_REMOTE_KNOBS`, `D1_NO_UPDATE_CHECK`, `D1_LAUNCHER_*`, or a key containing `PATH`,
`DIR`, `ROOT`, `REPO`, `URL`, `API`, `HOST`, `ADDR`, `KEY`, `TOKEN`, `EXE` or `CMD`: no path, address, program or credential comes from
the server. A knob the tester set (the process environment or `launcher.env`) always wins; the server only fills the rest. The accepted
knobs go after `launcher.env`'s lines in `%APPDATA%\ProjectTiger\launcher.session.env`, which the session script reads as its settings
(launcher.env itself is not changed), and the launcher log lists the applied keys (never values). A good document is kept as
`client-knobs.cache.json` beside `Destiny.exe`; when the server cannot be reached, or answers something unusable, the cached copy is used
(checked again), else nothing. A failure never stops the start.

## Maintenance notice from the server

The launcher asks `GET <origin of the release address>/api/notice` once when it opens and then every 60 s for as long as it is open, including while
a session runs (3 s each, on a thread of its own, nothing kept across restarts). `D1_NOTICE_URL` replaces the whole address (https, for a test server);
`D1_NO_NOTICE=1` turns the feature off. The answer is a JSON object of at most 4 KiB:

```json
{"version": 1, "start": 1796000000, "message": "Servers restart for maintenance."}
```

`start` is whole seconds since 1970 (UTC), or 0 for no time; `{"version": 1}` or an empty message means no notice. Rules: `version` is 1; the
message is at most 200 bytes of UTF-8 after trimming, on one line, with no control characters; `start` is an integer of 0 or more. A document that breaks
one, a timeout, or an HTTP error counts as no notice: the tester never sees an error (a change of state is written once to the launcher's event log).

A notice shows as a banner on the home screen and on the in-session screen: the message, then, when `start` is set, the local time and a countdown
("in 12 min"; "now" once it has begun). The banner goes 5 minutes after `start`, or when the server stops sending the notice. Play stays allowed.

For the emulator, a session's start script is given `D1_NOTICE_FILE`: a file in the launcher's data folder (`%LOCALAPPDATA%\ProjectTiger\notice-<id of
this install>.txt`, not in the emulator's user folder). The launcher keeps it current while the session runs, replacing it atomically only when the
content changes, and removes it when there is no notice, when the session ends and when the launcher exits. Its content is exactly three lines, each ending
with a line feed:

```
v1
<start as decimal seconds, or 0>
<message>
```

The session also gets `D1_LAUNCHER_SERVERS` (`ours` or `this-pc`; the native game's mods go by it) and `D1_MARK_FILE` (`marks-<UTC yyyymmdd-hhmmss>.tsv` in `%LOCALAPPDATA%\ProjectTiger`, the
folder the bug report reads the launcher's logs from); a bug report includes the newest such file when it is under 256 KiB. To try it offline, serve a
static file over https and set `D1_NOTICE_URL` to its address.

It also gets `D1_REPORT_REQUEST` (`report-request.json`) and `D1_REPORT_RESULT` (`report-result.json`), both in `%LOCALAPPDATA%\ProjectTiger`, for the F10
panel's "Report a problem" (d1native: "Send report with a picture"). Both files are deleted when a session starts and when it ends. The emulator writes the request atomically (`.tmp`, then rename):
`{"schema":1,"requested_unix_ms":<int64>,"note":"<printable ASCII>","position":[x,y,z] or null,"screenshot_requested":true|false}`. While a session runs the
launcher checks for it once a second on a worker thread, reads and deletes it, and sends a "bug" report the way the Report a problem button does, with the
description `[in-game] <note>` (`(no note)` when empty; the position is added when given). The press in the game counts as the Send confirmation. With
`screenshot_requested` it waits up to 3 s for a PNG in the emulator's `user\screenshots` folder written at or after `requested_unix_ms` and adds the newest
(under 10 MiB) as `screenshot.png`. Nothing in the request names a path or an address. The answer is written atomically to the result file:
`{"schema":1,"requested_unix_ms":<same>,"ok":true|false,"id":"<report id or empty>","message":"<why not, e.g. offline, upload failed: 503>"}`; a request that
cannot be read gets `ok:false` and "the request could not be read". On your own local servers the report is kept on the PC and not sent, as with the button.
A session takes at most 5 in-game reports, at least 60 s apart; a request over that is answered `ok:false` ("a report was sent less than a minute ago",
"the in-game report limit for this session is reached"). A report is queued in `pending-reports` (the automatic reports' cap) before it is sent and
dropped from there when sent, so one cut off by closing the launcher is retried at the next start. The request is taken by renaming it to a private name
before it is read, and is left where it is until the launcher is ready. A request whose time cannot be read is answered with `requested_unix_ms` 0, and
the emulator accepts a result carrying its own `requested_unix_ms` or 0.

## The item manager on our servers

On our servers the Items button works when the server offers the items stream. At each start the launcher picks a free port on `127.0.0.1` (it
binds port 0, reads the port, closes it again, and tries once more if that fails) and passes it to the start script as `-ItemsPort <n>`, which gives it
to the relay client as `--items-port <n>` (`-RelayItemsPort` on the boot scripts, `launch:RELAY_ITEMS_PORT` for orbit and tower). The launcher also
gives the start script `D1_ITEMS_URL=http://127.0.0.1:<n>` (`d1l::sessionEnvAdditions`, only on our servers), which the emulator's settings panel's "Open item
manager" uses. The relay client prints one line after `ready`: `d1-relay: items port=<n>` (listening), `d1-relay: items not offered` or `d1-relay: items
cannot bind`. The start script deletes any old `relay-items.txt` before it starts the relay, and writes the answer to `relay-items.txt` in the run
folder: exactly the port number, the word `none` (the server does not offer items) or `cannot-bind`. It rewrites the file when a reconnect changes the
answer. The script waits at most 2 seconds for the line (it is on the start path); an older relay client prints no line and gets `none`. The launcher
reads the file (every 1.5 s for the button, and again when the button is pressed) and believes a port only when it is the one it chose. The button then
opens exactly `http://127.0.0.1:<n>` in the browser. For `none` it is greyed out and says "Not available on this server yet."; for `cannot-bind` it is
greyed out and says "The item manager could not start on this PC. Close the game and press Play again." Pressing a greyed button says the same. If the
relay client's process (`relay.pid`) is gone while the game still runs, the file is stale and the button is back to "Not available on this server yet.".
When the session ends the port, the address and the run folder are forgotten and the button is idle again. This PC is unchanged. The port and
address are not in the launcher's own logs, and `relay-items.txt` is not part of a bug report (it is not on the report file allow-list,
`reportFileAllowed`); `relay.log` is, and holds the loopback port line.

`D1_ITEMS_URL` in the game's environment is decided once, when the game starts: the boot script keeps it only when the relay's answer is the chosen
port by then (within the 2 seconds), and removes it otherwise. So the two buttons can disagree later: if the server stops offering items after a
reconnect, the launcher's button greys out, but the in-game settings panel's "Open TIM" button still opens an address that does not load until the
session is restarted. If the items line arrives only after the game started without the address, the launcher's button enables and works, and the
in-game button needs a restart of the session.

## Settings file and paths

- `launcher.env` is read tolerantly by both sides: a BOM and blanks around the key and the value are ignored, a line that is
  not `D1_KEY=VALUE` is skipped with a warning, and a number out of range is ignored with a warning (frame rate 0 or 10 to
  1000, lowest frame rate 10 to 60, guard 1 or 2, sensitivity above 0 and up to 100, width 640 to 7680, height 360 to 4320).
- A lab or repository path with blanks: `d1-full-game.ps1`'s `@include` takes no blanks, so the launcher's generated profile
  sits in `tools/launcher/.generated` (git-ignored, removed after the start) and includes the session profile by a relative
  name. `d1-agr-run.ps1` passes its paths to child processes unquoted, so the mission1 session gives it the 8.3 short names of
  the fixtures, staging and workspace folders and of the scripts; if a drive has no 8.3 names it stops and says so. The lab
  scripts themselves are not changed.
- Not supported: a checkout reached through a WSL path (a UNC path such as `//wsl$/Ubuntu/...`, or `/mnt/c/...` seen from Windows tools). The scripts,
  the job object and the 8.3 names all assume a local drive path. Keep the repository and the lab on a Windows drive.

## What this is not

- Not an installer, and not a way around the lab network: it never touches the firewall, adapters or the hosts
  file. If the contained boot refuses, set up the lab network as documented and start again. The refusal text
  (the contained boot's `boot-refused.txt` in the run folder) is shown first in the could-not-start message, and in
  a release the Setup window opens after it. In a release the start also runs the setup's own checks first and
  opens Setup instead of starting anything while one fails.
- Not a different runtime: the game still runs in the shadPS4 fork, served by this repository's servers.
- Offline results only, until someone plays it: the unit tests cover the core, `--dry-run` shows the commands. That
  the window, the job object and each session work in game is shown in a lab run, not by these.

## Files

| File | |
|---|---|
| `src/destiny_main.cpp` | the window and frame loop, the checks, the job object, the game-window watch, `--dry-run` |
| `src/home_ui.cpp`, `src/setup_wizard.cpp` | the home and progress screens, the Setup screen and its worker threads (find the dump, prepare, network, install PowerShell, the guided run) |
| `src/terms.cpp`, `src/terms_ui.cpp`, `terms.txt` | the tester terms: the parser and the acceptance rules (portable, `tests/terms_tests.cpp`), the terms screen, and the text |
| `src/snapshot.cpp` | `--snapshot`: every screen from sample data into PNG files (WIC), no window shown |
| `src/bug_report.cpp`, `src/report.cpp`, `src/deflate.cpp` | the bug report: the Windows side (files, Desktop) and the portable core (redaction, exclusion list, zip) |
| `src/diag.cpp`, `src/diag_win.cpp`, `src/event_log.cpp` | the detail of a report: the summary, the PC facts (`system.txt`), the Windows records (`windows-events.txt`), the known fatal lines, the staged trimming (portable core in `diag.cpp`, unit tested) and the launcher timeline (`destiny-launcher-events.log`) |
| `src/ui_draw.cpp`, `src/ui_controls.cpp`, `src/ui_gfx.cpp`, `src/destiny.rc` | the design system and drawing helpers (gradient, mark, icons, text, buttons, pills), the form controls and message dialog, the Direct3D 11 surface, the embedded fonts |
| `third_party/` | Dear ImGui (MIT) and the Inter and Space Grotesk fonts (SIL OFL 1.1), unmodified, with their licences |
| `src/destiny_settings.cpp` | the Settings screen (opened from the gear) |
| `src/session.cpp`, `src/bindings.cpp`, `src/json.cpp` | the portable core (`include/d1l/`), unit tested |
| `src/update.cpp`, `src/update_win.cpp`, `src/remote_knobs.cpp` | the start update and the background staging of the next one (`update_tests`), and the client knobs document: validation, cache, precedence (portable, `remote_knobs_tests`) |
| `src/session_track.cpp` | the session's processes by parentage (handles held, ended by handle); `tests/track_tests.cpp` runs it on a real child outside a job |
| `Start-D1Session.ps1` | chooses and runs the lab scripts for a session (`-DryRun` prints, starts nothing) |
| `src/file_guard.cpp` | the session's changes to the emulator's files, and their restore |
| `session-base.env`, `session-tower.env` | the launch profiles of the orbit and Tower sessions |
| `build.ps1`, `CMakeLists.txt`, `tests/` | the build and its tests (`launcher_tests`, `guard_tests`, `setup_tests`, `report_tests`, `diag_tests`, `upload_tests`, `hosted_tests`) |
| `include/d1l/hosted.h`, `src/hosted.cpp`, `src/hosted_win.cpp` | the hosted servers: the mode rule, the tester key, the address request and its answer parser, the 75 and 76 retries, the child environment block (portable core, tested by `hosted_tests`) and the Windows side (key file, WinHTTP) |
| `DESIGN-WEBVIEW2-UI.md` | architecture, JS/C++ bridge, build/CI, and licence plan for the `0.1.9` WebView2 React UI redesign |

## Home screen (WebView2 build)

With `D1L_WEBVIEW_UI` the launcher shows a React home screen while it sits at Home (every other screen stays ImGui, which is also the whole UI
where WebView2 is missing). Two choices and one Play button: **Our servers** (the default: the shared set `-Session together`) and **This PC**. The
choice is kept as `D1_SERVERS` and is there again next time. This PC has its tools folded under it: the start (Orbit or the first mission), Missions &
strikes, the test teleport (`D1_TELEPORT`), **Open TIM**, **Give items** and the mission sandbox. The session gets the choice as `D1_LAUNCHER_SERVERS`. A player from
before 2 January 2027 who has Guardians only in This PC's old Test folder (`player-store-test`) gets a copy of them as This PC's at the next Play there;
the old folders stay where they are.
A **Game language** list (English, Français, Español, Deutsch, Italiano, Japanese, Português (Brasil)) is `D1_LAUNCHER_LANGUAGE` in `launcher.env`
(PS4 system language ids 1, 2, 3, 4, 5, 0, 17); each session writes it to `General.console_language` of the emulator's `user\config.json` and puts the file back,
like the render size. The voices of This PC follow it (`Get-D1VoiceManifest`). Nothing saved leaves the emulator's own setting. The game shows the language only if the copy of the game includes it.
**Friends and news** is the second tab: this week, news, events, friends and the clan. The servers' state and the players online stand under Play. Each is polled at most once a minute on a thread of its own (not while `D1_LOCAL_RELAY_URL` is set): players online (`GET /api/players-online`), this week's rotation (`GET /api/rotation`; no items shows "Rotation not published yet" with the week's date), server status (Online when players-online answered, else Unreachable) and News (the `/api/notice` line). 
Friends (Our servers) talks to `GET/POST <site>/api/friends[/request|accept|decline|remove]` with the tester key as Bearer token.
Clan (Our servers) does the same with `GET/POST <site>/api/clans[/create|join|leave|invite|kick|open|close]`; `/clan` in Discord is the other way in.
