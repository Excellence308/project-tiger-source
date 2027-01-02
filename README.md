<p align="center"><img src="branding/logo-256.png" alt="Project Tiger emblem" width="160"></p>

# Project Tiger

**The original Destiny (2014), running on PC, where it was never released.** An independent, open-source preservation project running Destiny 1's final PS4 version on PC, through the shadPS4 emulator or an experimental native version, against its own rebuilt services.

[![Activities that work in game](https://img.shields.io/endpoint?url=https%3A%2F%2Fd1reimagined.com%2Fbadge%2Fmission.json)](https://d1reimagined.com/progress?ref=github)
[![YouTube](https://img.shields.io/endpoint?url=https%3A%2F%2Fd1reimagined.com%2Fbadge%2Fyoutube.json)](https://www.youtube.com/@d1reimagined?sub_confirmation=1)
[![Discord](https://img.shields.io/endpoint?url=https%3A%2F%2Fd1reimagined.com%2Fbadge%2Fdiscord.json)](https://d1reimagined.com/discord?ref=github)
[![CI](https://github.com/p3n1cillin/project-tiger-source/actions/workflows/ci.yml/badge.svg)](https://github.com/p3n1cillin/project-tiger-source/actions/workflows/ci.yml)
[![Good first issues](https://img.shields.io/github/issues/p3n1cillin/project-tiger-source/good%20first%20issue?label=good%20first%20issues)](https://github.com/p3n1cillin/project-tiger-source/labels/good%20first%20issue)

**See** [what works](https://d1reimagined.com/progress?ref=github) and [what is next](https://d1reimagined.com/roadmap?ref=github) · **Play** the [tester build](https://github.com/p3n1cillin/project-tiger-source/releases/latest) with your own copy · **Watch** the [videos](https://www.youtube.com/@d1reimagined) · **Talk** on the [Discord](https://d1reimagined.com/discord?ref=github)

**The complete game is not playable yet.** It is an early test, with tester builds for Windows, Linux and Apple Silicon Macs.

## Play

Download the [newest tester build](https://github.com/p3n1cillin/project-tiger-source/releases/latest), point it at your own PS4 copy (update 01.33) and press **Play**. In the launcher you pick where:

- **Our servers:** everybody plays together in one world.
- **This PC:** the servers run on your own computer, with every mod and tool: start any mission and give yourself items.

The guide is [docs/TESTING.md](docs/TESTING.md). We never provide game files. Extras are [mods](mods/README.md), all off until you switch them on.

**Built on other people's work.** Most of the PS4 work comes from **aknumbers'** [Destiny 1 Preservation Project](https://gitlab.com/aknumbers), and the game runs on the [shadPS4](https://github.com/shadps4-emu/shadPS4) emulator. Everyone whose work this project uses is credited in [CREDITS.md](CREDITS.md).

## Progress to 100%

Every Destiny 1 activity and system has a state in the [coverage register](ps4/status/coverage.tsv):
works in game, partial, offline only, stub or missing. "Partial" includes whole runs where a lab assist
stood in for the player. The charts are generated from the register; [PROGRESS.md](docs/PROGRESS.md)
has all of them with their tables, by activity kind, by system and over time.

[![Progress to 100%: activities and systems by state](docs/progress/overall.svg)](docs/PROGRESS.md)

[![Block map: one square per activity, coloured by state](docs/progress/block-map.svg)](docs/PROGRESS.md)

## Get involved

- **Star the repository:** it costs nothing, and stars are how other Destiny players find the project on GitHub.
- **Everyone is welcome:** anyone who wants to help, including people with their own D1 projects. We'd rather build it together; see [working from a fork or your own project](CONTRIBUTING.md#already-working-in-a-fork-or-your-own-project).
- **Already changed something in a fork?** Open a pull request, even a rough draft: see [sending work from a fork](CONTRIBUTING.md#already-working-in-a-fork-or-your-own-project). New here? [Getting started](docs/GETTING-STARTED.md) takes about 15 minutes.
- **Pick up a task:** [good first issues](https://github.com/p3n1cillin/project-tiger-source/labels/good%20first%20issue) and [help wanted](https://github.com/p3n1cillin/project-tiger-source/labels/help%20wanted). Many need no game files at all, including research, documentation, tests and CI.
- **Follow progress:** the [progress page](https://d1reimagined.com/progress?ref=github), and #dev-updates on the [Discord](https://d1reimagined.com/discord). To hear about new builds here, choose **Watch → Custom → Releases**.
- **Ask first:** the Discord help and ideas forums are the place for questions and early ideas. Issues are for confirmed problems and planned work.
- **Another region's copy?** [docs/REGIONS.md](docs/REGIONS.md) says how to send us its build id.
- **Emulator:** the project's shadPS4 build is in [emulator/](emulator/).

## Scope

The active target is **PlayStation 4 CUSA00219 version 01.33** (internal build 56578, the final PS4 patch) with [the project's shadPS4 build](emulator/).
Earlier work pinned 01.29; its addresses are kept as a reference for locating the same code in 01.33.
The [PS4 source tree](ps4/README.md) now includes the Rust services, protocol
libraries, diagnostic tools, canonical harness and generators from aknumbers'
[Destiny 1 Preservation Project](CREDITS.md#aknumbers-the-destiny-1-preservation-project), with the latest preparation and content-reader fixes.
The retained PlayStation 3 implementation targets version 01.24 with RPCS3.
See [current results and contribution priorities](docs/STATUS.md), [the roadmap](ps4/status/ROADMAP.md)
and [the full-game coverage register](docs/COVERAGE.md), which gives every activity a state. Where it
stands now, on build 56578 (the figures are filled in from the register every day):

- **Story:** <!-- count:story -->42 of 50<!-- /count --> missions and <!-- count:quest -->20 of 26<!-- /count --> quests work in game, most of them finished by testers.
- **Strikes, raids and Prison of Elders:** <!-- count:strike -->11 of 22<!-- /count --> strikes, <!-- count:raid -->2 of 4<!-- /count --> raids and <!-- count:arena -->2 of 9<!-- /count --> arena activities work in game.
- **Guardians:** all three classes can be created and are saved, with levels, Light, reputation, bounties, quests,
  vendors and loot.
- **Playing together (beta):** fireteams, the Crucible and shared areas on Our servers.
- **Without the emulator (experimental):** [native/](native/README.md) runs the game directly on Windows, Linux and
  Apple Silicon Macs.
- **Still open:** King's Fall and Wrath of the Machine from start to finish, the higher Prison of Elders levels, Trials of
  Osiris and the Iron Banner (open on Our servers, not played through yet), and the
  [known issues](https://github.com/p3n1cillin/project-tiger-source/issues?q=is%3Aissue+is%3Aopen+label%3Atester-visible).

The `data/` directory contains material derived from the historical PS3 research snapshot: schemas, logs, update diffs and a checksum manifest. Game packages, executables, firmware, third-party runtimes, account databases, private keys and current runtime captures are not included; supply your own authorised copies and check them against `data/SHA256SUMS.txt`. Use only inputs you are authorised to use. No public service, console, account or third-party system is a testing target.

## Layout

| Directory | Contents |
| --- | --- |
| `server/` | Loopback-only local service stand-ins, persistence and protocol tests |
| `scripts/` | Preparation, owned-run control, diagnostics and scoped audits |
| `missions/` | Original experimental mission and traversal rules |
| `mods/` | Optional mods for the native version, all off by default; see `mods/README.md` |
| `patches/` | Scoped source increments for a separately obtained RPCS3 tree |
| `tools/content_capture/` | Optional private evidence capture and durable handoff tools |
| `tools/ps4_setup/` | Original preparation helpers and narrow patches for the PS4 runtime |
| `tools/launcher/` | `Destiny.exe`: the one-click Windows launcher and its Settings window, over the scripts in `tools/ps4_setup/` |
| `tests/` | Additional regression cases |
| `ps4/` | Active Rust preservation services, tools, research docs and canonical harness |
| `native/` | d1native: runs the game natively without the emulator (Linux, Windows and Apple Silicon Macs). Work in progress, see `native/README.md` |
| `docs/` | Guides, current status and the full-game coverage register; [WORDS.md](docs/WORDS.md) has the names we use everywhere |
| `notes/` | Imported PS3/PS4 research journals and historical evidence |
| `website/` | The website (d1reimagined.com) and the Discord bot: a Cloudflare Worker, its pages and tests; see `website/README.md` |
| `data/` | Derived PS3 schemas, logs, update diffs and checksum manifest (no game files) |

## Development

You need Python 3.14 and a Rust toolchain; PowerShell 7 for the Windows helpers. The checks CI runs, none
of which need game files:

```sh
python -m venv .venv && . .venv/bin/activate      # Windows: .venv\Scripts\activate
python -m pip install -r requirements.txt
for d in server scripts tests tools/content_capture; do python -m unittest discover -s $d -p 'test_*.py'; done
cd ps4/d1-server && cargo test --workspace --exclude d1-oracle --exclude d1-activity-host
```

With your own inputs, `D1_EBOOT=<eboot.elf> D1_REPO=<repo root> cargo test --workspace` also runs the
tests that need the game executable; they skip without it. Set `D1_LOCAL`, `D1_RPCS3` and `D1_USRDIR` to
your own runtime locations for the PS3 helpers; the ignored `local/` directory is for private inputs and
generated state. Inspect native launch and input tools before running them, and never stop unrelated
emulator or service processes. Missing inputs, skips and blocked native acceptance must stay explicit:
passing checks do not mean the game is playable.

## Contributing

Working on missions? Start with the [mission sandbox](docs/SANDBOX.md): it runs them without the game.

Read [CONTRIBUTING.md](CONTRIBUTING.md). In short: a focused pull request titled `area: summary`, with what
you ran and what you saw. CI checks it, a maintainer reviews it, and once approved and green it merges
automatically. Labels show where it stands. Never attach game files, raw private traces, keys, credentials
or personal information. Community rules are in [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md), and security
reports go privately via [SECURITY.md](SECURITY.md).

## Licence and third-party rights

The project is licensed under the GNU General Public License, not the AGPL; [LICENSE](LICENSE) holds the GPL version 2 text. Each file's SPDX header gives its terms:

- **The emulator** (`emulator/`, a fork of shadPS4) is **GPL-2.0-or-later**, with its own licence texts in
  [emulator/LICENSES](emulator/LICENSES) and file-by-file statements in [emulator/REUSE.toml](emulator/REUSE.toml).
- **The PS4 route** (`ps4/`, `tools/`, `lab/`, `tests/`) is **GPL-2.0-or-later**. The "or later" is required, not optional: the PS4 servers build on shadPS4's GPL-2.0-or-later shadNet schema and link Apache-2.0 crates (prost, ring and others), which GPLv3 can combine with and GPL-2.0-only cannot ([licensing](ps4/design/licensing.md)).
- **The retained PS3 route** (the RPCS3 patches and the original PS3 files without their own notice) is **GPL-2.0-only**, as RPCS3 is.

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and [CREDITS.md](CREDITS.md) for whose work is used. Preserve upstream copyright and licence notices when applying patches. Source licensing does not cover Destiny assets, executables, firmware, trademarks or third-party binaries. Imported `data/` payloads retain their original ownership and are not relicensed by the project source licence.

Project Tiger is not affiliated with or endorsed by Bungie, Sony Interactive Entertainment, or RPCS3. Destiny and associated names and assets belong to their respective rights holders. There is no warranty, compatibility promise, legal immunity or announced playable release.
