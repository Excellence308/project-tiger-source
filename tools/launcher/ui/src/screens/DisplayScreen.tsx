// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import { Button } from "@/components/ui/button";
import type { ClientAction, DisplaySettings, DisplayState, DisplayUnsupported } from "@/bridge/messages";

interface DisplayScreenProps {
  state: DisplayState | null;  // null until the host answers settings/get-display
  onAction: (action: ClientAction) => void;
  onBack: () => void;
  onOther: () => void;         // the launcher's own Settings screen, for the groups that have no page here yet
}

type Option<T> = { value: T; label: string };

const SIZES: Option<string>[] = [
  { value: "1920x1080", label: "1920 × 1080 (console)" },
  { value: "2560x1440", label: "2560 × 1440" },
  { value: "3840x2160", label: "3840 × 2160 (4K)" },
];
const MODES: Option<DisplaySettings["fullscreen"]>[] = [
  { value: "", label: "Emulator default" },
  { value: "off", label: "Windowed" },
  { value: "borderless", label: "Borderless" },
  { value: "exclusive", label: "Exclusive" },
];
const RATES: Option<number>[] = [
  { value: -1, label: "Default" },
  { value: -2, label: "Match my monitor" },
  ...[30, 60, 90, 100, 120, 144, 165, 240].map((n) => ({ value: n, label: String(n) })),
  { value: 0, label: "Uncapped" },
];
const GUARDS: Option<number>[] = [
  { value: 0, label: "Off" },
  { value: 1, label: "Quick guard" },
  { value: 2, label: "Keep game speed" },
];

// The choices, with the saved value added when it is none of them (set in the file or in the game's F10 panel), so a save never changes it unasked.
function withSaved<T>(options: Option<T>[], saved: T, label: string): Option<T>[] {
  return options.some((o) => o.value === saved) ? options : [...options, { value: saved, label }];
}

function Choices<T extends string | number>({ title, options, value, onChange }: { title: string; options: Option<T>[]; value: T; onChange: (value: T) => void }) {
  return (
    <fieldset className="mb-5">
      <legend className="mb-2 text-sm font-semibold">{title}</legend>
      <div className="flex flex-wrap gap-2">
        {options.map((o) => (
          <label key={String(o.value)} className="cursor-pointer">
            <input type="radio" name={title} checked={o.value === value} onChange={() => onChange(o.value)} className="peer sr-only" />
            <span className="inline-flex h-9 items-center rounded-md border border-border px-4 text-sm text-foreground hover:bg-white/5 peer-checked:border-accent peer-checked:bg-accent peer-checked:text-[#17130b] peer-focus-visible:ring-2 peer-focus-visible:ring-accent peer-focus-visible:ring-offset-2 peer-focus-visible:ring-offset-background">
              {o.label}
            </span>
          </label>
        ))}
      </div>
    </fieldset>
  );
}

function Toggle({ title, hint, checked, onChange }: { title: string; hint: string; checked: boolean; onChange: (value: boolean) => void }) {
  return (
    <label className="mb-4 flex cursor-pointer items-start gap-3">
      <input type="checkbox" aria-label={title} checked={checked} onChange={(e) => onChange(e.target.checked)} className="mt-1 h-4 w-4 shrink-0 accent-[#d7b56d]" />
      <span>
        <span className="block text-sm font-semibold">{title}</span>
        <span className="block text-xs text-muted">{hint}</span>
      </span>
    </label>
  );
}

function settingsOf(s: DisplaySettings): DisplaySettings {
  return { width: s.width, height: s.height, fullscreen: s.fullscreen, fps: s.fps, guard: s.guard, floorFps: s.floorFps, showFps: s.showFps, fps60: s.fps60 };
}

