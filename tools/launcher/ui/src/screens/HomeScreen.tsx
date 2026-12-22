// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useState } from "react";
import { Button } from "@/components/ui/button";
import { LANGUAGES, type ClientAction, type HomeTarget, type InfoState, type PlayMode, type TestSession } from "@/bridge/messages";
import { FriendsPanel, type FriendsView } from "./FriendsPanel";

interface HomeScreenProps {
  info: InfoState;
  friends: FriendsView;
  releaseLabel: string;
  testerMode?: boolean;  // a tester release: Setup, the reports and the update check are its buttons (as on the old home)
  onAction: (action: ClientAction) => void;
}

const panels: { key: "rotation" | "players" | "status" | "news"; title: string }[] = [
  { key: "rotation", title: "This week" },
  { key: "players", title: "Players online" },
  { key: "status", title: "Server status" },
  { key: "news", title: "News" },
];

const selectClass =
  "h-8 rounded-md border border-border bg-background px-2 text-foreground focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent";

function Choice({ title, text, playLabel = "Play", onPlay, extra, children }: { title: string; text: string; playLabel?: string; onPlay: () => void; extra?: { label: string; onPlay: () => void }; children?: React.ReactNode }) {
  return (
    <div className="rounded-lg border border-border bg-card p-5">
      <h2 className="text-lg font-semibold">{title}</h2>
      <p className="mb-4 mt-1 text-sm text-muted">{text}</p>
      {children}
      <div className="flex flex-wrap gap-3">
        <Button aria-label={`Play: ${title}`} onClick={onPlay}>{playLabel}</Button>
        {extra ? <Button aria-label={`Play: ${extra.label}`} variant="outline" onClick={extra.onPlay}>Play on This PC</Button> : null}
      </div>
    </div>
  );
}

// The languages to offer: the ones this copy of the game has data for (when the host says), else every shipped one. The saved language stays
// in the list, marked, when the copy lacks it, so the box never shows a language that is not the one that will be used.
export function languageChoices(info: InfoState): { id: number; name: string }[] {
  if (!info.languages || info.languages.length === 0) return LANGUAGES;   // not known (or none found): never an empty box
  const have = LANGUAGES.filter((l) => info.languages!.includes(l.id));
  const saved = LANGUAGES.find((l) => l.id === info.language);
  return saved && !have.includes(saved) ? [...have, { id: saved.id, name: `${saved.name} (not in your copy of the game)` }] : have;
}

