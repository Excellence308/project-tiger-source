// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import { useEffect, useState } from "react";
import { listenToHost, postClientAction } from "@/bridge/host";
import { parseHostMessage, type InfoState, type InitState, type UpdateState } from "@/bridge/messages";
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

  useEffect(() => listenToHost((raw) => {
    const message = parseHostMessage(raw);
    if (message?.type === "init") setInit(message.payload);
    if (message?.type === "state/update") { setUpdate(message.payload); setInfo(null); }
    if (message?.type === "state/info") setInfo(message.payload);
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
  if (info) return <HomeScreen info={info} friends={friends} releaseLabel={init.releaseLabel} testerMode={init.testerMode} onAction={postClientAction} />;
  return <UpdateScreen state={update} releaseLabel={init.releaseLabel} onAction={postClientAction} />;
}