export function DisplayScreen({ state, onAction, onBack, onOther }: DisplayScreenProps) {
  const [draft, setDraft] = useState<DisplaySettings | null>(state && settingsOf(state));
  const [floor, setFloor] = useState(state && state.floorFps > 0 ? String(state.floorFps) : "");
  // What the host has replaces what is shown, except after a save that failed: the choices stay, to try again.
  useEffect(() => {
    if (!state || state.error) return;
    setDraft(settingsOf(state));
    setFloor(state.floorFps > 0 ? String(state.floorFps) : "");
  }, [state]);

  const change = (part: Partial<DisplaySettings>) => setDraft((old) => old && { ...old, ...part });
  const floorFps = draft && draft.guard !== 0 && floor !== "" ? Number(floor) : 0;
  const floorBad = draft !== null && draft.guard !== 0 && floor !== "" && (floorFps < 10 || floorFps > 60);
  const next = draft && { ...draft, floorFps };
  const dirty = state !== null && next !== null && JSON.stringify(next) !== JSON.stringify(settingsOf(state));
  const can = (what: DisplayUnsupported) => !state?.unsupported?.includes(what);

  return (
    <main className="min-h-screen bg-background p-6 text-foreground">
      <h1 className="text-xl font-semibold">Display settings</h1>
      <p className="mb-6 mt-1 text-sm text-muted">They apply the next time you start the game.</p>
      {state && draft && next ? (
        <form
          className="max-w-3xl rounded-lg border border-border bg-card p-5"
          onSubmit={(e) => { e.preventDefault(); if (dirty && !floorBad) onAction({ type: "settings/save-display", payload: next }); }}
        >
          {can("size") ? (
            <Choices
              title="Render size"
              options={withSaved(SIZES, `${state.width}x${state.height}`, `${state.width} × ${state.height}`)}
              value={`${draft.width}x${draft.height}`}
              onChange={(size) => { const [width, height] = size.split("x").map(Number); change({ width, height }); }}
            />
          ) : null}
          <Choices title="Window mode" options={MODES} value={draft.fullscreen} onChange={(fullscreen) => change({ fullscreen })} />
          <Choices
            title="Frame rate target"
            options={withSaved(can("fpsMonitor") ? RATES : RATES.filter((r) => r.value !== -2), state.fps, String(state.fps))}
            value={draft.fps}
            onChange={(fps) => change({ fps })}
          />
          <Choices title="Keep game speed" options={GUARDS} value={draft.guard} onChange={(guard) => change({ guard })} />
          <div className="mb-5">
            <label htmlFor="floor" className="mb-2 block text-sm font-semibold">Lowest frame rate</label>
            <input
              id="floor"
              inputMode="numeric"
              placeholder="30"
              value={floor}
              disabled={draft.guard === 0}
              aria-invalid={floorBad}
              aria-describedby="floor-note"
              onChange={(e) => setFloor(e.target.value.replace(/\D/g, "").slice(0, 3))}
              className="h-9 w-24 rounded-md border border-border bg-background px-3 text-sm focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent disabled:opacity-50"
            />
            <p id="floor-note" className={floorBad ? "mt-1 text-xs text-accent" : "mt-1 text-xs text-muted"}>
              {floorBad ? "This must be a whole number from 10 to 60, or empty." : "10 to 60. Empty uses 30. Used with Quick guard or Keep game speed."}
            </p>
          </div>
          <Toggle title="Show the frame rate" hint="A counter in the corner of the game" checked={draft.showFps} onChange={(showFps) => change({ showFps })} />
          {can("fps60") ? (
            <Toggle
              title="Frame rate above 30 (experimental)"
              hint="Uses the 60 Hz game clock so the in-game frame-rate setting can go above 30. Known issue: a crash in the first mission between the Breach and the Divide (#662)."
              checked={draft.fps60}
              onChange={(fps60) => change({ fps60 })}
            />
          ) : null}
          <p className="mb-5 text-xs text-muted">
            The game was made for 30 fps. A higher target uses the emulator's engine clock: "Quick guard" is recommended if the game runs in slow motion
            below your target, and "Keep game speed" keeps game time at real time.
            {can("size") ? " 1920 × 1080 is recommended; higher render sizes can misalign the Director UI." : ""}
          </p>
          <div className="flex flex-wrap items-center gap-3">
            <Button type="submit" disabled={!dirty || floorBad}>Save</Button>
            <Button variant="outline" onClick={onBack}>{dirty ? "Cancel" : "Back"}</Button>
            <Button variant="outline" disabled={dirty} onClick={onOther}>Other settings</Button>
            <p role="status" className="text-sm">{state.error || (state.saved && !dirty ? "Saved." : "")}</p>
          </div>
        </form>
      ) : (
        <div className="flex flex-wrap items-center gap-3">
          <p role="status" className="text-sm text-muted">Reading your settings...</p>
          <Button variant="outline" onClick={onBack}>Back</Button>
        </div>
      )}
    </main>
  );
}
