// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import { listenToHost, postClientAction } from "@/bridge/host";
import { parseHostMessage, type ClientAction, type DisplayState, type InfoState, type InitState, type UpdateState } from "@/bridge/messages";
import { DisplayScreen } from "@/screens/DisplayScreen";
import { noFriends, type FriendsView } from "@/screens/FriendsPanel";
import { HomeScreen } from "@/screens/HomeScreen";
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
  });
  const [update, setUpdate] = useState<UpdateState>(initialUpdate);
  const [info, setInfo] = useState<InfoState | null>(null);  // set once the host sends state/info: the home screen
  const [friends, setFriends] = useState<FriendsView>(noFriends);

  const [display, setDisplay] = useState<DisplayState | null>(null);
  const [settingsOpen, setSettingsOpen] = useState(false);

  useEffect(() => listenToHost((raw) => {
    const message = parseHostMessage(raw);
    if (message?.type === "init") setInit(message.payload);
    if (message?.type === "state/update") { setUpdate(message.payload); setInfo(null); }
    if (message?.type === "state/info") setInfo(message.payload);
    if (message?.type === "state/display") setDisplay(message.payload);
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
  // Options opens the settings that have a page here; "Other settings" on it opens the launcher's own screen for the rest.
  const homeAction = (action: ClientAction) => {
    if (action.type !== "home/open" || action.payload.target !== "settings") return postClientAction(action);
    setDisplay(null);
    setSettingsOpen(true);
    postClientAction({ type: "settings/get-display" });
  };
  const openOther = () => { setSettingsOpen(false); postClientAction({ type: "home/open", payload: { target: "settings" } }); };
  if (info && settingsOpen) return <DisplayScreen state={display} onAction={postClientAction} onBack={() => setSettingsOpen(false)} onOther={openOther} />;
  if (info) return <HomeScreen info={info} friends={friends} releaseLabel={init.releaseLabel} testerMode={init.testerMode} onAction={homeAction} />;
  return <UpdateScreen state={update} releaseLabel={init.releaseLabel} onAction={postClientAction} />;
}
