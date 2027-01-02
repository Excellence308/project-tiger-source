// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useState } from "react";
import { Button } from "@/components/ui/button";
import { LANGUAGES, type ClanUpdate, type ClientAction, type HomeTarget, type InfoState, type PlayMode, type StartSession } from "@/bridge/messages";
import { ClanPanel } from "./ClanPanel";
import { FriendsPanel, type FriendsView } from "./FriendsPanel";

interface HomeScreenProps {
  info: InfoState;
  friends: FriendsView;
  clan?: ClanUpdate | null;
  releaseLabel: string;
  testerMode?: boolean;  // a tester release: Setup, the reports and the update check are its buttons (as on the old home)
  choice: PlayMode | null;  // picked since the launcher opened; null: the last Play's
  onChoice: (mode: PlayMode) => void;
  onAction: (action: ClientAction) => void;
  onEvents: () => void;  // the patrols' events, a page that needs no host
}

const SERVERS: { mode: PlayMode; title: string; text: string }[] = [
  { mode: "ours", title: "Our servers", text: "The game online, together with everybody." },
  { mode: "this-pc", title: "This PC", text: "The same game on your own computer, just for you, with every mod and tool." },
];

const panels: { key: "rotation" | "news"; title: string }[] = [
  { key: "rotation", title: "This week" },
  { key: "news", title: "News" },
];

const selectClass =
  "h-8 rounded-md border border-border bg-background px-2 text-foreground focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent";
const ring = "peer-focus-visible:ring-2 peer-focus-visible:ring-accent peer-focus-visible:ring-offset-2 peer-focus-visible:ring-offset-background";

// The languages to offer: the ones this copy of the game has data for (when the host says), else every shipped one. The saved language stays
// in the list, marked, when the copy lacks it, so the box never shows a language that is not the one that will be used.
export function languageChoices(info: InfoState): { id: number; name: string }[] {
  if (!info.languages || info.languages.length === 0) return LANGUAGES;   // not known (or none found): never an empty box
  const have = LANGUAGES.filter((l) => info.languages!.includes(l.id));
  const saved = LANGUAGES.find((l) => l.id === info.language);
  return saved && !have.includes(saved) ? [...have, { id: saved.id, name: `${saved.name} (not in your copy of the game)` }] : have;
}

