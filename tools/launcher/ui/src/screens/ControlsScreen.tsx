// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import { sensitivityOk, type ClientAction, type ControlsSettings, type ControlsState } from "@/bridge/messages";
import { SaveRow, SettingsFrame, Toggle, type SettingsNav } from "./settingsParts";

interface ControlsScreenProps {
  state: ControlsState | null;  // null until the host answers settings/get-controls
  onAction: (action: ClientAction) => void;
  nav: SettingsNav;
}

function settingsOf(s: ControlsSettings): ControlsSettings {
  return { pcLayout: s.pcLayout, kbmPrompts: s.kbmPrompts, invertY: s.invertY, lookSens: s.lookSens, adsSens: s.adsSens };
}

function Sensitivity({ id, title, value, onChange }: { id: string; title: string; value: string; onChange: (value: string) => void }) {
  const ok = sensitivityOk(value);
  return (
    <div className="mb-5">
      <label htmlFor={id} className="mb-2 block text-sm font-semibold">{title}</label>
      <input
        id={id}
        inputMode="decimal"
        placeholder="1"
        maxLength={12}
        value={value}
        aria-invalid={!ok}
        aria-describedby={`${id}-note`}
        onChange={(e) => onChange(e.target.value.trim())}
        className="h-9 w-24 rounded-md border border-border bg-background px-3 text-sm focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent"
      />
      <p id={`${id}-note`} className={ok ? "mt-1 text-xs text-muted" : "mt-1 text-xs text-accent"}>
        {ok ? "Empty uses the default." : "This must be a number above 0 and up to 100 (for example 1 or 0.6), or empty."}
      </p>
    </div>
  );
}

export function ControlsScreen({ state, onAction, nav }: ControlsScreenProps) {
  const [draft, setDraft] = useState<ControlsSettings | null>(state && settingsOf(state));
  const reset = () => setDraft(state && settingsOf(state));
  // What the host has replaces what is shown, except after a save that failed: the choices stay, to try again.
  useEffect(() => { if (state && !state.error) reset(); }, [state]);

  const change = (part: Partial<ControlsSettings>) => setDraft((old) => old && { ...old, ...part });
  const next = draft && { ...draft, kbmPrompts: draft.kbmPrompts && draft.pcLayout };
  const dirty = state !== null && next !== null && JSON.stringify(next) !== JSON.stringify(settingsOf(state));
  const valid = next !== null && sensitivityOk(next.lookSens) && sensitivityOk(next.adsSens);
  const save = () => { if (next && dirty && valid) onAction({ type: "settings/save-controls", payload: next }); };

  return (
    <SettingsFrame tab="controls" dirty={dirty} ready={state !== null && next !== null} nav={nav} onSave={save}>
      {state && next ? (
        <>
          <Toggle title="The PC layout" hint="Keys, mouse look and the mouse in menus" checked={next.pcLayout} onChange={(pcLayout) => change({ pcLayout })} />
          <Toggle
            title="Keyboard keys in the game's prompts"
            hint={next.pcLayout ? "Experimental: shows your keys instead of pad buttons" : "Needs the PC layout"}
            checked={next.kbmPrompts}
            disabled={!next.pcLayout}
            onChange={(kbmPrompts) => change({ kbmPrompts })}
          />
          <Toggle title="Invert vertical look" hint="Moving the mouse up looks down" checked={next.invertY} onChange={(invertY) => change({ invertY })} />
          <Sensitivity id="look" title="Look sensitivity" value={next.lookSens} onChange={(lookSens) => change({ lookSens })} />
          <Sensitivity id="aim" title="Aim sensitivity" value={next.adsSens} onChange={(adsSens) => change({ adsSens })} />
          <p className="mb-5 text-xs text-muted">With the PC layout on, the mouse looks, fires and aims, and Esc opens the game's menu.</p>
          <SaveRow dirty={dirty} valid={valid} state={state} onCancel={reset} onBack={nav.onBack} />
        </>
      ) : null}
    </SettingsFrame>
  );
}
