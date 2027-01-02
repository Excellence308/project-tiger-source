// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen } from "@testing-library/react";
import { useState } from "react";
import { afterEach, describe, expect, it, vi } from "vitest";
import { HomeScreen } from "./HomeScreen";
import { noFriends, type FriendsView } from "./FriendsPanel";
import type { ClientAction, InfoState, PlayMode } from "@/bridge/messages";

afterEach(cleanup);
const onEvents = vi.fn();

const info: InfoState = { rotation: "", players: "", status: "", news: "Servers restart soon", teleport: false, teleportKey: "F1", language: 1, setup: "Setup 5 of 5", setupState: "Setup complete", setupNext: "", setupHint: "", playMode: "" };
const friends: FriendsView = {
  loaded: true,
  friends: [{ name: "Ada", online: true }],
  incoming: ["Bob"],
  outgoing: ["Cyd"],
  error: "",
};

const text = (name: string) => screen.getByRole("button", { name });
const radio = (name: string) => screen.getByRole<HTMLInputElement>("radio", { name });

// The page as App shows it: the choice is kept outside.
function Home({ onAction = vi.fn(), view = noFriends, more = {}, testerMode = true }: { onAction?: (a: ClientAction) => void; view?: FriendsView; more?: Partial<InfoState>; testerMode?: boolean }) {
  const [choice, setChoice] = useState<PlayMode | null>(null);
  return <HomeScreen info={{ ...info, ...more }} friends={view} releaseLabel="" testerMode={testerMode} choice={choice} onChoice={setChoice} onAction={onAction} onEvents={onEvents} />;
}

describe("Where to play", () => {
  it("is one choice and one Play button, Our servers first", () => {
    const onAction = vi.fn();
    render(<Home onAction={onAction} />);
    expect(radio("Our servers").checked).toBe(true);
    fireEvent.click(text("Play on Our servers"));
    fireEvent.click(radio("This PC"));
    fireEvent.click(text("Play on This PC"));
    expect(screen.getAllByRole("radio")).toHaveLength(2);
    expect(onAction.mock.calls.map(([a]) => a.payload)).toEqual([{ mode: "ours" }, { mode: "this-pc", session: "orbit" }]);
  });

  it("starts with the last Play's choice", () => {
    render(<Home more={{ playMode: "this-pc" }} />);
    expect(radio("This PC").checked).toBe(true);
  });

  it("has every tool under This PC, and none on Our servers", () => {
    const onAction = vi.fn();
    render(<Home onAction={onAction} />);
    expect(screen.queryByText("Tools")).toBeNull();
    fireEvent.click(radio("This PC"));
    fireEvent.change(screen.getByLabelText("Start"), { target: { value: "mission1" } });
    fireEvent.click(text("Play on This PC"));
    fireEvent.click(screen.getByText("Missions & strikes"));
    fireEvent.click(screen.getByLabelText("Test teleport (F1)"));
    fireEvent.click(screen.getByText("Open TIM"));
    fireEvent.click(screen.getByText("Give items"));
    fireEvent.click(screen.getByText("Mission sandbox"));
    expect(onAction.mock.calls.map(([a]) => a)).toEqual([
      { type: "home/play", payload: { mode: "this-pc", session: "mission1" } },
      { type: "home/open", payload: { target: "activities" } },
      { type: "tools/teleport", payload: { enabled: true } },
      { type: "tools/open-tim" },
      { type: "tools/open-items" },
      { type: "tools/open-sandbox" },
    ]);
  });
});

describe("Home buttons", () => {
  it("each opens its screen through home/open, and a non-tester release has only Options and Known issues", () => {
    const onAction = vi.fn();
    render(<Home onAction={onAction} />);
    for (const name of ["Options", "Setup 5 of 5", "Send report", "Known issues", "Friends and news", "Save report"]) fireEvent.click(text(name));
    expect(onAction.mock.calls.map(([a]) => a.payload.target)).toEqual(["settings", "setup", "report-send", "known-issues", "report-save"]);
    cleanup();
    render(<Home testerMode={false} />);
    expect(screen.queryByRole("button", { name: "Setup 5 of 5" })).toBeNull();
    expect([text("Options"), text("Known issues")]).toHaveLength(2);
  });

  it("Events opens its page here, and the host is not asked", () => {
    const onAction = vi.fn();
    render(<Home onAction={onAction} />);
    fireEvent.click(text("Friends and news"));
    expect(screen.getByText("Servers restart soon")).toBeTruthy();
    fireEvent.click(text("Events"));
    expect(onEvents).toHaveBeenCalledOnce();
    expect(onAction).not.toHaveBeenCalled();
  });

  it("a pending Setup step is what Play does", () => {
    const onAction = vi.fn();
    render(<Home onAction={onAction} more={{ setupState: "Setup needed", setupNext: "Find the game", setupHint: "Point Destiny at your dump." }} />);
    expect([screen.getByText("Point Destiny at your dump."), screen.getByText("Setup needed")]).toHaveLength(2);
    fireEvent.click(text("Find the game"));
    expect(onAction).toHaveBeenCalledWith({ type: "home/play", payload: { mode: "ours" } });
  });
});

