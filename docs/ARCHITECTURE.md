# How Project Tiger fits together

Two places to play, one set of server programs, one set of rules for both.

| | **Our servers** | **This PC** |
| --- | --- | --- |
| Who is there | everybody | you |
| Where the servers run | a machine we run | your own PC |
| Guardians | kept by us | kept on your PC, separate |
| Mods | those that give nobody an advantage | all |
| TIM (move, equip, lock) | yes | yes |
| Item manager (gives items), tester tools | no | yes |
| Needs the internet | yes | no |

There are no keys, codes or server lists. The launcher has these two choices and **Play**. A Project Tiger account (a name and a password) is there for
who wants their Guardian on a second PC; nobody is asked for one. Windows, Linux and Mac work the same, and
where one can't do something yet, the launcher says so.

```mermaid
flowchart LR
    subgraph PC["A player's PC"]
        L[Launcher] --> G[Game + mods]
        G --> C[Relay client]
        S1["Server programs<br/>(This PC, or hosting in an outage)"]
    end
    W["Website<br/>who you are, where to connect, status"]
    subgraph M["Our servers: one world"]
        R[Relay] --> S2[Server programs]
        S2 --> D[(Guardians)]
    end
    B["Standby<br/>copy of the Guardians"]
    L -- "asks at every start" --> W
    C -- "This PC" --> S1
    C -- "Our servers" --> R
    C <-. "straight to the players you are with" .-> P[Other players' PCs]
    D -- "copied all the time" --> B
```

## Rules everything follows

1. **One build.** Our servers, This PC and a PC that hosts in an outage run the same programs with the same scripts. What differs is settings,
   never a second version of the code. A mission fixed once is fixed in all three.
2. **The game only talks to its own PC.** The relay client decides where that goes. Servers can move, fail or change without the game being
   started again and without a new launcher.
3. **The address is looked up, never built in.** The launcher asks the website at each start.
4. **A Guardian has one home.** Only one machine may write it. Nothing made on This PC, or on a player's PC in an outage, goes into Our servers.
5. **The server decides what is allowed.** A switch in the launcher or a mod is a convenience. Giving items is refused by Our servers
   themselves, and mods that change play are refused by the mod runtime.
6. **Everything important is automatic.** If a player would have to choose, type or approve something to keep playing, the design is wrong.
7. **One source.** Names, mission status and mods are written down once in this repository, and the site, Discord and launcher are made from it.

## When something fails

Each step takes over from the one before it. The player sees one line of text at most.

| What fails | What happens | What can be lost |
| --- | --- | --- |
| The direct path between two players | the same data goes through our relay, which always carries it too | nothing |
| One server program | it is started again, and the games sign in again | the activity that was running; with `goes-on.on` a mission [goes on](the-mission-goes-on.md) |
| The machine | the strongest PC of the players hosts until ours is back ([how](players-pcs-take-over.md)) | the activity (with `goes-on.on` a mission goes on), and what is earned meanwhile |
| The machine, for longer | the standby takes over Our servers with the copied Guardians | the last minute before it failed |
| The website | who plays goes on playing, and the last known address is used | nothing |
| The internet | This PC works without it | nothing |

**Two machines must never both be Our servers.** The website keeps one record: which machine it is, and a number that goes up with each change.
The machine in charge renews it. The standby takes it only when the record has run out *and* it can't reach the machine itself. A machine that
comes back and finds a higher number does not open: it keeps its Guardians aside and becomes the standby. If only the website is gone, nothing changes hands.

## Growing

A **world** is one relay, one set of server programs and the players in it, 32 at most. One world is enough for now, and one is what we run:
players in different worlds can't meet, so a second one too early makes the game emptier.

| When | Then |
| --- | --- |
| a world is often above 24 players | a second world on the same machine |
| the machine is above 60 % of its processor or memory at busy times | a bigger one, or a second machine |
| many players far away have slow connections, and enough of them to fill a world | a machine in that region |

A world has a name from the start, in the record and in the address the website gives out, so adding one changes no launcher. With more than one,
the website picks: where your friends are, else the fullest one with room near you. The Guardians then stay in one place, and a world borrows
one while it is played.

*Built: one world, direct paths, players' PCs taking over. Being built: the two-choice launcher, no keys, setting up a machine with one command,
the standby. Designed only: more than one world.*

## How a run fits together

Destiny was built to talk to Bungie's servers, so on its own it stops at the title screen. This
project runs the original PS4 game (CUSA00219, executable build 56578) in an emulator and points it
at servers we wrote. Each one answers what the client asks, the way Bungie's did. Terms in *italics*
are explained in the [glossary](GLOSSARY.md).

```mermaid
flowchart LR
    subgraph PC["Your PC (a contained network)"]
        G["Destiny 1, build 56578<br/>in shadPS4 (d1 branch)"]
        N["shadnet-server<br/>PSN replacement"]
        R["d1-responder<br/>sign-on, BAP, investment"]
        A["d1-activity-host<br/>missions and worlds"]
        O["d1-oracle<br/>the client's own encoders"]
        H["run harness<br/>launch, replay, capture"]
    end
    G -- "NP identity" --> N
    G -- "TLS: sign-on, BAP (Demonware)" --> R
    G -- "activity-host protocol (udt messages)" --> A
    A -- "encode sensor lists" --> O
    R -- "encode profile pushes" --> O
    H -- "pad input, control file" --> G
    H -- "control file" --> A
```

