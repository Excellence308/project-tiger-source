# Players' PCs take over when Our servers are down

Part of normal play on Our servers: nothing to choose, no code, no second start. The game only ever talks to ports of its own PC, which
`d1-relay client` holds open. When Our servers are gone, the clients agree on the strongest PC, that one starts the game servers, and every
client connects there instead. The game sees a lost connection and signs in again. It is never started again, and everybody keeps their
player number, name, account ids and Guardian.

The switch is on our side (`D1R_TAKEOVER_FILE`, `ps4/hosting/README.md`): without that file
clients are told of nobody, and nobody takes over. A player's own switch is the one for direct connections (`D1_LAUNCHER_DIRECT=0`).

## How it works (`ps4/d1-server/crates/d1-relay/src/takeover.rs`)

- **Ready all the time.** While Our servers are up, the relay server tells the clients of the shared set who plays there (player number, key
  of their client, name, account ids, score), and gives each client a copy of its own player's Guardian, at most once a minute and only when it
  changed. Every player keeps an encrypted connection (iroh) to the two strongest PCs, and those two to everybody. Where no direct path
  exists, iroh's relays carry it, so nobody falls out. While nobody else plays, nothing is opened.
- **The score.** Free memory in GB (32 at most) times ten, plus what the PC hashes in 50 ms on all its cores (100 at most). A quarter of it on
  battery. 0, never a host: under 6 GB free, no game servers in the install, game data not prepared for This PC yet (the session then
  prepares it in the background, for the next one), or a Mac. Measured once, when the client starts. The key breaks ties.
  The server passes the scores on, so everybody has the same order before an outage. Upload and round trip are not in it.
- **Who belongs here.** Everybody this player was ever in the shared set with (`company.json`, the last 64), not only who was there at the end.
  Nobody else is asked or let in. While Our servers are up, only those there now are connected.
- **Moved?** With the fourth failed try in a row, and then at most every three minutes, the client asks the website where Our servers are
  (`D1_LAUNCHER_RELAY_API`, from the launcher) and goes there if that is another address and it answers. So it comes before anybody takes over. No
  answer changes nothing, and an address the player set by hand stays.
- **First the session itself is kept.** When the connection breaks or falls silent for two seconds, the client takes the same session to a new
  connection, and the game notices nothing. That is tried for 40 seconds, or for 5 when something answers that Our servers aren't there. Only then
  the session is over and what follows begins.
- **Gone** means four failed tries in a row over at least 8 seconds, and not before the time an announced update is over. Who still
  reaches Our servers says so to the others, and then nobody takes over.
- **One host.** Each PC votes for the best it sees; one hosts only with the votes of all it sees, after they stayed the same for 6 seconds
  (18 when it sees nobody). Two groups that can't see each other can each have a host; when they meet, the lesser one ends, unless somebody
  else plays on it. When the host goes, the same vote picks the next.
- **In again by itself.** The game shows its error box and then the title. d1native makes the two presses itself (`native/src/d1again.c`), only
  after a lost connection and only once the relay client has somewhere to go (its file `moved`). In the emulator the player presses. A host's servers go on with the Guardian
  played last; back on Our servers the player chooses one, as at every sign-in.
- **Back.** Three good tries in a row, then each client connects to Our servers first and leaves the host only after they said yes, and only
  in orbit or the Tower, as the host's activity host says; not known counts as no. The host goes last.
- **A start while Our servers are down** is the same: the client asks everybody it knows, and the first PC that can hosts.
- **Nobody can host.** The client goes on trying Our servers and looking for a host, for as long as it takes; before the game has started the
  launcher shows one line about it, and the game starts by itself. So it is for somebody who never played on Our servers with anybody.

## What is kept, and what is not

An outage ends the activity that runs: where enemies stand and what a match scored is in the memory of the servers that are gone. A raid
begins again at the encounter it had reached (the activity host's own checkpoints go along). A mission begins from its start, or with `goes-on.on`
where it was ([the mission goes on](the-mission-goes-on.md)). What is
earned on a player's PC is not brought back to Our servers now.

Bringing it back, designed and not built: a client sends its own player's record with the revision of the copy it came from. Only for
the key that signs in, only when our record still has that revision, only through the responder's own reader, after a backup, and only with a
switch on our side. It can't be made honest: the record comes from a PC its owner controls, so a cheater could give themselves any item, level or
currency the reader takes. Limits would be needed first (what can be earned in the time the outage took), or only experience and quest steps.

The game shows one line while it plays on a player's PC, which says so; the launchers hand it on within a minute.

## Who could do what

- A PC's own secret and the install id never go to another player's PC; the connection's own key says who it is. None of our keys are on players' PCs:
  a host makes a certificate for the day, as This PC does.
- A host lets in only the players Our servers named to it, now or earlier (also one whose key Our servers have refused since), and only to the ports of the relay's list, on its own loopback. A joiner's Guardian must be
  JSON of 16 MB at most with their own account id, and never replaces one they played on already.
- Hosts can cheat with what happens on their servers, and the games of the others talk to those servers. They can't name new players, and the
  item manager is not taken from them.
- Players who are connected directly can see each other's internet address.

## Proven

`ps4/d1-server/crates/d1-relay/take-over-test.py`, real `d1-relay` programs over the internet: three players with a running game; Our servers are
killed; the strongest hosts and the others arrive with their numbers, ids and Guardians; that PC is killed, the next one takes over; Our servers
come back and everybody returns, but nobody out of a strike. No game and no client is started again. A PC whose servers don't start gets back
to Our servers too. Then a cold start: Our servers down and nobody there, one player who can't host waits, then somebody who had left before the
others last played comes and hosts for both; a stranger waits until Our servers are back. `.github/workflows/take-over.yml` runs it on Linux and
on Windows, where the host's servers are started by the release's own script, with stand-ins for the game and the three server programs.

With the real game (d1native on Linux, one player, the real game servers standing in for Our servers; 1 January 2027): all of them killed in orbit and
in a strike. 33 to 41 s later this PC's own were up (17 to 20 s of it their start), after 68 to 73 s the same Guardian was in orbit, with no key touched.
Our servers back: in orbit the game went there after 13 s; in a strike it stayed, and went 3 s after orbit. With servers that fail to start, the game waited
and signed in to Our servers once they were back.

## Open

**Back into a mission by itself.** Where it goes on is known ([the mission goes on](the-mission-goes-on.md)), but the server can't send a
Guardian from orbit into a mission: `handoff` only writes down the next one, and the game goes there by itself only when the one before is complete.

Not seen with the real game: a second player who joins, the emulator, a raid checkpoint that went along, the line in the game, hosting on Windows
with the real servers. Only real homes can show: how often two routers let a direct path through (else iroh's relays carry it, slower), what security
programs and the Windows firewall say, and whether a home's upload is enough for more than a few. Somebody who was away when the host last played on
Our servers has no raid checkpoint there. The memory limit is a guess: the lab's 12 GB PC had 6.3 to 7.4 GB free beside the game.