export function HomeScreen({ info, friends, clan = null, releaseLabel, testerMode = true, choice, onChoice, onAction, onEvents }: HomeScreenProps) {
  const [social, setSocial] = useState(false);  // the second tab
  const [session, setSession] = useState<StartSession>("orbit");
  const local = (choice ?? info.playMode) === "this-pc";
  const server = SERVERS[local ? 1 : 0];
  const play = () => onAction({ type: "home/play", payload: local ? { mode: "this-pc", session } : { mode: "ours" } });
  const open = (target: HomeTarget) => onAction({ type: "home/open", payload: { target } });
  const tools: { target: HomeTarget; label: string; tester: boolean }[] = [
    { target: "settings", label: "Options", tester: false },
    { target: "setup", label: info.setup || "Setup", tester: true },
    { target: "report-send", label: "Send report", tester: true },
    { target: "known-issues", label: "Known issues", tester: false },
  ];
  const step = testerMode ? info.setupNext : "";  // a pending Setup step is what Play does (the host runs it)
  return (
    <main className="min-h-screen bg-background p-6 text-foreground">
      <header className="mb-6 flex flex-wrap items-center gap-x-6 gap-y-3">
        <h1 className="flex items-center gap-3 text-xl font-semibold">
          <img src="/assets/mark.png" alt="" className="h-10 w-10" />
          Project Tiger
        </h1>
        <nav aria-label="Pages" className="flex gap-2">
          <Button size="sm" variant={social ? "outline" : "default"} aria-current={social ? undefined : "page"} onClick={() => setSocial(false)}>Play</Button>
          <Button size="sm" variant={social ? "default" : "outline"} aria-current={social ? "page" : undefined} onClick={() => setSocial(true)}>Friends and news</Button>
        </nav>
        <nav aria-label="Launcher" className="ml-auto flex flex-wrap gap-2">
          {tools.filter((t) => testerMode || !t.tester).map((t) => (
            <Button key={t.target} size="sm" variant="outline" onClick={() => open(t.target)}>{t.label}</Button>
          ))}
        </nav>
      </header>
      {social ? (
        <div className="grid items-start gap-4 md:grid-cols-2">
          <div className="flex flex-col gap-4">
            {panels.map((p) => (
              <section key={p.key} aria-labelledby={`panel-${p.key}`} className="rounded-lg border border-border bg-card p-4">
                <h2 id={`panel-${p.key}`} className="text-sm font-semibold">{p.title}</h2>
                <p className={info[p.key] ? "mt-1 text-sm" : "mt-1 text-sm text-muted"}>{info[p.key] || "Nothing to show right now."}</p>
              </section>
            ))}
            <div className="flex flex-wrap gap-2">
              <Button size="sm" variant="outline" onClick={onEvents}>Events</Button>
              {testerMode ? <Button size="sm" variant="outline" onClick={() => open("report-save")}>Save report</Button> : null}
            </div>
          </div>
          <div className="flex flex-col gap-4">
            <FriendsPanel view={friends} onAction={onAction} />
            <ClanPanel view={clan} onAction={onAction} />
          </div>
        </div>
      ) : (
        <>
          <fieldset className="grid gap-3 sm:grid-cols-2">
            <legend className="sr-only">Where to play</legend>
            {SERVERS.map((s) => (
              <label key={s.mode} className="cursor-pointer">
                <input
                  type="radio"
                  name="server"
                  aria-label={s.title}
                  aria-describedby={`about-${s.mode}`}
                  checked={s === server}
                  onChange={() => onChoice(s.mode)}
                  className="peer sr-only"
                />
                <span className={`block h-full rounded-lg border-2 border-border bg-card p-4 hover:bg-white/5 peer-checked:border-accent ${ring}`}>
                  <span className="block text-lg font-semibold">{s.title}</span>
                  <span id={`about-${s.mode}`} className="mt-1 block text-sm text-muted">{s.text}</span>
                </span>
              </label>
            ))}
          </fieldset>
          <Button className="mt-6 h-14 min-w-64 px-10 text-lg" onClick={play}>{step || `Play on ${server.title}`}</Button>
          {step ? <p className="mt-3 text-sm">{info.setupHint}</p> : null}
          <p className="mt-3 text-sm text-muted">{[info.status && `Our servers: ${info.status.toLowerCase()}`, info.players].filter(Boolean).join(" · ") || "Looking for our servers..."}</p>
          {info.news ? <p className="mt-2 text-sm">{info.news}</p> : null}
          {local ? (
            <details className="mt-5 rounded-lg border border-border bg-card p-4 text-sm">
              <summary className="cursor-pointer rounded font-semibold focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent">Tools</summary>
              <div className="mt-4 flex flex-wrap items-center gap-4">
                <label className="flex items-center gap-2">
                  Start
                  <select value={session} onChange={(e) => setSession(e.target.value as StartSession)} className={selectClass}>
                    <option value="orbit">In orbit</option>
                    <option value="mission1">In the first mission</option>
                  </select>
                </label>
                <Button size="sm" variant="outline" onClick={() => open("activities")}>Missions &amp; strikes</Button>
                <Button size="sm" variant="outline" onClick={() => onAction({ type: "tools/open-tim" })}>Open TIM</Button>
                <Button size="sm" variant="outline" onClick={() => onAction({ type: "tools/open-items" })}>Give items</Button>
                <Button size="sm" variant="outline" onClick={() => onAction({ type: "tools/open-sandbox" })}>Mission sandbox</Button>
                <label className="flex items-center gap-2">
                  <input
                    type="checkbox"
                    checked={info.teleport}
                    onChange={(e) => onAction({ type: "tools/teleport", payload: { enabled: e.target.checked } })}
                    className="h-4 w-4 accent-[#d7b56d]"
                  />
                  Test teleport ({info.teleportKey})
                </label>
              </div>
            </details>
          ) : null}
          <footer className="mt-6 flex flex-wrap items-center gap-x-4 gap-y-2 text-xs text-muted">
            <label className="flex items-center gap-2">
              Game language
              <select value={info.language} onChange={(e) => onAction({ type: "settings/set-language", payload: { id: Number(e.target.value) } })} className={selectClass}>
                {languageChoices(info).map((l) => <option key={l.id} value={l.id}>{l.name}</option>)}
              </select>
            </label>
            {info.languages && info.languages.length > 0 ? null : <span>The game shows this language only if your copy of the game includes it.</span>}
            <span className="ml-auto">{[testerMode && info.setupState, releaseLabel].filter(Boolean).join(" · ")}</span>
          </footer>
        </>
      )}
    </main>
  );
}
