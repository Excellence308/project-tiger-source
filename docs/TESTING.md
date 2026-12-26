# Testing Project Tiger

This is a preservation project. It revives the online services of Destiny 1 so the final PS4 build can run
on a PC emulator. It is not affiliated with Bungie or Activision.

**We never provide game files.** You need your own legally obtained copy of the game, and your own
console to dump it from. The release zip holds our programs and our source, nothing from the game.

**The complete game is not playable.** This is an early test. Read [What works](#what-works-and-what-does-not)
before you start.

## What you need

- Windows 10 or 11, 64-bit, with a GPU that runs Vulkan.
- PowerShell 7: **included in the release** (`bin\pwsh`, the official portable build); there is nothing to install,
  and nothing changes on your PC. If you run from the source tree instead, you need PowerShell 7.3 or newer: if it is
  missing, the Setup window shows an **Install PowerShell 7** button (see below). To install it yourself, run:

  ```
  winget install --id Microsoft.PowerShell
  ```

- A decrypted dump of Destiny (PS4) at **build 56578** (package 01.33). The dump folder holds
  `eboot.bin`, `sce_sys\` and `packages\`. A region works when its executable is the supported build, and the Setup
  window checks exactly that: your `eboot.bin` against the pinned build, whatever the title id (CUSA00219 for the US release
  is the one confirmed; Europe, CUSA00568, is accepted if its executable matches, not yet confirmed with a dump; see
  [REGIONS.md](REGIONS.md)). Other builds do not work, and the Setup window tells you if yours is one. The emulator side
  of Europe and Japan is in tester build 0.1.1 and later; neither has been confirmed with a dump yet (see REGIONS.md).
- A dump that came in **two folders**, a base and an update (patch), is supported: keep the two folders side by side.
  Setup reads the update's `eboot.bin` and `param.sfo` (its `APP_VER` is the update level, 01.33) and the packages of both
  folders (Prepare game data builds the served manifest from the base's and the update's `packages\`; a package in both
  comes from the update), and points the emulator at the base, which overlays the update when the update folder is named
  `<base folder name>-UPDATE` or `<base folder name>-patch`. You can pick the base, the update, or the folder holding both.
  If the update folder has another name, the Game info check fails and names the exact rename; the **Rename update folder**
  button (or `d1-tester-setup.ps1 -RenameUpdate`) renames it to `<base folder name>-UPDATE` beside the base. Nothing is
  renamed unless you press it (or run Set up everything, which presses it once).
  Setup pairs a base with the update beside it (same folder: named `<base folder name>-UPDATE` or `-patch`, or under any
  other name when it is the only update of that title there; it reads each folder's `sce_sys\param.sfo`: same TITLE_ID,
  category patch for the update). When it finds none beside the base, it also looks one level out, once, when you press
  Check or Set up (not while the window is open): the other folders in the base's parent folder's parent, and the folders
  directly inside them, so a base and an update each in a folder of their own under one common folder are found. The
  search is limited: nothing deeper, never a whole drive, at most 2000 entries and 200 folders in all, at most 64
  entries and 32 folders inside any one neighbour, two seconds of time, and a `param.sfo` over 1 MiB is not read. An update found this way is named in the message above the checks with the
  exact move to make (into the base's folder, named `<base folder name>-UPDATE`); Setup never moves it for you, and the
  emulator only uses it once you have. If you pick the update folder and its base is in another folder, the same search
  finds the base and says the same. If several are found, Setup says how many and uses none. If the limit (folders, total entries or time; a neighbour that merely holds many plain files does not count) was reached
  before anything was found, it says the folders around the base were only partly searched (too many to check) and
  how to place the update; for a 1.00 base the same message also says "This is the 1.00 base game. The 1.33 update was not found next to it".
  If your base is the 1.00 game and no update is found, it says "This is the 1.00 base game.
  The 1.33 update was not found next to it." instead of carrying on as if it were fine. A base that is already 01.33
  gets no message.
- A tester key from our Discord: type `/tester-key` there. You paste it into the launcher once. Only needed when playing on our hosted servers (not needed for **This PC**).
- Only for "This PC" (the section after this one): plenty of free disk space for the prepared game data. With the current
  emulator it needs no administrator rights and changes no network setting in Windows. (With an older emulator it needs the
  one-time network setup, and Windows asks with its own permission prompt.)

## Step by step

By default the game connects to our servers over the internet. There is no network setup, no game-data preparation, no
PowerShell to install and no settings file to edit. (Playing on your own PC's servers is the separate section "Playing on
This PC" below.)

To try a server change the way our hosted servers would run it, [`ps4/hosting`](../ps4/hosting/README.md) is the hosted
server's own session machinery (relay, slot launcher, per-session set runner, rendered session environments), which you can
run on your own machine with one command. It is for people who change the servers; testers play on **Our servers** or
**This PC** as described here.

1. Download `ProjectTiger-tester-<version>.zip` from the GitHub release and unzip it to a folder with a short path, on a
   normal drive (not a network or WSL path). `RELEASE.txt` inside lists the exact source and emulator commits and a SHA-256
   for every program. The `SHA256SUMS.txt` release asset checks the ZIP itself. The copy inside the ZIP checks
   the bundled files.
2. Run `Destiny.exe`. The home screen shows **Play** when your game and your key are already fine. The first time, the Setup
   window opens by itself ("Let's get your game ready") and shows three steps: **Find your game**, **Your tester key** and
   **Check everything**.
3. **Find your game.** Destiny looks for your dump by itself the first time (press **Set up everything** to look again; see "Finding your dump" below). One
   supported dump is filled in for you. If several are found, pick one from **Games found** (**Use this**). If it finds none,
   press **Browse...** and choose the dump folder yourself.
4. **Your tester key.** In Discord, type `/tester-key` in our server and copy the key it gives you. In Setup, press **Paste**
   (or click the box and press Ctrl+V). If the key is still on your clipboard when you come back to the launcher, Destiny takes it by itself and says so; a clipboard that is not a key is left alone. Spaces, quotes and capital letters do not matter. A text that is not a key is refused at
   once, and nothing is sent. The key is kept on this PC, for your Windows user only, and shown with all but its last four
   characters hidden; **Change key** replaces it (also in **Settings**, on the **Servers** tab). Never post your key.
   *(If you prefer to run local servers offline on your own PC without a tester key, click **Play on this PC instead (no key needed)** right under the key box.)*
   Under Wine or Proton on Linux, **This PC** is switched off with a one-line reason (it needs Windows): play on **Our servers**.
5. **Check everything.** Setup lists the checks it ran (the list can differ between releases; each row says what it found), and
   the count includes your key. When all pass, Setup shows "Everything is ready. Taking you to Play..." and opens the home
   screen with **Play** selected.
6. Press **Play**: it signs in to Orbit. Destiny asks our servers for a place (**Cancel** goes back to the home
   screen), then starts the game. If the servers are full or being updated it says so and tries again every 30 seconds until you press
   **Cancel**. If your key is new, it waits up to three minutes for the servers to learn it, then asks you to check the key. If
   our servers refuse your key, are paused, or you are offline, a message says so in plain words. Leave the launcher open while
   you play. Close the game, then the launcher, when you are done.
7. When the game shows **PRESS X TO PLAY**, press **Enter** with the default PC controls, **Cross** on a PlayStation
   controller, or **A** on an Xbox controller. With the legacy keyboard layout, press **Numpad 2**.

**Settings** (the gear at the top right, or **Options**) has four tabs: Display, Controls, Keys and **Servers**. On Servers you
choose **Our servers (recommended)** or **This PC**, change your key, and read or withdraw the **Tester terms**. **Save** keeps your changes and **Cancel** leaves
without saving. The first time you press Play, the launcher shows the tester terms: **Accept** turns on the play trace and the automatic
reports together; **Don't accept**, or withdrawing later, turns them off, and the game stays playable either way (see the launcher README). A manual bug
report is still possible without a trace. Withdrawing takes effect from your next Play, and automatic reports still waiting to be sent are deleted.

## Playing on This PC

Choose **This PC** on the Setup screen (**Play on this PC instead (no key needed)**) or under **Settings -> Servers**, to run the game's servers on your own PC instead of using ours (no Discord tester key needed). It needs prepared game data and nothing else: the game's network is private inside the emulator, so no network adapter, hosts file or firewall rule is set up and no administrator prompt appears. (Only an older emulator needs the one-time network setup below; its steps and checks then show as well.) Everything in this section only applies to This PC.

1. Download `ProjectTiger-tester-<version>.zip` from the GitHub release and unzip it to a folder with a
   short path, on a normal drive (not a network or WSL path). `RELEASE.txt` inside lists the exact source
   and emulator commits and a SHA-256 for every program. `SHA256SUMS.txt` lets you check them.
2. Run `Destiny.exe`. The first time, with no game dump set, the Setup window opens by itself ("Let's get your
   game ready"). The home screen has a **Setup** tile and a status pill at the top right ("Setup needed" or "Setup
   complete") to open it again. Until setup is done, the home screen's main button names the next step: **Find your
   game**, **Prepare game data** (or **Open Setup** if something that
   should come with the release is missing), then **Play**.
3. In the Setup window, press the big button, **Set up everything**. A row of marks under it shows where it
   is: **Find your game**, **Prepare game data**, **Check everything** (with an older emulator, **Set up the network** before the last). The button reads
   **Setting up...** while it works. After finding your game it runs the checks first and only does what they say is
   missing: it prepares the game data only when `manifest` or `eboot_elf` fails, and (older emulator) sets up the network only when
   `network` fails, then checks again. On a second run steps are skipped.
   1. **Find your game.** It looks for your dump (see "Finding your dump" below). One supported dump is filled in
      for you. If several are found, it stops and asks you to pick one from the **Games found** list. Press **Use this**,
      then **Set up everything** again to carry on.
   2. **Prepare game data.** It writes two files into your data folder, from your dump: the manifest our servers
      serve, and the plain ELF unwrapped from your `eboot.bin` (no keys, no decryption; an `eboot.bin` that is already
      the decrypted ELF of the supported build is accepted and copied). Each is checked against the pinned build, and a
      file that does not match is deleted. Both files are private to you: never post them. Your dump is not changed.
      This can take a while: keep the window open. The files are about 30 MB; the window warns when the data
      folder's drive has less than 1 GB free.
   3. **Set up the network** (older emulator only). Windows asks for permission once (UAC). Setup waits up to ten minutes for it to
      finish, then checks again. It adds the virtual network adapter itself; see below for what it changes.
   4. **Check everything.** It runs the checks and shows one row each: `pwsh`, `game`,
      `eboot_pin`, `param_sfo`, `packages`, `modules`, `manifest`, `eboot_elf`, `emulator`, `emulator_config`,
      `servers` (and `network` with an older emulator). (`emulator_config` passes when the emulator has no settings file yet: it is created
      the first time you press Play. If it fails, press **Play** once; see "What the launcher changes in the
      emulator's settings" below.)
   5. When every check passes, Setup shows "Everything is ready. Taking you to Play..." and opens the home screen with
      **Play** selected. The big button reads **Go to Play** if you are still on the Setup screen.

   If PowerShell 7 is missing, the big button reads **Install PowerShell 7** instead. It opens a visible console that
   runs `winget`. When that ends, Setup looks for PowerShell 7 again: if your game dump is already chosen it checks
   everything by itself; if not, it says so, and you press **Set up everything**. Without `winget` it opens the
   download page (https://aka.ms/powershell); install it, then press **Set up everything**.

   If a step fails, setup stops and says why in one plain sentence. It does not try the same step twice in one run
   and does not ask for administrator rights twice. Fix what it names, then press **Set up everything** again.
4. If a check fails, the **Checks** panel on the right lists the failing rows first. Each row has one plain sentence,
   one button that fixes it where the launcher can (**Install PowerShell 7**, **Find my game**, **Choose folder**,
   **Prepare**, **Set up**) and **Details**, which shows what the script found and its fix text (**Copy** copies
   it). Passing rows are listed below, one line each. Press **Check again** after a fix of your own.
5. The manual route still works. Under the big button are the boxes **Game dump** (the CUSA00219 folder, or the
   folder that holds it) and **Data folder** (where game data and run files are kept), each with **Browse...**, and
   single-step buttons: **Find my game**, **Prepare data**, **Set up network** (older emulator only) and **Check again**. Use them if
   **Set up everything** stops, or to choose a dump yourself. Choosing a supported dump saves your paths and runs
   the checks. **Games found** and **Show checks** switch the right-hand panel between the list of dumps and the
   checks.
6. Press the large **Play** button. It goes to character select and Orbit, with the Director open; with no Guardian saved yet the game
   opens its character creation (to replay A Guardian Rises create a new Guardian in an empty
   character slot, as in the original game; on This PC, **Settings > Servers > Start over on This PC** also sets the saved Guardian aside and the next Play opens character creation). The **What works now** panel says what is played through and what is
   not yet. It starts the local servers, waits until the activity host is listening, and then starts
   the emulator for you, so the title screen never reaches a host that is not up yet. Leave the launcher open
   while you play. Close the game, then the launcher, when you are done.

   **Missions & strikes** (the Test server's: our servers' shared set has no activity choice; the button of that name in the home screen's row is greyed out with **This PC**, and the
   command line refuses it there): the button opens a picker, and a pick, or `Destiny.exe --test --activity <index>`, starts a story
   mission, strike or raid on the Test server like Mission 1, with that activity (the indexes are in `tools/launcher/activities.tsv`).
   This is experimental: in our lab these were played to the end with a helper that does the fights for it, and nobody has
   played them through by hand yet, so tell us how far you get. A bug report names the activity next to the session.

**Items on Our servers and on your own local servers.** With the hosting kit's `items.on` flag (`up` sets it for your local kit), every set
that has a saved Guardian also runs one item manager confined to that Guardian, and the launcher's Items button reaches it through
the relay on the relay's own items port. It works while a session runs; once the game window is up the launcher is minimised on the taskbar (Alt+Tab), and its Playing screen has an Items button next to End session; items on a set without a saved Guardian are not offered.

**Items (This PC)** (a button in the home screen's row, tester release) opens the item manager in your browser: your
Guardian's carried items with names and icons, and Give, Equip, Remove, currency, XP and clan edits. It is greyed out on
**Our servers**, where your Guardian is stored on the VPS (hover it to see why). Nothing to install: the release brings its
own Python (`bin/python`, the official python.org embeddable package) and the launcher starts the tool without a console
window and stops it when you close the launcher. To have it start by itself each time the launcher starts on This PC, turn on
**Start the item manager with the launcher** in Settings (off by default). Start the game on This PC and sign in once first, so a Guardian exists;
changes reach the game while it runs (the servers must be up). The first time, it downloads the public item names and
descriptions once (about 3 MB, from the Destiny Item Manager project's archive of Bungie's Destiny 1 data, checked against a
pinned SHA-256) into your data folder, and fetches each icon from Bungie's public site the first time you look at it.
Without internet, items show as numbers and letters, and a banner offers to try the download again. The clan name and tag
are written into your saved Guardian when the servers are stopped (at once if they are, or when the game ends if the page
is still open) and show from the next launch. `python tools/item_manager/item_manager.py --check` (or the bundled
`bin\python\python.exe`) prints what it found: the run folder, the control and push files, the plain ELF and the item names.

**Settings** (the gear at the top right, or **Options**) is a screen inside the launcher; besides Servers it has three tabs: Display,
Controls and Keys. **Save** keeps your changes and **Cancel** leaves without saving.

## Playing on your own local servers

If you run the project's local servers kit (see `ps4/hosting/README.md`), Play can use your relay instead of Our
servers. Copy the kit's tester key to the place the launcher reads it from (the same file as for Our servers), then add one line to
`%APPDATA%\ProjectTiger\launcher.env`, with the address the kit prints (the kit's relay is `ws://127.0.0.1:8475/relay/v1`):

```
D1_LOCAL_RELAY_URL=ws://127.0.0.1:8475/relay/v1
```

The address must be `ws://` or `wss://` to `127.0.0.1`, `localhost` or `[::1]` (a port and a path are as the kit prints them); a plain
`ws://` to any other computer is refused, so your key never crosses a network in clear. While it is active, Home says "Servers: your own
local servers (host:port)", Destiny asks the website for no address, notice or account (Settings > Change name is switched off), and a bug
report is saved in `%LOCALAPPDATA%/ProjectTiger/pending-reports/` instead of being sent: it is never uploaded, now or later, so hand it over
yourself (the update check is unchanged). A wrong address, a key spelled in another letter case, or a `launcher.env` that is not saved as
UTF-8 or cannot be read is shown on Home, and Play stops with "D1_LOCAL_RELAY_URL in launcher.env is not a local address: ...".
Delete the line to go back to Our servers.

## What the network setup changes

Our servers and This PC with the current emulator (its file holds the text `D1_NET_CONTAINED`) need none of this: the game's network is private inside
the emulator and nothing is added to Windows. If you ran the network setup earlier, its redirect lines are still in the Windows hosts file.
Setup then shows an "Old network setup" note (a warning, it never stops you) with a **Remove it** button, and Play says the same in its log:
the lines are no longer needed and can stop other games from signing in. **Remove it** runs `d1-lab-net-remove.cmd` (below) after Windows'
own permission prompt; nothing edits the hosts file without that click.

If the network setup stops with the message that this Windows cannot read its network adapters (Windows reported "Invalid class"), you do
not need it: update to the current release.

The game refuses to run on a loopback-only network. So the setup (`tools/ps4_setup/d1-lab-net.ps1`, started
by `d1-lab-net.cmd`) makes a private, virtual address that nothing outside your PC can reach. It changes
four things:

- **A virtual network adapter.** It uses the "Microsoft KM-TEST Loopback Adapter" that ships with Windows.
  If it is not installed, the setup adds it itself (it creates the device from Windows' own `netloop.inf`,
  hardware id `*MSLOOP`; nothing is downloaded) and carries on in the same run. Only if that fails does it
  open Windows' hardware wizard, print the steps to add it by hand and stop; run the setup again after
  that. The adapter is renamed "D1 Lab" and gets the address 10.77.0.2/24,
  with no gateway, no DNS registration, IPv6 off and the lowest priority (metric 9999).
- **A firewall rule.** "D1 shadPS4 - block outbound" stops the emulator, by the exact path of
  `bin\shadPS4\shadPS4.exe` in the folder you unzipped to, from sending anything to any address except
  10.77.0.0/24. The emulator can only talk to the project's local servers. **If you move the folder or
  unzip a new release somewhere else, the rule no longer matches: undo the old setup first, then run
  the network setup again.**
- **Firewall rules for the release's servers.** The servers run from the release's own `bin\servers` folder,
  and Windows Firewall judges each program by its exact path. For `d1-responder.exe`, `d1-activity-host.exe`
  and `shadnet-server.exe` in that folder (found from the setup script's own location, never from an
  environment variable; a network, subst or relative path is refused), the setup adds inbound **Allow** rules
  named `D1 server - <name>` in the firewall group "Project Tiger servers" (TCP; the responder has a second
  one for UDP). Each rule covers only that exact program, your lab address 10.77.0.2 (and 127.0.0.1), and
  connections from 10.77.0.0/24 (and 127.0.0.1): nothing else on your network can reach the servers.
  The setup also deletes the block rules Windows creates when its prompt for these servers is cancelled
  (enabled, inbound, named like the program, no group, for exactly one of the three programs); a Block rule
  beats an Allow rule. Every rule it deletes is printed and logged in `d1-lab-net-removed-rules.log` (in the
  staging folder, or your temp folder if that is not set). A Block rule you made yourself is never touched.
  If the setup ends with an error, the launcher shows the step it stopped at and the reason (from `d1-lab-net.log`), and a bug report includes both logs as `setup/<name>`.
  Run the setup again after moving the release: it creates the new rules first, then replaces the old group rules.
- **Hosts entries.** A block in `C:\Windows\System32\drivers\etc\hosts`. It begins with a line starting
  `# >>> D1 local redirects (` and ends with `# <<< D1 local redirects`. It points the game's old server
  names (for example `deadorbit.net`, `gravityshavings.net`, the Demonware STUN names and some PlayStation
  and Bungie names) at 10.77.0.2, so the game finds our local servers. Each run saves a copy of your
  hosts file first, as another `hosts.d1-backup-<date>` in the same folder.

Nothing is sent to the internet by this setup.

If a step of the setup fails, the window names the step and the reason, says where the log is, and waits for Enter.
The same text is saved in `d1-lab-net.log` (in the staging folder, or the temp folder if that is not set; each run
overwrites it). When Windows asks for the administrator's own account, that is the administrator's temp folder, which can differ from yours: the window always prints the path. A log file or folder that is a link (junction or symbolic link) is never written to; the window says so. Exit codes: 0 done, 1 not run as administrator, 2 the adapter needs a restart or manual steps, 3 an
error in a step, 4 the server firewall rules had problems (the emulator block and the lab address are in place).
When it replaces the emulator's block rule it creates the new rule first and removes the old one after, so a failure
never leaves the emulator unblocked.

If you start a session before running the setup, Windows may show an "allow public and private networks to
access d1-responder.exe" prompt for a server. Choose **Cancel** (a cancelled prompt leaves a Block rule, which
the setup removes), then press **Set up everything** (or **Set up network**). If you pick Allow instead, the game may
work, but the rule Windows makes belongs to that folder only. The game shows the error "chicken" (connection
to the character servers lost) when the servers' ports are blocked. The Setup window's `network` check lists
a server with no allow rule, or with a block rule, and says to run the network setup again (**Set up network**).