describe("Language", () => {
  it("shows the current language in its own name, offers the shipped ones, and sends the chosen id", () => {
    const onAction = vi.fn();
    render(<Home onAction={onAction} more={{ language: 5 }} />);
    const select = screen.getByLabelText("Game language") as HTMLSelectElement;
    expect(select.value).toBe("5");
    expect(Array.from(select.options).map((o) => o.text)).toEqual(
      ["English", "Français", "Español", "Deutsch", "Italiano", "日本語", "Português (Brasil)"]);
    fireEvent.change(select, { target: { value: "17" } });
    expect(onAction).toHaveBeenCalledWith({ type: "settings/set-language", payload: { id: 17 } });
    expect(screen.getByText(/only if your copy of the game includes it/)).toBeTruthy();
  });
});

describe("FriendsPanel", () => {
  it("adds, accepts, declines and removes through the bridge", () => {
    const onAction = vi.fn();
    render(<Home view={friends} onAction={onAction} />);
    fireEvent.click(text("Friends and news"));
    fireEvent.change(screen.getByLabelText("Guardian name"), { target: { value: "Dee" } });
    fireEvent.click(screen.getByRole("button", { name: "Add friend" }));
    fireEvent.click(screen.getByRole("button", { name: "Accept Bob" }));
    fireEvent.click(screen.getByRole("button", { name: "Decline Bob" }));
    fireEvent.click(screen.getByRole("button", { name: "Remove Ada" }));
    expect(onAction.mock.calls.map(([a]) => a.payload)).toEqual([
      { op: "request", name: "Dee" },
      { op: "accept", name: "Bob" },
      { op: "decline", name: "Bob" },
      { op: "remove", name: "Ada" },
    ]);
    expect(screen.getByText("request sent")).toBeTruthy();
  });

  it("takes a request back, also one made in Discord, which has no name yet", () => {
    const onAction = vi.fn();
    render(<Home view={{ ...friends, outgoing: ["Cyd", "-Discord-7"] }} onAction={onAction} />);
    fireEvent.click(text("Friends and news"));
    fireEvent.click(screen.getByRole("button", { name: "Take back Cyd" }));
    fireEvent.click(screen.getByRole("button", { name: "Take back Asked on Discord, no. 7" }));
    expect(onAction.mock.calls.map(([a]) => a.payload)).toEqual([{ op: "remove", name: "Cyd" }, { op: "remove", name: "-Discord-7" }]);
  });

  it("shows the server's error text without crashing", () => {
    render(<Home view={{ ...noFriends, loaded: true, error: "No such Guardian." }} onAction={vi.fn()} />);
    fireEvent.click(text("Friends and news"));
    expect(screen.getByRole("alert").textContent).toBe("No such Guardian.");
  });
});

describe("Language list from the game files", () => {
  const names = (info2: typeof info) => {
    render(<Home more={info2} />);
    return Array.from((screen.getByLabelText("Game language") as HTMLSelectElement).options).map((o) => o.text);
  };
  it("lists only the languages the copy has, in the usual order", () => {
    expect(names({ ...info, language: 1, languages: [17, 1, 2] })).toEqual(["English", "Français", "Português (Brasil)"]);
    expect(screen.queryByText(/only if your copy of the game includes it/)).toBeNull();
  });
  it("keeps a saved language the copy lacks, marked, so the box shows what will be used", () => {
    expect(names({ ...info, language: 0, languages: [1, 2] })).toEqual(["English", "Français", "日本語 (not in your copy of the game)"]);
  });
  it("offers every shipped language when the host cannot tell", () => {
    expect(names({ ...info, languages: undefined })).toHaveLength(7);
  });
  it("does the same for an empty list, never an empty box", () => {
    expect(names({ ...info, languages: [] })).toHaveLength(7);
  });
});
