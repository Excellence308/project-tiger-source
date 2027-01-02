// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import { Button } from "@/components/ui/button";
import { guardianNameOk, type ClientAction, type GuardianServer, type ServersState } from "@/bridge/messages";
import { Choices, SettingsFrame, type Option, type SettingsNav } from "./settingsParts";

interface ServersScreenProps {
  state: ServersState | null;  // null until the host answers settings/get-servers
  onAction: (action: ClientAction) => void;
  nav: SettingsNav;
}

const GUARDIANS: Option<GuardianServer>[] = [
  { value: "ours", label: "Our servers" },
  { value: "this-pc", label: "This PC" },
];

const SERVERS: Option<ServersState["servers"]>[] = [
  { value: "hosted", label: "Our servers (recommended)" },
  { value: "local", label: "This PC" },
];

export function ServersScreen({ state, onAction, nav }: ServersScreenProps) {
  const [name, setName] = useState(state?.guardian ?? "");
  const [sure, setSure] = useState(false);      // "Start over" was pressed: are you sure?
  const [asking, setAsking] = useState(false);  // a new name is with the servers
  const saved = state?.guardian ?? "";
  // Which Guardian "Start over" is about: the one picked, else the one of the servers Setup prepares.
  const [chosen, setChosen] = useState<GuardianServer | null>(null);
  const picked = chosen ?? (state?.servers === "local" ? "this-pc" : "ours");
  const guardian: GuardianServer = picked === "this-pc" && state?.thisPcWhy ? "ours" : picked;
  const where = GUARDIANS.find((g) => g.value === guardian)!.label;
  // Every answer ends the wait. Only a new name on the host replaces the box: a refused one stays, to correct it, and so does one half typed
  // while the servers are switched.
  useEffect(() => { setAsking(false); setSure(false); }, [state]);
  useEffect(() => { setName(saved); }, [saved]);
  const changed = state !== null && saved !== "" && name !== saved;
  const canSave = changed && guardianNameOk(name) && !asking;
  const rename = () => { if (canSave) { setAsking(true); onAction({ type: "settings/rename-guardian", payload: { name } }); } };

  return (
    <SettingsFrame tab="servers" dirty={changed} ready={state !== null} nav={nav} onSave={rename} note="These apply at once.">
      {state ? (
        <>
          <Choices
            title="Servers"
            options={SERVERS.map((s) => ({ ...s, why: s.value === "local" ? state.thisPcWhy : "" }))}
            value={state.servers}
            onChange={(servers) => onAction({ type: "settings/set-servers", payload: { servers } })}
          />
          <p className="-mt-3 mb-5 text-xs text-muted">
            {state.thisPcWhy ? "" : "\"This PC\" needs prepared game data. "}Setup prepares what is chosen here. It is the same choice as
            on the home screen.
          </p>
          <section aria-label="Play on another PC" className="mb-5">
            <h2 className="mb-2 text-sm font-semibold">Play on another PC</h2>
            <Button variant="outline" onClick={() => onAction({ type: "settings/sign-in" })}>Sign in with Discord</Button>
            <p className="mt-1 text-xs text-muted">Brings your Guardian to another PC, and for friends and clans. You can play without it.</p>
          </section>
          <div className="mb-5">
            <label htmlFor="guardian" className="mb-2 block text-sm font-semibold">Guardian name</label>
            {saved === "" ? (
              <p className="text-sm text-muted">You choose a name the first time you play on our servers.</p>
            ) : (
              <>
                <div className="flex flex-wrap items-center gap-3">
                  <input
                    id="guardian"
                    value={name}
                    maxLength={16}
                    autoComplete="off"
                    spellCheck={false}
                    disabled={asking || state.renameWhy !== ""}
                    aria-invalid={changed && !guardianNameOk(name)}
                    aria-describedby="guardian-note"
                    onChange={(e) => setName(e.target.value.trim())}
                    className="h-9 w-56 rounded-md border border-border bg-background px-3 text-sm focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent disabled:opacity-50"
                  />
                  <Button type="submit" disabled={!canSave}>Change name</Button>
                  {changed ? <Button variant="outline" disabled={asking} onClick={() => setName(saved)}>Cancel</Button> : null}
                </div>
                <p id="guardian-note" className={changed && !guardianNameOk(name) ? "mt-1 text-xs text-accent" : "mt-1 text-xs text-muted"}>
                  {state.renameWhy || "The name other players see on our servers. 3 to 16 letters, digits, _ or -."}
                </p>
              </>
            )}
          </div>
          <section aria-label="New Guardian" className="mb-5">
            <Choices
              title="New Guardian"
              options={GUARDIANS.map((g) => ({ ...g, why: g.value === "this-pc" ? state.thisPcWhy : "" }))}
              value={guardian}
              onChange={(g) => { setSure(false); setChosen(g); }}
            />
            {sure ? (
              <div role="alertdialog" aria-labelledby="sure" aria-describedby="sure-text" className="rounded-md border border-accent p-4">
                <h3 id="sure" className="text-sm font-semibold">Start over on {where}?</h3>
                <p id="sure-text" className="mb-3 mt-1 text-sm text-muted">
                  {guardian === "this-pc" ? (
                    <>Every Guardian you have on {where}, with the vault, is set aside, and the next Play there opens character creation. Nothing is deleted, and your Guardians on Our servers stay as they are.</>
                  ) : (
                    <>Your Guardians, their gear, progress and vault on {where} start again, and the next Play there opens character creation. Your name and friends stay. An operator can undo this.</>
                  )}
                </p>
                <div className="flex flex-wrap gap-3">
                  <Button autoFocus onClick={() => setSure(false)}>Keep my Guardian</Button>
                  <Button variant="outline" onClick={() => { setSure(false); onAction({ type: "settings/start-over", payload: { confirmed: true, server: guardian } }); }}>Start over</Button>
                </div>
              </div>
            ) : (
              <Button variant="outline" disabled={state.resetWhy !== ""} aria-describedby={state.resetWhy ? "reset-why" : undefined} onClick={() => setSure(true)}>
                Start over on {where}...
              </Button>
            )}
            {state.resetWhy ? <p id="reset-why" className="mt-1 text-xs text-muted">{state.resetWhy}</p> : null}
          </section>
          <div className="flex flex-wrap items-center gap-3">
            <Button variant="outline" onClick={nav.onBack}>Back</Button>
            <p role="status" className="text-sm">{asking ? "Asking the servers..." : state.error || (changed ? "" : state.notice)}</p>
          </div>
        </>
      ) : null}
    </SettingsFrame>
  );
}