### Undo

Run `tools\ps4_setup\d1-lab-net-remove.cmd` as administrator (right-click, Run as administrator). Do it before you
uninstall or move the folder, and before you play another game that uses the same sites (the setup redirects
names such as `www.bungie.net`, and a Destiny 2 that finds them redirected fails with the error "Nightingale").
It finds the hosts block whichever folder wrote it. It:

- removes the 10.77.0.2 address,
- deletes the Project Tiger lines from the hosts file (every block from `# >>> D1 local redirects` to
  `# <<< D1 local redirects`, including ones written by an older install folder; all other lines stay as they were,
  and a `hosts.d1-backup-<date>` copy is saved next to the file),
- puts the firewall rule back to blocking all outbound traffic for the emulator,
- deletes the firewall group "Project Tiger servers" (the allow rules for the servers).

It does **not** delete the adapter or the emulator's firewall rule. To remove those too:

1. If the undo cannot run (the folder is gone): delete the lines between `# >>> D1 local redirects` and
   `# <<< D1 local redirects` from the hosts file by hand, as administrator, or restore the
   `hosts.d1-backup-<date>` copy.
2. Delete the firewall rule: `Remove-NetFirewallRule -DisplayName "D1 shadPS4 - block outbound"` in an
   administrator PowerShell.
