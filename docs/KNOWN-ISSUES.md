# Known issues: current tester build
<!-- Shown in Discord's #known-issues as it is: keep it under 1,900 characters, plain bullets, first line "# Known issues: current tester build". No version numbers (they go stale). -->

**What runs**
- **Orbit** and **Mission 1** (#634). **Tower**: hold **CONTINUE** on Activity Rewards.
- **Missions & strikes** (experimental): public areas often miss enemies and objects; doors can stay shut. Some missions still stop early (Moon M7). One Moon mission can end after one rear squad falls. After "every player dead" nothing restarts the fight.
- **Vault of Glass**: plates don't activate. Reef vendors are empty.
- Returning to an area can hang public loads (#669).
- Sparrow: equip it in the item manager first. Unconfirmed: Chamber of Night last room, padlocked slots.

**Our servers**
- No network setup or game data needed. Key required (`/tester-key`); 30 players. Error **weasel**: connection lost.
- Guardian **saved** in Orbit and Mission 1, **shared** in Tower and Missions & strikes. Saved Guardians get ship and primary weapon back at sign-in (#1041).
- Perk swaps and exotic abilities await retest (#1148, #1149).
- **New Guardian**: our servers: the empty slot works, but takes the place of your Guardian (we keep a copy). This PC: Options > Servers > Start over.
- **Linux**: use the **Linux zip**. The Windows zip under Proton can close ~5 s after start; not fixed.
- **This PC** is a local copy of Our servers (experimental); network setup once per folder.
- Updates install at launcher startup.

**Your dump**
- Closes ~2 s after start: Setup now stops if `sce_module` lacks `libc.prx` or `libSceFios2.prx`. Else re-copy `sku_config.txt` in FTP **Binary** mode.
- OneDrive: *Always keep on this device* (error -93).
- 30 FPS default; 60 is experimental (#662).

**Reporting**: use **Send report...**; crash logs submit automatically.
