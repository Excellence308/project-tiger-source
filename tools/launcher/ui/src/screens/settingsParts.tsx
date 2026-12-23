// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// What the settings pages share: the frame with the tabs, the row of choices, the switch and the Save row.
import type { ReactNode } from "react";
import { Button } from "@/components/ui/button";

export const SETTINGS_TABS = [{ id: "display", label: "Display" }, { id: "controls", label: "Controls" }, { id: "game", label: "Game" }, { id: "servers", label: "Servers" }] as const;
export type SettingsTab = (typeof SETTINGS_TABS)[number]["id"];

// What every settings page gets from the app.
export interface SettingsNav {
  servers: boolean;            // the Servers page is there (InitState.serversPage)
  onTab: (tab: SettingsTab) => void;
  onBack: () => void;
  onOther: () => void;         // the launcher's own Settings screen, for the groups that have no page here yet
}

export interface Option<T> { value: T; label: string }

// `dirty`: the page has changes that are not saved. The tabs wait for Save or Cancel, so none is lost by a click.
export function SettingsFrame({ tab, dirty, ready, nav, onSave, note = "They apply the next time you start the game.", children }: { tab: SettingsTab; dirty: boolean; ready: boolean; nav: SettingsNav; onSave: () => void; note?: string; children: ReactNode }) {
  return (
    <main className="min-h-screen bg-background p-6 text-foreground">
      <h1 className="text-xl font-semibold">Settings</h1>
      <p className="mb-4 mt-1 text-sm text-muted">{note}</p>
      <nav aria-label="Settings" className="mb-4 flex flex-wrap gap-2">
        {SETTINGS_TABS.filter((t) => t.id !== "servers" || nav.servers).map((t) => (
          <Button
            key={t.id}
            size="sm"
            variant={t.id === tab ? "default" : "outline"}
            aria-current={t.id === tab ? "page" : undefined}
            disabled={dirty && t.id !== tab}
            onClick={() => { if (t.id !== tab) nav.onTab(t.id); }}
          >
            {t.label}
          </Button>
        ))}
        <Button size="sm" variant="outline" disabled={dirty} onClick={nav.onOther}>Other settings</Button>
      </nav>
      {ready ? (
        <form className="max-w-3xl rounded-lg border border-border bg-card p-5" onSubmit={(e) => { e.preventDefault(); onSave(); }}>{children}</form>
      ) : (
        <div className="flex flex-wrap items-center gap-3">
          <p role="status" className="text-sm text-muted">Reading your settings...</p>
          <Button variant="outline" onClick={nav.onBack}>Back</Button>
        </div>
      )}
    </main>
  );
}

// Save, then Cancel (puts the saved values back) while something is changed and Back when nothing is.
export function SaveRow({ dirty, valid, state, onCancel, onBack }: { dirty: boolean; valid: boolean; state: { saved: boolean; error: string }; onCancel: () => void; onBack: () => void }) {
  return (
    <div className="flex flex-wrap items-center gap-3">
      <Button type="submit" disabled={!dirty || !valid}>Save</Button>
      {dirty ? <Button key="cancel" variant="outline" onClick={onCancel}>Cancel</Button> : <Button key="back" variant="outline" onClick={onBack}>Back</Button>}
      <p role="status" className="text-sm">{state.error || (dirty ? "You have unsaved changes." : state.saved ? "Saved." : "")}</p>
    </div>
  );
}

export function Choices<T extends string | number>({ title, options, value, onChange }: { title: string; options: Option<T>[]; value: T; onChange: (value: T) => void }) {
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

export function Toggle({ title, hint, checked, disabled = false, onChange }: { title: string; hint: string; checked: boolean; disabled?: boolean; onChange: (value: boolean) => void }) {
  return (
    <label className={`mb-4 flex items-start gap-3 ${disabled ? "opacity-50" : "cursor-pointer"}`}>
      <input type="checkbox" aria-label={title} checked={checked} disabled={disabled} onChange={(e) => onChange(e.target.checked)} className="mt-1 h-4 w-4 shrink-0 accent-[#d7b56d]" />
      <span>
        <span className="block text-sm font-semibold">{title}</span>
        <span className="block text-xs text-muted">{hint}</span>
      </span>
    </label>
  );
}