### The pieces

| Piece | What it does | Where |
| --- | --- | --- |
| **The emulator** | Runs the game. The project's fork of shadPS4 adds fixes Destiny needs (texture cache, colour LUT, 60 Hz, PC mouse and keyboard). | [emulator/](../emulator/) |
| **shadnet-server** | The *shadNet* server: the PSN replacement that gives the console an online identity. | [`crates/shadnet-server`](../ps4/d1-server/crates/shadnet-server), protocol in [`proto/`](../ps4/d1-server/proto) |
| **d1-responder** | Answers every endpoint the client calls: the PSN OAuth exchange and Bungie sign-on over TLS, and *BAP*, Bungie's service protocol (accounts, characters, *investment*: inventory, vendors, equipping). It logs every request, so a missing answer shows up in the log. | [`crates/d1-responder`](../ps4/d1-server/crates/d1-responder), wire format in [`crates/d1-bap`](../ps4/d1-server/crates/d1-bap) |
| **d1-activity-host** | Plays the part of Bungie's *activity host*, which runs a mission. It tells the client which world to load, then serves *sensor lists* (what exists and in what state) and steps the mission forward as the client reports back. | [`crates/d1-activity-host`](../ps4/d1-server/crates/d1-activity-host) |
| **d1-oracle** | Runs the client's own *RSAT* encoders offline (under the Unicorn CPU emulator), so what we send is byte-for-byte what the game would produce. The host and responder call it to build payloads. It needs your own copy of the executable. | [`crates/d1-oracle`](../ps4/d1-server/crates/d1-oracle) |
| **Run harness** | Starts the emulator and servers on a contained network, records evidence, and can play the first mission with nobody at the pad. | [`tools/ps4_setup`](../tools/ps4_setup) (`d1-agr-run.ps1`, `Start-D1ContainedBoot.ps1`), [`lab/tower-route`](../lab/tower-route/README.md) |
| **Analysis tools** | Package readers, static analysis of the executable, live-memory readers. | `d1-pkg`, `d1-eboot`, `d1-live`, `d1-scope`, [`tools/`](../tools) |

### How a mission is served

1. **Sign-on and characters.** The client signs on through the responder and asks for its account,
   characters and inventory. The answers are RSAT objects, delivered as *QueueZ* families
   ([`notes/investment-services.md`](../notes/investment-services.md)).
2. **The activity.** Launching A Guardian Rises (activity index 164) connects the client to the activity
   host. The host's *world table* says which world that is (`act_cosmo_m0_highway`) and how it starts
   ([`ps4/fixtures/56578/mission`](../ps4/fixtures/56578/mission)).
3. **Sensor lists.** The world is full of *sensors*: squads, triggers, doors, objectives. A sensor list
   names each one as `GROUP KIND INDEX has_a has_b [TAG HEX]`, and the last two fields give its state.
   For example:
   - a *squad* (kind `0x1`) with state `0x8080071E` has members to spawn;
   - a *trigger* (kind `0x1D`) with state `0x80800463` is armed.
4. **The schedule.** A *mission step* schedule
   ([`agr-steps-divide.txt`](../ps4/fixtures/56578/mission/agr-steps-divide.txt)) says which list to serve
   next and when. A step can wait for time, an *incident*, a *slice set*, a player *trigger*, or a squad
   cohort being cleared (`StepWhen` in
   [`state.rs`](../ps4/d1-server/crates/d1-activity-host/src/state.rs)).
5. **The client reports back** with *udt* messages:
   - incidents (udt 18, e.g. a cinematic stopped, or a trigger crossed);
   - the current slice set (udt 21);
   - squad sense updates (udt 6), which show who is alive.

   Those reports move the schedule on.
6. **Control.** While a run is going, the harness can hand the host a new list or incident through a
   control file (`D1_AH_CONTROL_FILE`). That is how the unattended route serves waves of Fallen.
   With `D1_AH_STATUS_FILE=<path>` the host also writes a small JSON file (objectives, triggers,
   interactables, cinematics, squads, phase, lifetime, last incident) that the lab bot reads; off when unset.
   With `D1_DISCORD_STATUS_FILE=<path>` the responder (sign-on, orbit) and the host (the activity it serves)
   write a small JSON status (details, state, image keys, start, updated) that the emulator's Discord presence reads;
   the launcher sets it to `${RUN}/discord-status.json`. Off when unset. On hosted servers the host answers the
   relay server instead (`D1_DISCORD_STATUS_QUERY=1`), and the relay client writes the file on the player's PC.
   Wording and pictures (`branding/status/`) are in `crates/d1-status`.

What a run looked like, step by step, is in the dated [notes](../notes/README.md). The newest notes
are the most accurate.

### Tests and inputs

- **No game files needed** for most tests:
  - the Python suites in `server/`, `scripts/`, `tests/` and `tools/content_capture/`;
  - the Rust workspace in `ps4/d1-server`.

  [`tools/check.py`](../tools/check.py) runs what CI runs.
- **Your own inputs needed** for the tests that use the executable (`D1_EBOOT`) and for anything native.
  Those tests skip without their inputs, in CI as on your machine. Unit tests never prove in-game
  behaviour; a run does.
