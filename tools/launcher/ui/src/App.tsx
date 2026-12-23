// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import { listenToHost, postClientAction } from "@/bridge/host";
import { parseHostMessage, type ClientAction, type ControlsState, type DisplayState, type GameState, type ServersState, type InfoState, type InitState, type UpdateState } from "@/bridge/messages";
import { ControlsScreen } from "@/screens/ControlsScreen";
import { DisplayScreen } from "@/screens/DisplayScreen";
import { GameScreen } from "@/screens/GameScreen";
import { noFriends, type FriendsView } from "@/screens/FriendsPanel";
import { HomeScreen } from "@/screens/HomeScreen";
import { ServersScreen } from "@/screens/ServersScreen";
import type { SettingsNav, SettingsTab } from "@/screens/settingsParts";
import { UpdateScreen } from "@/screens/UpdateScreen";

const initialUpdate: UpdateState = {
  phase: "checking",
  step: "download",
  done: 0,
  total: 0,
  progressPct: -1,
  target: "",
  failure: "",
  title: "Checking for updates...",
  detail: "Seeing if a newer release is available.",
};

export default function App() {
  const [init, setInit] = useState<InitState>({
    version: "",
    releaseLabel: "Project Tiger",
    testerMode: true,
    serversMode: "hosted",
    serversPage: false,
  });
  const [update, setUpdate] = useState<UpdateState>(initialUpdate);
  const [info, setInfo] = useState<InfoState | null>(null);  // set once the host sends state/info: the home screen
  const [friends, setFriends] = useState<FriendsView>(noFriends);

  const [display, setDisplay] = useState<DisplayState | null>(null);
  const [controls, setControls] = useState<ControlsState | null>(null);
  const [game, setGame] = useState<GameState | null>(null);
  const [servers, setServers] = useState<ServersState | null>(null);
  const [tab, setTab] = useState<SettingsTab | null>(null);  // the settings page that is open; null: the home

  useEffect(() => listenToHost((raw) => {
    const message = parseHostMessage(raw);
    if (message?.type === "init") setInit(message.payload);
    if (message?.type === "state/update") { setUpdate(message.payload); setInfo(null); }
    if (message?.type === "state/info") setInfo(message.payload);
    if (message?.type === "state/display") setDisplay(message.payload);
    if (message?.type === "state/controls") setControls(message.payload);
    if (message?.type === "state/game") setGame(message.payload);
    if (message?.type === "state/servers") setServers(message.payload);
    if (message?.type === "state/friends") {
      const p = message.payload;
      setFriends((old) => (p.friends
        ? { loaded: true, friends: p.friends, incoming: p.incoming ?? [], outgoing: p.outgoing ?? [], error: p.error }
        : { ...old, loaded: true, error: p.error }));
    }
  }), []);

  useEffect(() => { postClientAction({ type: "ui/ready" }); }, []);
  const home = info !== null;
  useEffect(() => { if (home) postClientAction({ type: "friends/action", payload: { op: "refresh" } }); }, [home]);
  // Options opens the settings that have a page here; "Other settings" on them opens the launcher's own screen for the rest. A page asks for
  // its values each time it opens, since that screen or the game's F10 panel may have changed them.
  const openTab = (next: SettingsTab) => {
    setDisplay(null);
    setControls(null);
    setGame(null);
    setServers(null);
    setTab(next);
    postClientAction({ type: `settings/get-${next}` });
  };
  const homeAction = (action: ClientAction) => {
    if (action.type === "home/open" && action.payload.target === "settings") openTab("display");
    else postClientAction(action);
  };
  const nav: SettingsNav = {
    servers: init.serversPage,
    onTab: openTab,
    onBack: () => setTab(null),
    onOther: () => { setTab(null); postClientAction({ type: "home/open", payload: { target: "settings" } }); },
  };
  if (info && tab === "display") return <DisplayScreen state={display} onAction={postClientAction} nav={nav} />;
  if (info && tab === "controls") return <ControlsScreen state={controls} onAction={postClientAction} nav={nav} />;
  if (info && tab === "game") return <GameScreen state={game} onAction={postClientAction} nav={nav} />;
  if (info && tab === "servers") return <ServersScreen state={servers} onAction={postClientAction} nav={nav} />;
  if (info) return <HomeScreen info={info} friends={friends} releaseLabel={init.releaseLabel} testerMode={init.testerMode} onAction={homeAction} />;
  return <UpdateScreen state={update} releaseLabel={init.releaseLabel} onAction={postClientAction} />;
}