3. Remove the adapter, which the setup may have added for you: in Device Manager, under Network adapters,
   uninstall "Microsoft KM-TEST Loopback Adapter" (it is named "D1 Lab" in the network connections). Or,
   in an administrator PowerShell, find its instance id with
   `Get-PnpDevice | Where-Object { $_.HardwareID -contains '*MSLOOP' }` (it works on any Windows language;
   the name can be translated) and run `pnputil /remove-device "<InstanceId>"`.

## What the launcher changes in the emulator's settings

When a session starts, the release writes these settings into `bin\shadPS4\user\config.json`. It creates
the file if it is missing, and leaves every other setting as it is:

- the local shadNet server on (`127.0.0.1:31313`, web API `http://127.0.0.1:31315`), `connected_to_network`
  on and UPnP off, so the game talks only to the local servers;
- window and internal resolution 1920x1080;
- the Vulkan pipeline cache on.
- in `bin\shadPS4\user\users.json`, user 1000 gets `shadnet_enabled` on, `shadnet_npid` `D1Guardian` and
  `shadnet_password` `d1-local`, so the emulator signs in to the local shadNet server. The password only protects
  the bundled local server on your own PC. Other users and keys stay; a missing file is created with the
  emulator's default users.
- the folders `bin\shadPS4\user\home\1000` to `1003` (with `savedata`, `trophy` and `inputs`) are created if
  `home\1000` is missing. Without them, a fresh emulator first asks a "Save Migration" question (copy, move or do
  nothing with saves from an older shadPS4) and waits for an answer before the game starts, sometimes behind other
  windows. Creating them is the same as answering "Do nothing": saves from another shadPS4 stay where they are.

