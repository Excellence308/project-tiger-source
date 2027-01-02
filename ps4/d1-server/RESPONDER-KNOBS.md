# d1-responder environment knobs

Generated from `KNOBS` and `rewards::KNOBS` in `d1-responder`. Regenerate with:

```sh
cargo run --manifest-path ps4/d1-server/Cargo.toml --bin d1-responder -- --knobs
```

| Knob | Default | Meaning |
|---|---|---|
| `D1_RESPONDER_LOG_TIME` | `0` | 1 = prefix every log line with the UTC time |
| `D1_MM_LIVE_REPLIES` | `0` | 1 = answer matchmaking searches (no sessions found) and advertisements (an id) as the live services did |
| `D1_BAP_DUMP_DIR` | `<unset>` | write every decrypted inbound BAP body, whole, to this directory |
| `D1_BAP_FIFO` | `1` | ⭐ correlation table ON. 0 = legacy immediate-write (reproduces the Weasel) |
| `D1_BAP_DEADLINE_MS` | `2000` | ⭐ R2: synthesise a 500 for a head older than this. [U] guess |
| `D1_BAP_TICK_MS` | `250` | ⭐ how often to check the deadline with no inbound frame |
| `D1_AH_MANAGER` | `1` | ⭐ answer BAP msg 6 with msg 7 (hands the client an activity-host id) |
| `D1_AH_HOST_TOKEN` | `0xD100000000000A01` | ⭐ msg 7 host_token. MUST be non-zero or 0x594320 issues nothing |
| `D1_AH_HOST_TEXT` | `<D1_AH_IP>:<D1_AH_PORT>` | ⭐ msg 7 host_text, 128B NUL-padded. Contents are [U] |
| `D1_AH_PROXY` | `1` | ⭐ answer BAP msg 16 with msg 17 (resolves the AH id to an address) |
| `D1_AH_IP` | `<D1_BAP_IP>` | ⭐ address msg 17 resolves to |
| `D1_AH_PORT` | `<D1_BAP_PORT>` | ⭐ port msg 17 resolves to; defaults to the primary BAP port |
| `D1_AH_ENDIAN` | `be` | ⛔ msg 17 byte order. `le` REPRODUCES A FAILED RUN - see the note at the send site |
| `D1_MM_CONFIG` | `1` | ⭐ answer BAP msg 42 with msg 43 (matchmaking configuration, f4 present) |
| `D1_AH_PUSH_100` | `0` | ⭐ send the msg 100 push. ✅ UNBLOCKED - header class 6 is 32 bytes |
| `D1_AH_PUSH_102` | `0` | ⭐ attempt the msg 102 push. Refused: 102 is not on the accept-set |
| `D1_AH_RECIPIENT` | `<D1_ACCOUNT_SOID>` | ⭐ msg 100 recipient_id. A wrong value is a SILENT drop |
| `D1_AH_UDT` | `10` | ⭐ msg 100 user_defined_type |
| `D1_AH_PAYLOAD` | `<empty>` | ⭐ msg 100 payload, hex |
| `D1_AH_LOG_TEXT` | `d1-responder` | ⭐ msg 102 text |
| `D1_SIGNON_HEX` | `<unset>` | raw /SignOn response body override |
| `D1_SIGNON_TYPESWEEP` | `<unset>` | sweep response_type across retries |
| `D1_SIGNON_SILO` | `12345` | signon f5 silo_id |
| `D1_SIGNON_ENV` | `live` | signon f13 environment |
| `D1_BAP_IP` | `10.77.0.2` | signon f2.6 - where the client dials BAP (LITTLE-endian packed) |
| `D1_BAP_PORT` | `3075` | signon f2.7 - NOT 3074, the guest binds that itself |
| `D1_CLIENT_IP` | `10.77.0.2` | signon f14 client_external_ip (BIG-endian packed) |
| `D1_MANIFEST_URL` | `http://cdn.deadorbit.net/manifest.bin` | signon f4.3 engine-config key 100 |
| `D1_MANIFEST_FILE` | `<unset>` | ⚠ UNSET SERVES A 2-BYTE MANIFEST - 0 packages, dies in bap_signin |
| `D1_MANIFEST_HEX` | `<unset>` | manifest body override |
| `D1_UPLOAD_DIR` | `/tmp/d1-uploads` | where guest crash uploads land |
| `D1_BAP_REPLY_HEX` | `<unset>` | raw unsecured BAP reply (probe escape hatch) |
| `D1_BAP_SHELLO` | `<unset>` | answer channel-startup with a secure hello instead |
| `D1_BAP_SEQ` | `<hello seq + 1>` | secure-hello response sequence |
| `D1_SUB_ACK` | `1` | answer 0x000C. echo = ACK + echoed body. ⚠ 0 is a 500 at the deadline under FIFO, not silence |
| `D1_ANSWER_FAMILIES` | `<unset>` | families to answer with a body on their subscription, e.g. 0,2 |
| `D1_INSPECT_CHARACTER` | `<unset>` | 1 = answer the family-1 subscription the client opens on Inspect with that player's character (root + character object); a player not signed on gets the ACK only. Needs D1_EBOOT, D1_MP and the player store. Unset/0 = ACK only, as before |
| `D1_ROSTER_DIR` | `<unset>` | ⭐ family-2 roster fixtures from `d1-oracle roster build` (f<fam>t<type>-<key>.bin). Default OFF; FAMILY 2 ONLY - a family-0 object substitutes the rich fill and BLANKS the plate |
| `D1_RESEND_FAMILIES` | `<unset>` | ⛔ re-send family answers as BASELINES - at state 3 that PURGES to the keep-list (0x56B2D0). Use D1_FAMILY4_INVALIDATE for family 4 |
| `D1_ACK_PROFILE_SETUP` | `1` | answer 0x0015 (UPO) and 0x0020 (user message). ⚠ 0 becomes a 500 under FIFO |
| `D1_CFG_COOKIE` | `0` | 0x0013 client_config cookie |
| `D1_INACTIVITY_MS` | `<unset>` | 56578 signon: the idle limit in ms outside social places (engine-config keys 1020, 1021 and 0x60CF7F, client defaults 900000 = 15 min and twice 300000 = 5 min) |
| `D1_SOCIAL_INACTIVITY_MS` | `<unset>` | 56578 signon: the social idle limit in ms (engine-config key 1022, client default 3600000 = 60 min) |
| `D1_CFG_SOCIAL_MM_ID` | `0` | 0x0013 social_matchmaking_id |
| `D1_AIDT` | `<unset>` | online id for platform_to_investment_response |
| `D1_INV_STATUS` | `200` | ⚠ ignored when D1_BAP_FIFO=1 - drain writes 200 |
| `D1_INV_PAD` | `0` | zero bytes of argument bitstream to append |
| `D1_INV_SILENT` | `<unset>` | ⚠ violates R2 by construction; under FIFO these become a 500, not silence |
| `D1_503_SOID` | `<unset>` | answer 503 with the account SOID per its own schema |
| `D1_503_RAW` | `<unset>` | exact 503 argument bitstream, hex |
| `D1_503_FIELDS` | `<unset>` | 503 field probe, value:bits pairs |
| `D1_205_RAW` | `<unset>` | ⭐ 205 body override - MUST agree with D1_503_RAW on the shared 0x80801941 |
| `D1_ACTIVITY_FOLLOW_FILE` | `<unset>` | write each kind-4 matchmaking request's activity hash here (read by the Activity Host) |
| `D1_UNLOCK_CLOCK` | `<unset>` | ⭐ the unlock schedule clock in 0x80801941 field [1] on BOTH 503 and 205: `now` = the present Unix seconds each time, which the ammo syntheses' cooldown needs too; a decimal integer = that Unix-seconds value; unset/empty/0 = off (bodies as before). Dated flags (435 TTK, 128 VoG) apply only when the clock is sent. Not applied to D1_503_RAW/D1_205_RAW |
| `D1_MODIFIER_FLAGS` | `0` | 1 = the unlock flags of the week's modifiers are served besides, so the Director's cards list them (Nightfall, Heroic strikes, ...; ps4/fixtures/56578/activities/modifier-weeks.tsv); D1_AH_CONTENT_OPTIONS puts them in force |
| `D1_LIVE_WEEKS` | `<unset>` | a newer live-weeks.tsv (ps4/fixtures/56578/activities): its weeks go before the built-in ones, in the responder and the activity host; read again every minute, so a running server takes up a new week; a missing or invalid file changes nothing |
| `D1_UNLOCK_FLAGS` | `<unset>` | ⭐ unlock-flag INDICES (<= 50) served on BOTH 503 and 205, decoded back before use |
| `D1_504_RAW` | `<unset>` | 504 login_character body override |
| `D1_701_RAW` | `<unset>` | 701 body override |
| `D1_702_RAW` | `<unset>` | 702 body override |
| `D1_206_BODY` | `<unset>` | 206 body OVERRIDE - ⚠ REFUSED unless its span is for the family the client asked for |
| `D1_206_SPAN` | `1` | ⭐ answer fetch_family with the requested family's span. =0 restores the pre-2026-08-10 no-span 0x10 |
| `D1_206_TAIL` | `<unset>` | 206 body 0x10 + tail - CANNOT express a span |
| `D1_ACCOUNT_SOID` | `0xD100000000000001` | account SOID; must be stable across runs |
| `D1_CHARACTER_SOID` | `0xD100000000000101` | character SOID |
| `D1_PROFILE_SOID` | `0xD100000000000201` | profile SOID |
| `D1_PROFILE_FILE` | `<unset>` | oracle-encoded profile object |
| `D1_CHARACTER_FILE` | `<unset>` | oracle-encoded character object |
| `D1_ACCOUNT_RSAT` | `<unset>` | account payload override - profile NOT sent |
| `D1_ACCOUNT_FILE` | `<unset>` | oracle-encoded account object, served with D1_PROFILE_FILE (e.g. currencies in field [6]) |
| `D1_PUSH_ON_IDLE` | `1` | Deliver profile/account/loadout pushes as soon as the connection is idle (0 = wait for the 5 s echo) |
| `D1_QUEST_STARTER` | `<unset>` | 1 = a new Guardian holds their class's starter quest at step 0 (Escape the Cosmodrome) from the first sign-on (our stand-in for the original's grant), and A Guardian Rises' completion swaps it for step 1; needs D1_STORE=1 |
| `D1_QUEST_VALUES` | `<unset>` | 1 = 503 and 205 carry the step of every quest the played character holds, so a vendor offers that step's turn-in, and that 904 swaps in the next step, as does finishing the mission a step's text names; needs D1_STORE=1 and D1_SOCIAL=1 |
| `D1_STORY_FRONTIER` | `<unset>` | 1 = the Director opens the next story mission once the one before it is finished (ps4/fixtures/56578/progression/story-frontier.tsv): its unlock flags and quest values are worked out from the Guardian's completions at each 503/205, never past the 50-flag list (open unfinished missions keep their places, finished ones give way; missions not known to finish on our servers are also passed by level, a stand-in); needs D1_STORE=1 |
| `D1_ITEM_LOCK` | `1` | Keep an item lock (406) in the store; 0 = accept it without keeping it (the lock is lost) |
| `D1_ORACLE_SERVE` | `1` | Run one d1-oracle process for every codec call instead of one per call (0 = one per call) |
| `D1_ORACLE_WORKDIR` | `<unset>` | Working folder for the d1-oracle calls a live equip makes (art arrangement, default dyes, weapon stats) |
| `D1_TALENT_NODE_TOOL` | `<unset>` | tools/item_manager/talent_node.py: a talent node chosen in game (802) is applied and pushed; unset = logged only |
| `D1_LIVE_PERK_REBUILD` | `<unset>` | 1 = EXPERIMENTAL opt-in, keep off until a lab run confirms it: rebuild the active sandbox perks (`0x798..0x838`), subclass ability rows (`0x40..0x194`) and derived armor stats (`0x838..0x8B8`) into `f0t1` and `character`, derived in the responder from the game's talent grids, on equip (403), after a talent change (801/802) and once after an activity join (a worker per player, a newer request replaces a pending one). Needs `D1_PKGDIR` and `D1_EBOOT`; each grid is extracted once into `D1_CONTENT_CACHE`. Fails closed per table: an item that does not decode leaves its tables untouched, stats are written only when every equipped armor entry was derived, a grid that cannot be read writes nothing. UNVERIFIED in game: the weapon perk tables at peer `+0x7D8/+0x7F8/+0x818`, the curve-to-stat mapping (1/5/6/7), the roll weighting, the `curve_off/10` clamp, and the 12 s join delay (a stand-in). Unset/0 = off, as before |
| `D1_EQUIP_FOLLOWS_PUSH` | `<unset>` | 1 = gear equipped by a profile push (the item manager's Equip) is followed into the in-world loadout at once, with its perks, as the game's own equip (403) is. UNVERIFIED in game. Unset/0 = off: it follows at the next sign-on |
| `D1_ARMOR_ABILITY_OPTIONS` | `<unset>` | 1 = with D1_LIVE_PERK_REBUILD, exotic armour that changes an ability (Celestial Nighthawk's Golden Gun, Bones of Eao's jump) adds its ability options to the matching subclass ability row, as the subclass grid's own options are. UNVERIFIED in game. Unset/0 = off, as before |
| `D1_CONTENT_CACHE` | `<unset>` | Folder of extracted content entries (`<tag>.bin`) the D1_LIVE_PERK_REBUILD derivation and the 801 node costs read and fill; unset = `content-cache` under `D1_STAGING`, else `d1-content-cache` in the system temp folder |
| `D1_STAGING` | `<unset>` | The staging folder; without `D1_CONTENT_CACHE` the D1_LIVE_PERK_REBUILD derivation keeps its content entries in `content-cache` under it |
| `D1_PYTHON` | `bin/python of a release, else python (Windows), python3 (elsewhere)` | The Python that runs `D1_TALENT_NODE_TOOL` |
| `D1_CUSTOM_ITEMS` | `<unset>` | 1 = `custom-items.json` in the player store's folder, anything else = that file (written by `lab/item-maker`): while the file says "on": true (the player's switch; missing = off), it gives single items of the store, by instance id, another model, other colours, another sparrow's object, more perks or other stat numbers in the loadout objects (`custom_items.rs`; perks need D1_LIVE_PERK_REBUILD). Without a file nothing changes. Read again when it changes; `refit INSTANCE` in D1_STORE_CONTROL makes it count for a worn item at once |
| `D1_ORNAMENTS` | `0` | 1 = an ornament node chosen in game (802) changes the worn piece's art and is remembered in the item (+0x26); an equip drops the previous piece's extra arrangements and brings back the item's ornament. Needs D1_TALENT_NODE_TOOL |
| `D1_ORNAMENT_MODE` | `replace` | With D1_ORNAMENTS: `replace` = the ornament's art takes the equipped entry's main art (+0x0C); `extra` = it goes in the entry's first extra slot (+0x0E) beside the item's own (13 Dec in game: only a helmet's showed) |
| `D1_LOG_PEER_EQUIPMENT` | `0` | 1 = log what the served peer card (0/1) wears each time the roster is built (decodes the card: for diagnosis only) |
| `D1_VEHICLE_OBJECT` | `<unset>` | Object record for an equipped sparrow whose definition names none (equipment entry 10) |
| `D1_WEAPON_OBJECT_OVERRIDES` | `<unset>` | content=object,...: weapon object records used instead of the art table's on a live equip |
| `D1_DISCORD_STATUS_FILE` | `<unset>` | Path of the Discord presence status file (JSON: details, state, image keys, start, updated). The responder writes it at sign-on (orbit); the activity host writes the activity it serves; on hosted servers the relay client on the player's PC writes it. Unset = off |
| `D1_DISCORD_STATUS_QUERY` | `<unset>` | =1 (hosted servers): the activity host answers the relay server's status questions on its own loopback address (UDP, the listener's port), and the relay sends each player their own Discord status |
| `D1_UNLOCK_SLOTS` | `<unset>` | on unless 0: at sign-in, open a weapon slot (profile completion sub 615 primary, 616 special, 614 heavy, 1182 artifact, 610 ship, 613 vehicle, 609 shader) when the stored inventory holds an item in that bucket (0x02, 0x03, 0x04, 0x24), as a pickup does (#776), so a store saved before that rule no longer keeps a held special or heavy weapon behind a padlock. An empty bucket stays padlocked. Needs the player store. 0 = off (it was off unless 1 before this change: a special or heavy weapon given by the item manager stayed padlocked) |
| `D1_ITEM_LEVEL_CAP` | `<unset>` | 1 = opt-in cap on an item's value (level plus quality bonus): a dropped or infused item above it becomes exactly it. Any positive level enables it (60 holds Attack/Defense at 400). The game's own curves continue past 60 (stat-curves.json: 70 gives 500, 80 gives 600), so the cap is our choice, not a game limit. Unset/0 = off, items are as the game gives them |
| `D1_ROSTER_CARDS_PROFILE_SOID` | `<unset>` | 1 = serve the roster cards (peer view 0/1, roster card 2/1) under the character's profile SOID, with the contacts linked to it, and push an equip's peer card under it too. The character screen's nameplate looked the peer view up by the profile SOID and found nothing under the fixtures' link key. Based on one observation (10 Dec), unverified in game. Needs D1_EBOOT and the player store. Unset/0 = cards as stored, as before |
| `D1_CHARACTER_USER_DATA` | `<unset>` | 1 = keep the character user data the client saves with investment 702 (what the inventory remembers, such as the items already looked at; player store) and write it into the profile's field [7] at sign-in. Needs D1_EBOOT and the player store. Unset/0 = off, as before |
| `D1_COLLECTIONS` | `<unset>` | 1 = the account says which items its Guardians ever held and which dead Ghosts they found, at sign-in and as something new is found, so the collections in the Tower (Exotic blueprints, emblems, shaders, ships, vehicles) show them (#2083, #2090; ps4/fixtures/56578/items/item-acquired-flags.tsv, progression/found-flags.tsv). The store remembers them either way. Needs D1_STORE=1 and D1_EBOOT. Unset/0 = off |
| `D1_PROFILE_UNLOCKS` | `<unset>` | 1 = the character's profile carries the 20 fixed unlock flags only the Director's cards read (of D1_UNLOCK_FLAGS, in its own list), so the 50 places of the 503/205 list are left to the missions D1_STORY_FRONTIER opens. Needs the player store. Unset/0 = off: a Guardian of level 34 and up misses up to twelve missions in the Director |
| `D1_ACCOUNT_USER_DATA` | `<unset>` | 1 = keep the account user data the client saves with investment 701 (the Settings choices; player store, else session memory per account) and serve it back in the account's field [5] at sign-in and on account pushes. Needs D1_EBOOT. Unset/0 = off, as before |
| `D1_MESSAGES_SEEN` | `<unset>` | auto = a Guardian signs on with those of the game's one-time messages marked as seen that are old news: all of them for one who comes with everything open (the ready-made geared one), those of the first day for one who did a mission after the Tower's arrival. A new Guardian sees each once, and what is earned later or comes with an event still shows once. Needs the player store. 1 = every Guardian, all of them. The messages are the windows on the first arrival in orbit and the banners shown on arriving somewhere (ps4/fixtures/56578/progression/one-time-messages.tsv). Only their "seen" bits in the user data of the account and the profile are set, no unlock flag and no progress; the client saves them with its own (701, 702), so they stay seen. Needs D1_EBOOT. Unset/0 = off: each message comes once with D1_ACCOUNT_USER_DATA and D1_CHARACTER_USER_DATA |
| `D1_ORBIT_DESTINATION` | `2468353467` | last_orbited_destination; 0 = unset |
| `D1_PUSH_CHARACTER` | `1` | push the character family at the trigger |
| `D1_PUSH_AT` | `relay` | push trigger: relay \| investment \| echo |
| `D1_PUSH_AFTER_206` | `1` | 1 = with D1_PUSH_AT=echo, hold the push until the client's 206 fetch_family has been answered on the primary connection (an echo that beats the 206 otherwise gets baselines the client rejects). 0 = off, push on the first echo |
| `D1_PUSH_AFTER_206_MAX_ECHOES` | `4` | D1_PUSH_AFTER_206 fallback: after this many primary-connection echoes with no 206, push anyway (warns once) |
| `D1_PUSH_FAMILY` | `3` | families to push, in order (4 then 3 is the subscribe order) |
| `D1_QUEUEZ_PROBE` | `<unset>` | empty = family header with 0 objects |
| `D1_FAMILY4_INVALIDATE` | `ping` | ⭐⭐ re-deliver family 4 as a DELTA on the first echo after the baseline, so 0x574440(4) clears the availability cache and 0x25FF40 rebuilds the plane. ping = 0 objects (purge-free) \| objects = verbatim re-stamp \| 0 = off |
| `D1_FAMILY4_VERSION` | `<baseline version + 1>` | the delta's family version. 0x56AF60 accepts only prev+1 and NAMES the value it expected when it refuses |
| `D1_FAMILY4_SERIAL` | `0` | ⚠ objects mode only: account field [2] (+0x60) = N, which makes 0x56B5F0's memcmp differ so the object is announced as an UPDATE. NOT needed for the invalidation; +0x60's inertness is [U] |
| `D1_EMPTY_ROSTER` | `<unset>` | ⭐⭐ roster with 0 characters AND an account-only family 4 (no profile object, +0x68 ABSENT) - client offers CREATION and STAYS in it. ⭐ D1_CHARACTER_SOID=0 does the same |
| `D1_CHARACTER_SELECT` | `<unset>` | ⭐ 1 = a returning account stops at the character select screen: the sign-in family 4 withholds the profile (account field 3 + the 4/1 object) until the client sends 504, then delivers it as a delta; a 504 that names another Guardian of the store first takes the one before from the game with a baseline. change = the sign-in goes on to Orbit with the Guardian who played last, and only Change Character opens the screen. Empty roster and post-501 unchanged |
| `D1_WEAPON_ATTACK` | `<unset>` | ⭐ 1 = the peer view's and character object's weapon stat tables carry each weapon's own Attack (stat 11: the element's level on the game's Attack curve), at sign-on, on a push and on an equip. Unset: the definition's 0, as before |
| `D1_LIGHT_FROM_GEAR` | `<unset>` | ⭐ 1 = with the player store on, the served profile (0x80801743) carries no stat override (present byte 0, entries {0xFF,0}; 56578 +0x6FDC/+0x6FE0), so the client derives Light from the equipped gear; sign-on, every re-encode and an adopted push are cleared. Unset = the profile keeps its override |
| `D1_TALENT_802_PRELEVELED` | `<unset>` | 1 = an 802 change_step is also accepted for a never-activated exclusive node when the item has XP, its grid level reaches the node, the prerequisites are active and an exclusive peer is active (pre-leveled gear has no 801 history). ⚠ unsourced: no capture shows the live server doing this. Unset = 802 needs an earlier 801 (#328) |
| `D1_ASCEND_TO_LIGHT` | `<unset>` | 1 = "Ascend" takes a Year 1 weapon or armour piece to the Light of the gear the Guardian wears beside it, at most 400, instead of its Year 1 maximum (170). Each upgrade bought on it afterwards, and each other perk chosen on it, takes it along again; it never goes down. Ours, not the original's: there a Year 1 item ends at 170 and cannot be infused. The Attack or Defense shown can go above 400, since the client adds the Year 1 upgrade nodes itself (25 to 40). Items ascended with it on keep their Light when it is off again. Needs D1_STORE. Unset/0 = off |
| `D1_NO_ROSTER` | `<unset>` | family 3 = character only |
| `D1_CHARACTER_LIFECYCLE` | `1` | ⭐ answer investment 501/502/505/506 (create/delete/signout/customize). DEFAULT ON since 2026-08-10 - measured: the proven route never SENDS them. =0 opts out |
| `D1_CREATED_CHARACTER_SOID` | `0xD100000000000101` | SOID minted in the 501 create_character reply, then served as family 3/1 + 4/1 |
| `D1_CHARACTER_TRANSCRIPT_DIR` | `$RUN_OUT` | where create-character-<t>.txt/.bin land |
| `D1_UNLOCKS` | `<unset>` | family 4/type 4: key \| <path>. ⚠ default OFF, orbit was reached without it |
| `D1_FAMILY42` | `<unset>` | family 4/type 2 key-only object |
| `D1_INVENTORY` | `capture-rig/inventory` | family 4/type 3 item elements (dir or file) |
| `D1_ITEM_SOID_BASE` | `0xD100000000000301` | first item instance SOID |
| `D1_CREATED_FIXTURES` | `<unset>` | Folder with inventory-tutorial, profile-tutorial-t.bin and rosters-f0-tutorial: what a Guardian made through character creation starts from, in any session. Unset = the session's own D1_INVENTORY, D1_PROFILE_FILE and D1_ROSTER_DIR |
| `D1_SUBCLASS_LEVELS` | `<unset>` | 1 = a created Guardian's subclass starts at XP 0 with only its base nodes (no ability icons), and the equipped subclass earns the XP the Guardian earns, so the grenade (level 2), jump (3), Super (4) and melee (5) are chosen on the subclass screen as they unlock; and the level-15 subclass flag (2480) is served from level 15. Needs the player store, D1_STARTING_KIT and D1_TALENT_NODE_TOOL |
| `D1_ITEM_GRIDS_ON_SERVE` | `0` | 1 = weapons and armour held without their talent grid (bought before vendors gave one) are served and saved with it (grid index, ordinal, XP 0, auto-unlock nodes active); those held with a grid get the unlit perks they come with and a damage node. Served in lab runs lg1 and lg2; node-state bytes decoded from the client's readers, their effect not checked in game |
| `D1_PROGRESSIONS` | `<unset>` | family 2 elements - where LEVEL and LIGHT live |
| `D1_PROGRESSION_ROOT` | `<unset>` | family 2 root payload |
| `D1_PROGRESSION_KEY_BASE` | `0xD100000000000401` | fallback progression key |
| `D1_ORACLE` | `d1-server/target/release/d1-oracle` | native encoder used to stage loadouts |
| `D1_RSAT_NATIVE` | `1` | the client's codec in process (d1-rsat) for profile and item objects; 0 = a d1-oracle start per call (2.2 s each) |
| `D1_LOOT_GRANT` | `<unset>` | NONCE=SOID:FILE[\|PROFILE][;…] - the item a claimed world drop delivers |
| `D1_ITEMS_MATCH_PROFILE` | `on` | 0 = off - at sign-on, each profile-slot instance's item element names the slot's item (else the client won't equip it); missing ones are built from D1_VENDOR_ITEM_TEMPLATE |
| `D1_SIGNON_LOADOUT_REPAIR` | `on` | 0 = off - when the store opens (once per responder start; every sign-in on the hosted server), a held-but-unequipped ship and primary weapon are equipped (profile and in-world loadout), an engram equipped as a weapon is taken off, the in-world loadout is made to follow the profile's ship, primary and armour (a stored peer card of another class first gets the Guardian's own look, and the subclass follows too), and a character that finished A Guardian Rises with no ship gets the Arcadia once (with D1_MISSION1_SHIP_GRANT=1); needs D1_VENDOR_SALES. On by design: it repairs saved records |
| `D1_LOOT_GRANT_AT_SIGNIN` | `<unset>` | 🧪 NONCE - that D1_LOOT_GRANT entry's item is in the inventory from sign-in (lab, F53) |
| `D1_LOOT_GRANT_ROSTER` | `<unset>` | roster fixtures served after a loot grant |
| `D1_PROFILE_PUSH_FILE` | `<unset>` | on-demand family-4 profile delta: write this file (plus optional .item/.soid) to push it |
| `D1_ACCOUNT_PUSH_FILE` | `<unset>` | on-demand family-4 account delta: write this file (a client-encoded account) to push it |
| `D1_SOCIAL` | `0` | 1: stream I's social services on 901-905 and 402-405 (vendor rules, vault, Postmaster, refunds, bounties, Armsday, Cryptarch); social_hooks.rs |
| `D1_AOT_STUB` | `0` | 1: at startup log `stub: Age of Triumph record book <row>` for the record-book progressions in the rewards tables (data only, challenge rules not built); age_of_triumph.rs |
| `D1_CLAN_STUB` | `0` | 1: log `stub: clan request` for BAP clan messages (44/45); recognition only, no clan service, replies unchanged; social_hooks.rs |
| `D1_SOCIAL_STOCK` | `0` | 1 (with D1_SOCIAL): refuse sales outside the vendor's current stock (the placeholder rotation) |
| `D1_TRIALS_CHEST_ARMOUR_PER_CENT` | `0` | how often a payout of the Lighthouse's chest has one piece of D1_TRIALS_ARMOUR for the class beside its other items, per cent (a guess; the original's rate is not known) |
| `D1_TRIALS_WEAPONS` | `` | weapon hashes, comma-separated: a completed Trials match may give one, with the match's own rewards |
| `D1_TRIALS_WEAPONS_PER_CENT` | `0` | how often it does, per cent (a guess; the original's rate is not known) |
| `D1_TRIALS_NINE_WEAPONS_PER_CENT` | `0` | the same from the match on that brings a Passage's ninth win |
| `D1_TRIALS_ARMOUR` | `` | armour hashes, comma-separated: such a match may give one that the class can use, beside the weapon |
| `D1_TRIALS_ARMOUR_PER_CENT` | `0` | how often it does, per cent (a guess; the original's rate is not known) |
| `D1_TRIALS_NINE_ARMOUR_PER_CENT` | `0` | the same from the match on that brings a Passage's ninth win |
| `D1_TRIALS_NINE_EMBLEMS` | `` | emblem hashes, comma-separated: from the match on that brings a Passage's ninth win, each may give one not held yet, with the match's own rewards |
| `D1_TRIALS_NINE_EMBLEMS_PER_CENT` | `0` | how often it does, per cent (a guess; the original's rate is not known) |
| `D1_TRIALS_FIRST_FLAWLESS_EMBLEM` | `` | an emblem hash: the Lighthouse's chest gives it a character once, beside its items, with its first flawless Passage |
| `D1_VENDOR_BUNDLE_QUANTITY` | `0` | 1 (with D1_SOCIAL): ordinary stack purchases deliver the manifest's bundle quantity |
| `D1_DISMANTLE_YIELDS` | `<unset>` | a sourced dismantle yields table (content<TAB>content:quantity:bucket, ...); its rows win over the placeholder ones (integration review, finding 32) |
| `D1_DISMANTLE_PLACEHOLDER` | `0` | 1 (with D1_SOCIAL): dismantles give the labelled PLACEHOLDER yields of inventory_ops::PLACEHOLDER_YIELDS |
| `D1_VAULT_VENDOR` | `<content: 26>` | override the Vault's row in the client's vendor table (903/902 to it store and take) |
| `D1_POSTMASTER_VENDOR` | `<content: 20,36>` | additional Postmaster row; both exported variants are recognized (903 to it collects) |
| `D1_CHARACTER_CLASS` | `0` | the served character's class for stream I's rules (0 Titan, 1 Hunter, 2 Warlock) |
| `D1_CHARACTER_LEVEL` | `40` | the served character's level for stream I's rules (sale requiredLevel) |
| `D1_ACTIVITY_RULES` | `<content: 653>` | override rows of the exported 56578 activity launch programs (director::parse_rules) |
| `D1_STARTING_KIT` | `<unset>` | a starting-kit file, or content for the exported first default-gear list; grant policy remains unverified |
| `D1_CREATION_FLAGS` | `<unset>` | content: a created Guardian's completion record (profile field [11]) is its class/race creation record's (subs 341, 673, 693, 706, 826 = 2; new-guardian-defaults.json) instead of the served save's |
| `D1_MP` | `0` | MP(H): 1 = multiplayer services (identities, fireteams, the 42/43 matchmaking directory, PSN sessions); mp.rs, d1-mp |
| `D1_SHADNET_PUSH` | `<unset>` | with D1_MP=1: shadnet-server's --push-bind address; a sent invitation is pushed to the invitee's console through it. Unset: the invitee is not told |
| `D1_MM_CONFIG_FILE` | `<unset>` | MP(H): the kind-4 matchmaking configurations (ps4/fixtures/56578/matchmaking/configurations.json) |
| `D1_MM_MIN_PLAYERS` | `<unset>` | MP(H) test servers: lets a matchmade activity start with fewer players (the client's min player count, 1..16, never raised); not the original's value |
| `D1_MM_START_WAIT_S` | `<unset>` | MP(H) test servers: lets a matchmade activity start with fewer players (the client's lockdown wait in seconds, 0..600); not the original's value |
| `D1_MM_WAIT_FOR_LOADING` | `<unset>` | MP(H): 1 = a player going to a social space that another player is still loading, or set off for just before, waits up to 60 s for it instead of starting their own; not the original's value |
| `D1_PVP_BOT_FILL` | `<unset>` | MP(H): 1 = a Crucible playlist starts with one player (the match host gives the empty seats to bots after a minute, D1_AH_SHARED_INSTANCES); not the original's value |
| `D1_MP_ACCOUNTS` | `<unset>` | MP(H): explicit online id -> account SOID bindings, <online id>=<soid>,... |
| `D1_MP_ONE_PLAYER` | `0` | MP(H): 1 = this server has one player: whatever online id signs on is the store's own player (private hosted sets) |
| `D1_MP_FIRETEAM_CAP` | `3` | MP(H): the fireteam cap with no activity selected |
| `D1_ROSTER_ACTIVITY` | `0` | MP(H): 1 = a player's roster card names the activity it is in, and the server answers its friends' Player Details page, which shows it |
| `D1_CLANS` | `<unset>` | MP(H): TSV of the clans (id<TAB>name<TAB>tag<TAB>member,member): on the players' cards and the roster's Clan page; unset = the cards as stored, without the stand-in D1Guardian; clans.rs |
| `D1_MP_FRIENDS` | `<unset>` | MP(H): TSV of accepted friend pairs (name<TAB>name) the in-game roster lists; unset, or a player with no pair = every player of the set |
| `D1_BOT_CARDS` | `0` | 1 = answer for the accounts of fireteam bots (the lab's together.py) with the cards of the server's own player, named Bot N |
| `D1_BOT_FRIENDS` | `<unset>` | JSON file the lab's friends.py writes: with D1_MP=1, the friends nobody plays whom it lists are in the roster of this server's one player, and can be invited. Refused unless every address of the server is this machine's loopback; gone when a second player comes |
| `D1_CHAT` | `0` | 1 (with D1_MP): the chat mod's channels, commands and moderation; needs shadnet-server --mod-forward; chat.rs |
| `D1_CHAT_BIND` | `<unset>` | with D1_CHAT: the loopback UDP address shadnet-server's --mod-forward sends to |
| `D1_CHAT_VOUCHED` | `0` | with D1_CHAT: 1 = only connections the relay vouches for may chat (set for the hosted shared sets) |
| `D1_CHAT_ROLES` | `<unset>` | with D1_CHAT: TSV tester<TAB>title<TAB>admin 0\|1, read again as it changes; only for connections the relay vouches for |
| `D1_CHAT_SEAT_BIND` | `<unset>` | with D1_CHAT: a loopback address:port serving the web API for the relay's vouched connections; unset: no fireteam chat |
| `D1_TIM_BIND` | `<unset>` | a loopback address:port serving TIM (read, move, equip, lock; nothing is ever given) to the relay's vouched connections; unset: no TIM |
| `D1_TIM_SECRET_FILE` | `<unset>` | with D1_TIM_BIND: the file with the set's secret, which the relay sends before each connection |
| `D1_TIM_PAGE` | `<unset>` | with D1_TIM_BIND: the folder of the built page (tools/tim/build.py) |
| `D1_TIM_NAMES` | `<unset>` | with D1_TIM_BIND: the folder of the public item definitions (tools/item_manager/manifest_fetch.py) |
| `D1_CHAT_SECRET_FILE` | `<unset>` | with D1_CHAT: the file with the set's secret, which shadnet-server and the relay send; needed with D1_CHAT_VOUCHED |
| `D1_CHAT_STATE` | `<unset>` | with D1_CHAT: JSON file keeping mutes across restarts |
| `D1_CHAT_REPORTS` | `<unset>` | with D1_CHAT: folder /report writes to (at most 200 files); unset: no reports |
| `D1_CHAT_JOIN` | `0` | with D1_CHAT: 1 = ordinary players may /join an open fireteam; admins' /pull and /goto work either way |
| `D1_CHAT_HUB` | `<unset>` | with D1_CHAT (Linux): a 0700 folder where the server sets pass each other global lines and mutes |
| `D1_MP_RECONNECT_GRACE_MS` | `120000` | MP(H): how long a disconnected member keeps their fireteam slot |
| `D1_AH_ACTIVITY_FRAMEWORK` | `<unset>` | stream O2 (with D1_MP=1): the activity framework folder (or 1); its matchmaking-playlists.tsv feeds the matchmaker's playlists |
| `D1_AH_PUBLIC_INSTANCES_FILE` | `<unset>` | stream O2 (with D1_MP=1): the activity host's public-instance snapshot; slot-1 bubble searches place a fireteam there and hold its slots (public_feed.rs) |
| `D1_COMPLETION_FROM_TABLE` | `<unset>` | 1 = a completed activity also writes its own completion byte from the activity table, so the Director unlocks its destinations (#1067) |
| `D1_SHARED_GEAR_LIGHT` | `<unset>` | a Light (1..600): with no player store (the shared Guardian of a picked mission), served weapons, armour, Ghost and artifact get that Light's item level (+0x18, curve offset 0); unset or 0 = as the files have them (#966) |
| `D1_STARTER_ITEM_LEVEL` | `<unset>` | 1..40 = a created Guardian's weapons, armour, Ghost and artifact get this item level (+0x18, curve offset 0), and so do the tutorial rifle and special weapon below level 40; unset, 0 or anything else = the item template's 40 (#1432) |
| `D1_DROP_LIGHT` | `<unset>` | 1 = an item the server creates (purchase, Cryptarch decode, reward grant) carries the Light it was given as its level (#1070); below character level 40 it also keeps decrypts, purchases and named grants in the item's own band (#1432) |
| `D1_DECODE_AT_GUARDIAN_LIGHT` | `<unset>` | 1 = below character level 40 the Cryptarch decodes an engram at the Light curve's value for the Guardian's level (#1679); from level 40 at or above the Guardian's Light from the equipped gear (needs D1_LIGHT_FROM_GEAR=1 and the player store), up to the tier's cap (Rare 365, Legendary 390, Exotic 400); unset = the best Light held in the bucket (the stand-in) |
| `D1_ENGRAM_SOURCES` | `<unset>` | 1 = a Cryptarch decode of a Common, Uncommon or Rare engram gives only what the manifest's item sources drop at the Guardian's level (Strike's rows, else Crucible's; so no raid or vendor item, no Year 1 item from level 27), below level 40 with the Attack or Defense they drop with there; a Legendary or Exotic one the Cryptarch Guide's list; and a decoded, bought or given weapon or armour piece is served with its talent grid (auto-unlocked nodes; random-node steps stay open). Empty pool: the old pool. Off: any equippable item of the slot, tier and class, no grid. |
| `D1_DECLINE_PUSH` | `<unset>` | 1 = a declined quest offer sends the profile again at a new version, as an Accept does (#1502; that this closes the offer is not seen in the game yet). Unset: the reply alone |
| `D1_STACK_ITEM_USE` | `<unset>` | 1 = a 402 on a stack item (no instance) that is an ammo synthesis, a Mote of Light, a Three of Coins, a Treasure Key or another item that pays reputation, a reputation booster, a telemetry, a Jackolyte, one of the four that make a race's kills pay Glimmer, or an inventory package takes one from that stack (after a synthesis the next one waits 5 minutes, with D1_UNLOCK_CLOCK=now; a mote also gives its 1000 experience to the character and the equipped gear, a package its guaranteed contents; a Three of Coins waits for the next Ultra or Crucible match) and pushes the change; other consumables are left alone (needs the player store). Unset = as before (answered, nothing changes) |
| `D1_VENDOR_SALES` | `<unset>` | vendor-sales.tsv (d1-oracle vendor-sales write): apply 901 purchases and push the account and profile |
| `D1_VENDOR_PROFILE_OBJ` | `<unset>` | the served profile as a decoded C object (purchases add items to it) |
| `D1_VENDOR_ITEM_TEMPLATE` | `<unset>` | a decoded 0x80801732 item element, the template for bought instances |
| `D1_VENDOR_ACCOUNT_SLOTS` | `<unset>` | slot:content:quantity,... - the account slots D1_ACCOUNT_FILE serves (e.g. 308:869:25000 = Glimmer) |
| `D1_STORE` | `<unset>` | 💾 1 = persist the account and character (seeded from the knobs above on first sign-on, then served from it). Unset = off, as before |
| `D1_STORE_DIR` | `<%LOCALAPPDATA%/ProjectTiger/player-store>` | 💾 where the store keeps identities.json and account-<soid>.json (OUTSIDE the repo) |
| `D1_STORE_IMPORT` | `<unset>` | 💾 TSV `player name<TAB>their store folder`: a player with no record here yet starts from a copy of their Guardians there |
| `D1_STORE_SEED_COMPLETED` | `<unset>` | ⚠ LAB ONLY: activity indices (164,…) completed aside in the profile served at sign-on when the record has no completion of them, so the client launches the next story activity itself (run fg2j) |
| `D1_STORE_PLAYER` | `local` | 💾 the player name the identity is filed under (the first player gets the D1_*_SOID knobs) |
| `D1_STORE_SAVE_SECS` | `300` | 💾 the periodic save (important events save at once) |
| `D1_CREATE_IF_NEW` | `<unset>` | 💾 with D1_STORE=1 and a non-zero D1_CHARACTER_SOID: creation is offered while the record has no created Guardian, and on the select screen (D1_CHARACTER_SELECT) beside another as far as D1_GUARDIANS goes; the 501 returns the SOID of the account's first free place (D1_CHARACTER_SOID, +0x10, +0x20) and marks the new Guardian created (saved at once); later sign-ons serve whoever played last and never rewrite a creation record. Unset, empty and 0 are off. D1_STORE_CONTROL `start-over` removes the characters so creation is offered again |
| `D1_GUARDIANS` | `<unset>` | 💾 how many Guardians an account may have, 1 to 3 (#2128); unset = 1. Each has its own level, gear, quests and raid progress, the vault is shared. Those a record already has stay, whatever it says. Needs D1_CREATE_IF_NEW and D1_CHARACTER_SELECT. A server from before it serves the first one, with the vault, and leaves the others in the record; ⚠ deleting that one there clears them all |
| `D1_STORE_CONTROL` | `<unset>` | 💾 a command file the store polls: activity N \| xp N \| complete N \| checkpoint N STEP \| checkpoint N - \| lockout N ENCOUNTER week=W \| grant CHARACTER HASH OUTCOME (D1_REWARDS=1) \| handoff CHARACTER N \| completed CHARACTER HASH [aside] \| started CHARACTER HASH \| ended CHARACTER HASH \| subclass CHARACTER HASH (its subclass quest mission is past the film that gives the subclass) \| reputation NAME N \| give ITEM_HASH [QTY] (an item into the inventory at no cost, delivered as a purchase is; needs D1_VENDOR_SALES) \| transfer 0xINSTANCE to-vault\|from-vault, or CONTENT and [QTY] for a stack (the same rules as the game's own move; needs D1_VENDOR_SALES) \| objective ITEM_HASH SLOT VALUE (a held bounty's or quest step's count, pushed with its item) \| start-over (D1_CREATE_IF_NEW: remove every character, offer creation again) \| unlock +N -N; the store writes <file>.state.json back |
| `D1_KILL_XP` | `<unset>` | The XP a kill pays whose report names no kind of enemy (20: the commonest amount of six live captures); any other kill pays by its enemy (data/social/kill-xp.tsv) and by how far the Guardian is above the activity's level, the armour and weapons always in full, a raid's nothing; pushed at once to the character and its equipped items (grid.xp_share): the activity host writes a `kill CHARACTER [count=N]` line for each kill report of a PvE client (needs D1_REWARDS, D1_STORE, D1_STORE_CONTROL), the store pays each. Unset, empty or 0 = off; above 10000 is refused |
| `D1_ENEMY_DROPS` | `<unset>` | 1 = an enemy kill can leave an engram where the enemy died (44 Rare and 2 Legendary in 2,046 kills, counted in live sessions, a Legendary one as a Rare one while its gear is above the Guardian's level; at level 15 or below they are all Uncommon), and walking onto it puts it in the inventory: the activity host writes a `drop CHARACTER SERIAL ID` line for each kill of the player whose client reported it, the responder keeps a pending-loot record in the profile and gives the item on the 601 claim (needs D1_REWARDS, D1_STORE, D1_STORE_CONTROL, D1_VENDOR_ITEM_TEMPLATE, D1_PROFILE_PUSH_FILE; step-driven missions and patrol also need D1_AH_STEP_KILLS=1). Unclaimed drops are cleared at sign-on, and so is one picked up with no engram slot free (no Postmaster yet). all = lab only: every such kill drops something, in the same shares. Unset/0 = off. The drop, the pickup and the decode were seen in the game with `all` on 24 Dec 2026 (56578, This PC) |
| `D1_ENEMY_GEAR_DROPS` | `<unset>` | 1 = an enemy kill can also leave a finished weapon or piece of armour (needs D1_ENEMY_DROPS): up to level 15 a Common one, one kill in 12 (how often is ours, kill.drops_low_level), from level 16 to 39 an Uncommon one, 4 in 2,046 kills as counted in live sessions. Not seen lying in the game yet; Common items fill a new Guardian's slots quickly. Unset/0 = engrams only |
| `D1_TRIALS_WEEKENDS` | `<unset>` | 1 = Trials of Osiris is open from Friday 17:00 to Tuesday 09:00 UTC with the weekend's map (d1_bap::trials_weekends: the client's own calendar, its last year over and over): the responder serves the map's flag and Brother Vance's 6831 and 397 then, takes them back in between, and sends the profile again when its unlock flags change. Unset: only what D1_UNLOCK_FLAGS names |
| `D1_BOUNTY_COUNTS` | `0` | 1 = what a player does counts on the held bounties and quest steps that ask for it (#1228, #1403; the list is data/social/objective-counts.tsv: kills and patrols on a planet, strike and story playlists, Nightfalls, Crucible results); a quest step whose counts are full ends by itself unless a vendor takes it in; needs D1_STORE=1 and D1_REWARDS=1, kills also D1_KILL_XP, places D1_ROSTER_ACTIVITY=1; Private Matches count too |
| `D1_REFUND_WINDOW` | `<1800; with D1_STORE=1 the manifest's>` | seconds a refundable vendor purchase stays refundable (the length only: with D1_STORE=1 the manifest says which, Eververse/Silver Dust items, 900 by default; with it off every purchase; the same with D1_SOCIAL on and off) |
| `D1_REFUND_POLICIES` | `<repo table>` | override ps4/fixtures/56578/progression/refund-policies.tsv (which vendors refund, and for how long) |
| `D1_PROGRESSION_CURVES` | `<repo table>` | override ps4/fixtures/56578/progression/progression-curves.tsv (XP and rank curves) |
| `D1_VENDOR_RESETS` | `<repo table>` | override ps4/fixtures/56578/progression/vendor-resets.tsv (vendor reset schedules) |
| `D1_ACTIVITY_REWARDS` | `<repo table>` | override ps4/fixtures/56578/progression/activity-rewards.tsv (what completing an activity gives) |
| `D1_ACTIVITY_GLIMMER` | `0` | 1 = completing Prison of Elders (activity indices 27-38) pays 1,000 Glimmer, up to the 25,000 cap, once per run (#1229: what the live captures show); needs D1_STORE=1 |
| `D1_PRESTIGE_MOTES` | `0` | 1 = every full bar of experience past level 40 (25,000) pays 5 Motes of Light (#1756: what the live captures show); needs D1_STORE=1 |
| `D1_REWARDS` | `0` | 1 = stream M's reward and growth services answer grant_activity_rewards (placeholders labelled; see notes/ps4-56578-rewards-and-growth-2026-11-05.md) |
| `D1_REWARDS_SEED` | `<time>` | fixed seed for every reward roll (decimal or 0x hex), so a grant can be replayed |
| `D1_RAID_LOOT_DRAWS` | `0` | N = a raid encounter's loot list (an items= grant with source=encounter:) gives a Guardian N pieces of the gear its class can use and one of the other pieces (ship, Sparrow, shader, emblem), by a lot of its own for the week, and every stack; 0 = the whole list. Every other list is given whole |
| `D1_ITEM_LIGHT_BANDS` | `` | hash:min-max,... = an item granted by name rolls its Light in that range; for items the manifest gives none (the Year 2 Trials Adept weapons) |
| `D1_MISSION1_SHIP_GRANT` | `0` | 1 = award Arcadia Class Jumpship (2390487994) once per character on A Guardian Rises (0x6e0dae89) completion; skips if already owned or if an existing store item cannot be decoded. Off by default: the grant point is unsourced (notes/guardian-rises-acceptance.md lists it as open), and the This PC post-game watch (d1-agr-postgame-watch.ps1, mission1 route) pushes its own Arcadia, so enable only one of the two |

Per-message escape hatches `D1_INV_BODY_<id>` are open-ended and reported at startup when set.
