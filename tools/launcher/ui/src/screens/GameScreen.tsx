// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import type { ClientAction, GameSettings, GameState, GameUnsupported } from "@/bridge/messages";
import { SaveRow, SettingsFrame, Toggle, type SettingsNav } from "./settingsParts";

interface GameScreenProps {
  state: GameState | null;  // null until the host answers settings/get-game
  onAction: (action: ClientAction) => void;
  nav: SettingsNav;
}

function settingsOf(s: GameSettings): GameSettings {
  return { discord: s.discord, native: s.native, towerNpcs: s.towerNpcs, startItems: s.startItems };
}

export function GameScreen({ state, onAction, nav }: GameScreenProps) {
  const [draft, setDraft] = useState<GameSettings | null>(state && settingsOf(state));
  const reset = () => setDraft(state && settingsOf(state));
  // What the host has replaces what is shown, except after a save that failed: the choices stay, to try again.
  useEffect(() => { if (state && !state.error) reset(); }, [state]);

  const change = (part: Partial<GameSettings>) => setDraft((old) => old && { ...old, ...part });
  const dirty = state !== null && draft !== null && JSON.stringify(draft) !== JSON.stringify(settingsOf(state));
  const can = (what: GameUnsupported) => !state?.unsupported?.includes(what);
  const save = () => { if (draft && dirty) onAction({ type: "settings/save-game", payload: draft }); };

  return (
    <SettingsFrame tab="game" dirty={dirty} ready={state !== null && draft !== null} nav={nav} onSave={save}>
      {state && draft ? (
        <>
          <Toggle
            title="Show what I'm playing in Discord"
            hint={'Discord rich presence: "Playing Project Tiger" with where you are (In orbit, The Tower, a mission). Discord\'s own activity sharing must be on too.'}
            checked={draft.discord}
            onChange={(discord) => change({ discord })}
          />
          {can("native") ? (
            <Toggle
              title="Run without the emulator (experimental)"
              hint="Plays on Our servers or the Test server with Project Tiger's own game runner instead of the emulator. It uses the 60 Hz game clock; the frame rate is set in the game's F10 panel. This PC always uses the emulator."
              checked={draft.native}
              onChange={(native) => change({ native })}
            />
          ) : null}
          {can("towerNpcs") ? (
            <Toggle title="Tower characters (This PC)" hint="Places the characters of all three Tower areas" checked={draft.towerNpcs} onChange={(towerNpcs) => change({ towerNpcs })} />
          ) : null}
          <Toggle
            title="Start the item manager by itself (Test server only)"
            hint="On a Test server Play on This PC, the item manager starts when you press Play."
            checked={draft.startItems}
            onChange={(startItems) => change({ startItems })}
          />
          <SaveRow dirty={dirty} valid state={state} onCancel={reset} onBack={nav.onBack} />
        </>
      ) : null}
    </SettingsFrame>
  );
}