They are set again at every start, so a different value for one of these that you choose inside the
emulator does not stay. If `config.json` or `users.json` is not valid JSON, the session stops and says so: delete the file
and start again.

## Linux

The Linux tester release (since 0.1.14) ships `Play-Linux.sh` and `d1-launcher.py`, a small launcher over `linux/d1-linux.sh`, which runs the game with a native Linux build of our shadPS4 fork,
either on **This PC** (`run`) or on **our servers** (`hosted`, with your tester key). It is a first version, checked only
statically so far: [linux/README.md](../linux/README.md) has the emulator build steps for Fedora and Ubuntu, the server
programs, the settings and what is not proven yet. Mouse look on Linux needs an emulator build that includes the Linux mouse
change. Report what you find as described in "Reporting a problem", with the output of `d1-linux.sh status`.

## What works and what does not

For the current state see [STATUS.md](STATUS.md) and the [roadmap](../ps4/status/ROADMAP.md). In short:

- **Orbit and the Director** run. You can reach the Director screen.
- **Mission 1 (A Guardian Rises)** runs in part. Expect missing pieces and stops.
- **The Tower** runs on **Our servers**: the session plays a short Mission 1 that completes itself, then on
  **Activity Rewards** hold **CONTINUE** and you go on to Tower North. With **This PC** it is greyed out.
