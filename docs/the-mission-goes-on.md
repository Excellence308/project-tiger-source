# The mission goes on

When the servers die in the middle of a strike, the strike is not lost: another activity host goes on with it where it was, for the same
players. First of all our own after a restart; during an outage the one on the player's PC that took over
([players' PCs take over](players-pcs-take-over.md)). Off unless `D1_AH_GOES_ON` names a folder: `goes-on.on` for Our servers
(`ps4/hosting/README.md`), which the players' PCs then follow.

## What a running mission is

The scripts of a mission run as threads that can't be copied out of their process. But they are deterministic: the same seed and the same
lines in give the same rows out (`tools/script-host/PROTOCOL.md`). So the smallest complete state of a run is **what its scripts were told**,
and not a picture of what they made of it. A new host tells a new script process the same again, as fast as it can, and has the phase, every
timer with its remaining time, objectives, variables, squads, doors and devices.

Beside that the host knows a little the scripts don't (`World` in `goes_on.rs`): who plays and where each of them last was, who of a squad has
fallen, named enemies who are dead, the score. That goes into the same record as changes only.

One run is one file of JSON lines, only ever appended to: the start (activity, seed, week, phase), then `{"ticks":[FROM,TO]}`, the messages between
them, `{"world":{...}}` with what changed. A write that was cut off costs the last line, a second at most. `ps4/d1-server/crates/d1-activity-host/src/goes_on.rs`
keeps it, `script_bridge/going_on.rs` goes on with it.

Periodic pictures with a tail were the alternative: they would need every script wait written down and restored by hand, in every script runtime
change again. The record needs nothing of the scripts. Its price is time: the replay grows with the mission.

## Going on

1. A player joins an activity. If the newest record of it names them, and its host is gone, the run is theirs (`take_up`). A strike playlist gives the
   strike they were cut off from, not another.
2. A new script process gets the record. What it says goes into the row table; nothing of it reaches a game, and nobody is paid twice.
3. The fallen are taken off their squads, and the clock waits for the players.
4. They join as late joiners do (the whole list with the values of now), each in the area and at the spawn point of their own last one.
5. The same file is written on, so that the next outage finds it too.

If anything is wrong with the record (other scripts that end in another phase, a file that can't be read, more than a minute), the mission begins
at the phase it was in, as the activity host can start any.

Not gone on with: a run everybody had left before (20 s), one older than 30 minutes, raids (they have their own checkpoints), patrols and
the Crucible.

## On a player's PC

The relay gives every client the record of the mission its own player is in, once a second what it grew by (`Frame::Run`), and only while
`D1R_TAKEOVER_FILE` exists. The PC that takes over has its own player's, and gets the others' with their Guardians when they come in. So whoever of a fireteam
comes first brings the mission along, also to a host who was in another.

In it is what every game in that mission is told anyway: the players' ids, where they are, who died, the score. No key, no save, no name, and nothing of
another activity. The host reads it as data: each line has to be one of the known messages, at most 4 MB, twelve players and six hours of ticks, and only
a mission its bringer is in. Somebody who changes their copy gets a changed mission on a player's PC, where a host can cheat anyway.

## Back on Our servers

Nothing flows back from a player's PC. When Our servers return, they have their own record up to the cut and go on from there, for up to 30 minutes; what
was played on a PC in between is not in it.

Should they ever go on from a PC's progress, this would be the least that can be checked: the record up to the cut is ours already, so a PC would only
send the lines after it, with the hash of our last line. Our server signs that hash while it runs (one signature each second, over activity,
seed, last tick and hash), which shows that the lines continue a run of ours. Whether the lines are true can't be shown: a kill is whatever
the PC says it was. So it stays as it is.

## Measured

- Record: 41 bytes a second for a synthetic player who clears a strike; with the real game 130 bytes a second in the first minute of one and 36 over
  eleven. That is also what goes to each player's PC. A large fight with six players was not measured.
- Replay: about 1.3 ms a tick on a desktop processor and 3.5 ms on the lab's PC beside the game, so half an hour of a strike takes 25 to 60 s, and 6 s
  more for the scripts to load. Most of it is the script runtime's own work on objectives and influence. Starting it with the host, before anybody
  is back, would hide it.

## Proven

`a_strike_goes_on_after_its_host_is_killed` (`going_on.rs`; needs the script runtime and the worlds' exports, else it is skipped and says so): a strike's real scripts
with a synthetic player, five minutes in the host is gone and its record cut off in the middle of a line. Another host goes on, and every row of its
world is compared with the uninterrupted run's, tick by tick for five more minutes. Then twice more, with one fallen of a squad and with all of it, and with a
record that ends elsewhere than it says. `take-over-test.py`: who is in a mission has its record, the PC that takes over gets it, and so does the next one.

With the real game (d1native on Linux, one player, 2 January 2027; `strike_oath`):

- The activity host alone killed (kill -9) eight minutes in, in the second phase, and another build of it started a second later. The game came back by
  itself, 48 s after the kill (24 s of it the replay, 32 s without a record), to the place it stood, in the same phase; the two snipers who had
  fallen stayed down, the others stood.
- Responder and activity host killed in the third phase. The game signed in again and was in orbit; the strike launched again from there went on in the
  third phase, replayed while the ship flew. That took the player's hand, as Our servers' going always does.

The phases were reached with the sandbox, not played, and the player stood at the start of the strike: another area's spawn point was not seen with the game, nor
a fireteam, the relay's copy on a player's PC with the real servers, or Windows.

## Limits

- An enemy's or boss's health is the games', not the server's: who was wounded comes back whole. Destroyed scenery does, too.
- A fireteam that is launched into two instances by its games has one of them go on, the other begins anew.
- Whoever is in the mission gets back there when their game launches it again: by itself when only the activity host went away, by the player's
  hand when the whole sign-in was lost.
