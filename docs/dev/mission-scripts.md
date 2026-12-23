# From mission script to gameplay

The activity host starts the [mission-script sidecar](../../tools/script-host/README.md) when its script bridge is enabled. The sidecar loads the activity and its phase scripts, receives events such as a player spawn or a tick, and reports phase and completion events to the host. A phase waiting for a real interaction can stall even when the script compiles.

`./tiger.ps1 script <world>` exercises a different path: it generates one **base** in temporary storage and replays that base offline. It does not regenerate or validate the hand-authored story against the game. It needs an existing local bundle export, local script inputs and a built BullShcript compiler; see [generator usage](../../tools/ps4_setup/d1-script-base.md). It installs nothing. The replay allows 600 simulated seconds and 20-second synthetic assists; it reports phase and compile counts. A successful exit is not a human completion or proof of visible mission events.