export function HomeScreen({ info, friends, releaseLabel, testerMode = true, onAction }: HomeScreenProps) {
  const [session, setSession] = useState<TestSession>("orbit");
  const [activity, setActivity] = useState("");
  const play = (mode: PlayMode) => {
    const n = Number.parseInt(activity, 10);
    onAction({
      type: "home/play",
      payload: mode !== "test" && mode !== "test-this-pc" ? { mode } : session === "mission1" && n > 0 ? { mode, session, activity: n } : { mode, session },
    });
  };
  const playLabel = testerMode && info.setupNext ? info.setupNext : "Play";  // a pending Setup step is what Play does (the host runs it)
  const open = (target: HomeTarget) => onAction({ type: "home/open", payload: { target } });
  const tools: { target: HomeTarget; label: string; tester: boolean }[] = [
    { target: "settings", label: "Options", tester: false },
    { target: "setup", label: info.setup || "Setup", tester: true },
    { target: "report-send", label: "Send report", tester: true },
    { target: "report-save", label: "Save report", tester: true },
    { target: "known-issues", label: "Known issues", tester: false },
  ];
  return (
    <main className="min-h-screen bg-background p-6 text-foreground">
      <h1 className="mb-4 text-xl font-semibold">Project Tiger</h1>
      <nav aria-label="Launcher" className="mb-6 flex flex-wrap gap-2">
        {tools.filter((t) => testerMode || !t.tester).map((t) => (
          <Button key={t.target} size="sm" variant="outline" onClick={() => open(t.target)}>{t.label}</Button>
        ))}
        {testerMode && info.setupState ? <span className="self-center text-sm text-muted">{info.setupState}</span> : null}
      </nav>
      {testerMode && info.setupNext ? (
        <p className="mb-6 text-sm">Next: {info.setupNext}. {info.setupHint}</p>
      ) : null}
      <div className="grid gap-6 lg:grid-cols-[1fr_20rem]">
        <section aria-label="Ways to play" className="flex flex-col gap-4">
          <Choice title="Our servers" playLabel={playLabel} text="Play online on the hosted servers, together with other Guardians." onPlay={() => play("ours")} />
          <Choice title="Our servers, hosted on this PC" playLabel={playLabel} text="The same game, run entirely on this PC." onPlay={() => play("this-pc")} />
          <Choice
            title="Test server"
            playLabel={playLabel}
            text="For testing new builds. It has its own Guardian. Every test feature is here and nowhere else."
            onPlay={() => play("test")}
            extra={{ label: "Test server on This PC", onPlay: () => play("test-this-pc") }}
          >
            <div className="mb-4 flex flex-wrap items-center gap-4 text-sm text-muted">
              <label className="flex items-center gap-2">
                Session
                <select value={session} onChange={(e) => setSession(e.target.value as TestSession)} className={selectClass}>
                  <option value="orbit">Orbit</option>
                  <option value="mission1">Missions and strikes</option>
                  <option value="tower">The Tower</option>
                </select>
              </label>
              {session === "mission1" ? (
                <label className="flex items-center gap-2">
                  Activity number
                  <input
                    inputMode="numeric"
                    value={activity}
                    onChange={(e) => setActivity(e.target.value.replace(/\D/g, "").slice(0, 5))}
                    className={`${selectClass} w-24`}
                  />
                </label>
              ) : null}
            </div>
            <fieldset className="mb-4 rounded-md border border-border p-3">
              <legend className="px-1 text-sm font-semibold text-foreground">Test tools</legend>
              <div className="flex flex-wrap items-center gap-4 text-sm">
                <label className="flex items-center gap-2">
                  <input
                    type="checkbox"
                    checked={info.teleport}
                    onChange={(e) => onAction({ type: "tools/teleport", payload: { enabled: e.target.checked } })}
                    className="h-4 w-4 accent-[#d7b56d]"
                  />
                  F10 test teleport
                </label>
                <Button size="sm" variant="outline" onClick={() => onAction({ type: "tools/open-items" })}>Open item manager</Button>
              </div>
            </fieldset>
            <Button size="sm" variant="outline" disabled={info.activitiesWhy !== ""} aria-describedby={info.activitiesWhy ? "activities-why" : undefined} onClick={() => open("activities")}>Missions &amp; strikes</Button>
            {/* The hosted Test servers only, so a button and not a Session option (This PC shares that list). */}
            <Button size="sm" variant="outline" className="ml-2" onClick={() => onAction({ type: "home/play", payload: { mode: "test", session: "test-together" } })}>Play together</Button>
            <p id="activities-why" className={info.activitiesWhy ? "mb-4 mt-1 text-xs text-muted" : "sr-only"}>{info.activitiesWhy}</p>
          </Choice>
        </section>
        <aside aria-label="Information" className="flex flex-col gap-3">
          {panels.map((p) => (
            <section key={p.key} aria-labelledby={`panel-${p.key}`} className="rounded-lg border border-border bg-card p-4">
              <h2 id={`panel-${p.key}`} className="text-sm font-semibold">{p.title}</h2>
              <p className={info[p.key] ? "mt-1 text-sm" : "mt-1 text-sm text-muted"}>{info[p.key] || "Not available"}</p>
            </section>
          ))}
          <section aria-labelledby="panel-language" className="rounded-lg border border-border bg-card p-4">
            <h2 id="panel-language" className="text-sm font-semibold">Game language</h2>
            <select
              aria-label="Language"
              value={info.language}
              onChange={(e) => onAction({ type: "settings/set-language", payload: { id: Number(e.target.value) } })}
              className={`${selectClass} mt-2`}
            >
              {languageChoices(info).map((l) => <option key={l.id} value={l.id}>{l.name}</option>)}
            </select>
            <p className="mt-2 text-xs text-muted">{info.languages && info.languages.length > 0
              ? "Only the languages your copy of the game has are listed."
              : "The game shows this language only if your copy of the game includes it."}</p>
          </section>
          <FriendsPanel view={friends} onAction={onAction} />
        </aside>
      </div>
      <p className="mt-6 text-xs text-muted">{releaseLabel}</p>
    </main>
  );
}
