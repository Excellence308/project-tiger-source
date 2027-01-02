# Testing Project Tiger

The original Destiny on PC, from your own copy. **This is an early test, not the complete game.** What works today:
[STATUS.md](STATUS.md). Names used here: [WORDS.md](WORDS.md).

## What you need

- **Your own PS4 dump of Destiny at update 01.33** (build 56578): `eboot.bin`, `sce_sys` and `packages`. We never provide
  game files or help with getting them. US copies (CUSA00219) are confirmed; others work when their executable is the same
  build, which the launcher checks ([REGIONS.md](REGIONS.md)).
- **Windows 10/11 (64-bit), Linux**, or a **Mac with an Apple chip** and macOS 26 or newer.
- A graphics card that runs Vulkan (on a Mac there is nothing to check).

## Play

1. Download the zip for your system from the [newest release](https://github.com/p3n1cillin/project-tiger-source/releases/latest)
   and unzip it to a new folder with a short path.
2. Start it: `Destiny.exe` on Windows, `Play-Linux.sh` on Linux, and on a Mac as [macos/README.md](../macos/README.md) says.
   It looks for your dump and checks it; if it finds none, choose the folder yourself.
3. Press **Play**. At **PRESS X TO PLAY**, press Enter, or Cross or A on a controller.

Launchers up to 0.1.49 ask once for a tester key for Our servers: type `/tester-key` on
[Discord](https://d1reimagined.com/discord) and paste it. This PC needs none.

The launcher updates itself when it starts. Your settings and Guardians stay.

## Where you play

- **Our servers**: everybody plays together in one world. If they are full, the launcher waits for a place.
- **This PC**: the servers run on your own computer, for you alone, with every mod and tool: start any mission, and give yourself items with the item manager. The first start prepares your game data and takes a while.

Your Guardians are kept apart on the two.

## If your dump isn't found or isn't accepted

- **Two folders, base and update:** put them side by side and name them `CUSA00219` and `CUSA00219-UPDATE`.
- **An extra `uroot` folder inside:** move what is in it one level up.
- **No `sce_sys/param.sfo` or `sce_module` folder:** the copy is incomplete and can't be used.
- **The game closes right after it starts:** the copy may be damaged. If you moved it by FTP, copy it again in **Binary** mode.

## Windows or antivirus warnings

Our programs are not code-signed, so Windows can warn about them.

- **Check the download:** `Get-FileHash .\<the zip>` in PowerShell must match `SHA256SUMS.txt` on the release page. If not,
  delete it and download it again.
- **"Windows protected your PC":** choose **More info**, then **Run anyway**.
- **Your antivirus removed a file:** restore that one file and tell us its name. Don't turn the antivirus off.
- **Smart App Control** blocks unsigned programs and has no exceptions. We don't ask you to turn it off.

## Reporting a problem

Crashes and failed starts send a report by themselves if you accepted the tester terms. For anything else:

1. Close the game and press **Send report** in the launcher. You see what goes before it is sent.
2. Post the report id in #bug-reports, one post per bug: what you did, what you expected, what happened, where (mission and
   spot), and where you played.

If sending fails, save the report as a zip and attach that. No Discord? Open a
[tester report](https://github.com/p3n1cillin/project-tiger-source/issues/new?template=tester-report.yml).

Reports never hold your game files or keys, hide your home folder's path, and are deleted after 90 days. **Never post** game files, the
prepared game data, keys, or your internet address. Screenshots of the running game are fine.

Known problems: [KNOWN-ISSUES.md](KNOWN-ISSUES.md).

## Uninstall

Delete the folder you unzipped and, on Windows, `%APPDATA%\ProjectTiger` and `%LOCALAPPDATA%\ProjectTiger`. Your dump was
never changed. Only if you ran the network setup of an old build, undo that first:

## Undoing the old network setup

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

Running the checks or the sandbox commands as a contributor: [CHECKS.md](CHECKS.md).