- Nothing else is playable yet. There is no matchmaking and no other players.

The short list of known problems in the current build is [KNOWN-ISSUES.md](KNOWN-ISSUES.md).

Every release zip is checked on the project's own PC before it is published: unzipped to a new folder with a
never-run emulator, the setup checks pass, **Orbit** reaches orbit, **Mission 1** reaches its first area and **the
Tower** plays the short Mission 1 to Activity Rewards (build 0.1.11, 10 December 2026, US dump, on our servers, in a
folder without any network setup; build 0.1.10 also went on to Tower North after a CONTINUE hold). Build 0.1.12
(11 December 2026) was checked the same way for Orbit and Mission 1; its Tower was not re-checked. That PC still has the network
setup of older builds, so a PC with nothing of ours installed is tested only by testers. The status page's other runs used scripts, not this launcher. Expect setup problems as well
as game problems, and report both.

Crashes, stalls and wrong pictures are expected. That is what the report is for.

## Discord status

The emulator can show your session on Discord. The header reads "Playing Project Tiger", the line under it says
"In orbit" or "A Guardian Rises", and a picture goes with it. This needs tester build 0.1.3 or later (a build
without it shows the emulator's own name). It is on by default (`D1_DISCORD=1`); the home screen's footer says
"Discord status on" or "Discord status off". To turn it off, add this line to `launcher.env` and restart the launcher:

```
D1_DISCORD=0
```

Discord's activity sharing (User Settings, Activity Privacy) must be on to see it. The launcher's `README.md` (in
`tools/launcher`) lists the other Discord settings.

## Finding your dump

**Find my game** (the first step of **Set up everything**; also `tools\ps4_setup\d1-tester-setup.ps1 -FindGame -Json`, or `d1-find-game.ps1`) looks for a
folder that holds `eboot.bin`, `sce_sys\param.sfo` and `packages\`, to a depth of about three folders, in this order:
the folder above the unzipped release and the release itself; your Desktop, Downloads and Documents; then the root of every
fixed or removable drive (network and CD drives are never touched). It skips Windows, Program Files, ProgramData,
`$Recycle.Bin`, System Volume Information and AppData, and stops after about 20 seconds. It only reads folder names, each
`param.sfo` and, when the title and update match, the size and SHA-256 of `eboot.bin`; nothing is written, copied or sent.

A base folder and its update folder are listed as one dump (the base). Each dump found is listed with its title id, update and region, and whether it is the supported build. Dumps whose executable is not the supported build,
or of another update, are listed with the reason ([docs/REGIONS.md](REGIONS.md) says how to find out if yours could work).

**Copying your dump from the console.** If you copy it by FTP, set the transfer type to **Binary**. Many FTP programs send `.txt`
files in text mode, which adds a byte to each line break. `sku_config.txt` is a small signed binary file despite its name, and
with one extra byte the game ends itself right after it starts. Other text-like files can be changed the same way. Setup
shows a `sku_config` warning (it never stops **Play**) when that file looks changed; copy it again in Binary mode.

A copy that is not fully decrypted, or is damaged, can close the game a few seconds after it starts (the emulator reports a library
in `sce_module` as "not valid ELF file"). The `modules` check opens every `.prx` and `.sprx` file in the dump's `sce_module` folder
(hidden ones too), reads only its first bytes and applies the same header tests the emulator does; with a base and an update folder, the update's file is used where it has
one, else the base's. Only the libraries the emulator certainly loads from the game folder (the `IsGame` entries of its sysmodule table: libSceFios2, libc,
libSceFace, libSceSmart, libSceHand and the other game-folder libraries) can fail the row: Setup then says how many of how many (and the first name) and asks you to
make a full decrypted copy of your own game again, including the `sce_module` folder. The row also fails when the dump has no `sce_module` folder, or when `libc.prx` or `libSceFios2.prx` is missing from it (the emulator cannot start the game without those two, and Setup names the missing file). A bad header in any other module file is the warning `modules_other`
(the game may still start), a file that could not be read just now (in use, a cloud placeholder) is the warning `modules_unread` and is not held against the dump,
None of the warnings stops **Play**.

A copy without `sce_sys\param.sfo` is not found, whether the game was bought on disc or digitally: the launcher
reads the title and the update from that file. A folder without it is incomplete and cannot be used as it is. We
cannot help with getting the game's data.

## Windows or antivirus warnings

The programs in the release are not code-signed, so Windows and antivirus programs can warn about them or block them.

- **Check the download first.** In PowerShell, in the folder of the ZIP, run `Get-FileHash .\ProjectTiger-tester-<version>.zip`
  and compare the result with `SHA256SUMS.txt` on the same GitHub release. If they differ, delete the ZIP and download
  it again from the release page.
- **"Windows protected your PC" (SmartScreen).** When the hash matches, choose **More info**, then **Run anyway**.
- **Your antivirus removes or blocks a file.** When the hash matches, restore that file in your antivirus program, and send
  us the file's name and the name of the detection. Do not turn the antivirus off.
- **"Access is denied" for `d1-relay.exe`, or Smart App Control blocks a program.** Smart App Control blocks unsigned
  programs and has no exception for a single one. It is under **Windows Security > App & browser control > Smart App
  Control settings**. Turning it off lowers the protection of the whole PC, and some versions of Windows cannot turn it
  on again without a reset. We do not ask you to do that; the alternative is a PC where it is already off.

## Reporting a problem

**Save bug report** (on the home screen and in the Setup window) writes `ProjectTiger-report-<time>.zip` to your Desktop and
opens the folder. It holds the launcher version and `RELEASE.txt` (with the commit), the results of the setup checks, and the
server and launcher logs of your last run (error logs first). `report.txt` opens with a summary (what the launcher did last,
how the emulator ended and, when the emulator's log has one, a plain explanation of a known fatal line, with that log line).
`system.txt` has this PC's facts (Windows, CPU, memory, graphics card and driver, display, folder facts, launcher settings),
`windows-events.txt` has Windows' crash and error records for Destiny's own programs, and the report also holds the launcher's
timeline (`destiny-launcher-events.log`), the two runs before the last one (small files and the end of their emulator log) and
the emulator's live log (`user\log\shad_log.txt`). It never holds your dump, the manifest or ELF, frames or
screenshots, `config.json`, `paths.json` or keys, and your home folder shows as `%USERPROFILE%`. Look through it, then attach it.
The files are read as text before anything is hidden: a UTF-16 log is converted to UTF-8, a file read from its end drops its partial
first line, a URL to a server other than ours is replaced by `(hidden)`, and so are the names of folders and of your PC written in
the encoded forms a URL uses. A file Windows keeps only online (OneDrive and the like) is never opened; the report says it was not
read. The window keeps drawing while the report is gathered.
**Logs folder** and **Data folder** (Setup window) open the last run's folder and your data folder.
**Send report…** (home screen) sends the same redacted report to the project by hand after you read it and press **Send**: it shows the files that go, lets you open the zip first, and gives you a report id to quote if you want it deleted (reports are kept for 90 days, then deleted). In tester releases, redacted crash and run reports are also submitted automatically when a start fails, the game crashes or closes unexpectedly, or a session ends (accepting the tester terms turns this on, with the play trace; the **Automatic reports** switch under **Settings -> Servers** turns just these reports off, and not accepting, or withdrawing there, turns off the play trace and these reports and the game stays playable; withdrawing takes effect from the next Play; a small "Report sent (id)" note on the home screen tells you when one went). If the network is down, saved reports try again at the next start (up to 3 tries).

Open a [tester report](https://github.com/p3n1cillin/project-tiger-source/issues/new?template=tester-report.yml).
Fill in every field. Please attach:

- the **bug report zip** (or, by hand: the **emulator log** of the run and the **launcher log**,
  `%LOCALAPPDATA%\ProjectTiger\destiny-launcher.log`).

Keep the run folder, but never attach or post it. We may ask you for parts of it privately.

**Do not post:**

- anything from your dump: its files, or data extracted from them (screenshots of the running game are fine),
- the manifest or ELF the Setup window wrote,
- account ids, console ids, keys or tokens,
- your IP address, user name or home folder path. Look through logs and remove them first.

Reports with game material are removed.

## Uninstall

1. Run the undo steps above, including the optional ones.
2. Delete the folder you unzipped.
3. Delete the data folders the Setup window named (the prepared game data, and the launcher's
   `%APPDATA%\ProjectTiger` and `%LOCALAPPDATA%\ProjectTiger`).
4. Your dump was never changed. Keep it or delete it.

## Running the repository's checks yourself

This section is for contributors. Every pull request runs the GitHub workflows in [.github/workflows](../.github/workflows); the GitLab standby runs the same jobs from [.gitlab-ci.yml](../.gitlab-ci.yml) on every mirrored push and merge request.
The jobs and what they run:

| Job | Runs | Locally |
|---|---|---|
| `python`, `python-windows` | unit tests of `server`, `scripts`, `tests`, `tools/content_capture` | `python -m pip install -r requirements.txt`, then `python -m unittest discover -s tests -p "test_*.py"` (once per folder) |
| `rust-package-tools`, `rust-package-tools-windows` | package and platform tools, the tracer's synthetic tests | in `ps4/d1-server`: `cargo test --locked -p d1-pkg --bin d1-byte-scan --bin d1-platform --bin d1-pkg-header-audit` |
| `rust-workspace`, `rust-workspace-windows` | the workspace tests (not `d1-pkg`, `d1-live`) | in `ps4/d1-server`: `cargo test --locked --no-fail-fast --workspace --exclude d1-pkg --exclude d1-live`; on Windows `python tools/check.py --rust` (needs `protoc` and `LIBCLANG_PATH`) |
| `script-host` | the mission-script sidecar's Node tests | `D1_TIGER_DIR=<your tiger checkout> node --test` in `tools/script-host` |
| `launcher-ui` | typecheck, tests and build of the React launcher | in `tools/launcher/ui`: `npm ci`, `npm run typecheck`, `npm test`, `npm run build` |
| `inputs` | no game files, keys or files over 5 MB are added | review `git diff --name-only --diff-filter=A origin/main...HEAD` |
| `conventions` | title `area: summary`, no secrets or personal paths, no broken relative links | `python3 .github/scripts/check_pr.py --title "area: summary"` |
| `lint` (hints only) | `ruff`, `rustfmt` and `clippy` findings on the lines you add | `ruff check <files>`, `rustfmt --check --edition 2021 <files>` |
| `workflows` | the pipeline file parses and is consistent | `python -m unittest tests.test_gitlab_ci` (needs `pyyaml`) |

Tests that need game inputs skip in the pipeline; run them with `D1_EBOOT` and `D1_REPO` set, as
[CONTRIBUTING.md](../CONTRIBUTING.md) describes. The `windows` jobs run on a Windows runner with the tools
preinstalled; they fail at the start with a clear message if `protoc` or `LIBCLANG_PATH` is missing.

### Rust checks on a shared machine

The CI test jobs set both `CARGO_PROFILE_DEV_DEBUG=0` and `CARGO_PROFILE_TEST_DEBUG=0` to keep build
artifacts small. This leaves debug assertions enabled. Use the same environment for a series of local
checks if you can do without debugger symbols. Leave both unset when you need source locations in
backtraces. Switching profiles mid-session makes Cargo rebuild dependencies.

When several changes share a checkout, batch their tests in one Cargo invocation, for example
`cargo test --locked -p d1-bap -p d1-responder` from `ps4/d1-server`. Concurrent builds sharing one
target directory wait for its lock. Independent worktrees can build concurrently, but each compiles
its own dependencies. Budget `CARGO_BUILD_JOBS` across the active builds and run the workspace checks
above on the integrated change.

Build jobs and running tests have separate limits. For the workspace test command, CI sets
`TOKIO_WORKER_THREADS=2` because parallel relay tests each create their own multi-threaded runtime.
Use `-- --test-threads=N` to limit the number of tests running at once within each test binary.

## Checking the scripts load (the deploy canary)

`d1-activity-host check-scripts [--activity N|all] [--jobs N] [--budget SECS] [--worlds a,b] [--strict]`
loads every scripted activity's scripts the way a client join does, with no client and no socket, and
so catches a script or fixture break before a tester joins. It reads the same environment as a normal
start (`D1_AH_SCRIPTS=1`, `D1_AH_SCRIPTS_ACTIVITIES`, `D1_AH_WORLDS`, `D1_SCRIPTS_DIR`,
`D1_SCRIPTS_DIR_FOR`, `D1_AH_SCRIPTS_START_PHASE` and the profile's knobs), so run it with the session
environment. Its `hello` is the one a join sends, start phase included.

- `--jobs N` (default 4) runs up to N sidecars at once; the output stays in activity order.
- `--budget SECS` (default 600) is the wall-clock limit for starting sidecars. When it is spent the
  rest print `SKIP <activity> <world>: budget spent`; a sidecar already running still has its own 180 s
  limit, so the run can end up to 180 s after the budget.
- `--worlds a,b,c` checks only activities whose world is listed (a deploy canary passes the worlds
  its diff touched).
- `--strict` makes a skip exit 1.

One line per activity: `ok <activity> <world> <n> scripts`, `FAIL <activity> <world>: <reason>` (a
compile error, a missing world, list or script folder, or a sidecar that stopped or did not answer;
that reason ends with the sidecar's last 5 stderr lines), or `SKIP`. A non-fatal sidecar error prints
`WARN <activity>: <message>` before the activity's line and does not fail it. Then `checked N, failed
M, skipped K`. Exit status: 0 no FAIL (a skip alone does not fail), 1 any FAIL (or any skip with
`--strict`), 2 bad usage or environment.

Each of `d1-responder`, `d1-activity-host`, `shadnet-server` and `d1-oracle` prints
`<binary> <version> <git short commit>[-dirty]` for `--version`. The commit is read at build time;
set `D1_BUILD_COMMIT` to override it when building from a checkout without git history, and it
reads `unknown` when git is absent.

## Sandbox commands for a running mission (lab)

With `D1_SANDBOX=1` (off by default, never in a profile) and `D1_AH_CONTROL_FILE` set, lines written to the
control file change a scripted mission that is running, at once. The host takes the file about four times a
second; write each command on its own line. With the knob off a `sandbox` line is ignored with one warning.

| Line | What it does |
|---|---|
| `sandbox list` | Logs the mission's phases (number and name) and its squad and player trigger names. |
| `sandbox phase N` | Goes to phase N now, as the scripts' own phase start does; the running phase's tasks stop. |
| `sandbox place SQUAD [COUNT]` | Places the squad, optionally with COUNT members (1 or more, at most what the squad row holds, 32767). |
| `sandbox clear SQUAD\|all` | Removes the named squad, or every placed squad. |
| `sandbox kill SQUAD` | Reports the squad going down, as its client does when the party kills it, so the script's waits on it move on. A squad the client can see keeps reporting its own count, which wins. |
| `sandbox trigger NAME` | Fires a player trigger as if the player had crossed it. |
| `sandbox scale X` | Squads placed from now on get their member counts times X (0.25 to 4, rounded, at least 1 where they had members); 1 = off. |

`SQUAD` and `NAME` are the names `list` shows (`PHASE.NAME`); the bare name works when only one row has it.
A bad name or number changes nothing and logs one line (`sandbox: ...`) saying why. These checks run offline in
`cargo test -p d1-activity-host` and `tools/script-host/test/sandbox.test.mjs`; what the client does with the
rows is shown only by a lab run.

Contributor walkthroughs: [turn footage into an enemy order](dev/video-to-enemy-order.md) and [add a native regression test](dev/native-regression-test.md).
