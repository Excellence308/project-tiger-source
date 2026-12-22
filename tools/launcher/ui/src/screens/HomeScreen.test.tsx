// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import { HomeScreen } from "./HomeScreen";
import { noFriends, type FriendsView } from "./FriendsPanel";
import type { InfoState } from "@/bridge/messages";

afterEach(cleanup);

const info: InfoState = { rotation: "", players: "", status: "", news: "Servers restart soon", teleport: false, language: 1, setup: "Setup 5 of 5", setupState: "Setup complete", setupNext: "", setupHint: "", activitiesWhy: "" };
const friends: FriendsView = {
  loaded: true,
  friends: [{ name: "Ada", online: true }],
  incoming: ["Bob"],
  outgoing: ["Cyd"],
  error: "",
};

describe("HomeScreen", () => {
  it("has one Play button for each Our servers mode and says not available for missing data", () => {
    const onAction = vi.fn();
    render(<HomeScreen info={info} friends={noFriends} releaseLabel="" onAction={onAction} />);
    fireEvent.click(screen.getByRole("button", { name: "Play: Our servers" }));
    fireEvent.click(screen.getByRole("button", { name: "Play: Our servers, hosted on this PC" }));
    expect(onAction.mock.calls.map(([a]) => a.payload)).toEqual([{ mode: "ours" }, { mode: "this-pc" }]);
    expect(screen.getByText("Servers restart soon")).toBeTruthy();
    expect(screen.getAllByText("Not available")).toHaveLength(3);
  });

  it("test server sends its session and activity, and test tools use the bridge", () => {
    const onAction = vi.fn();
    render(<HomeScreen info={info} friends={noFriends} releaseLabel="" onAction={onAction} />);
    fireEvent.change(screen.getByLabelText("Session"), { target: { value: "mission1" } });
    fireEvent.change(screen.getByLabelText("Activity number"), { target: { value: "168" } });
    fireEvent.click(screen.getByRole("button", { name: "Play: Test server" }));
    fireEvent.click(screen.getByRole("button", { name: "Play: Test server on This PC" }));
    fireEvent.click(screen.getByLabelText("F10 test teleport"));
    fireEvent.click(screen.getByRole("button", { name: "Open item manager" }));
    expect(onAction.mock.calls.map(([a]) => a)).toEqual([
      { type: "home/play", payload: { mode: "test", session: "mission1", activity: 168 } },
      { type: "home/play", payload: { mode: "test-this-pc", session: "mission1", activity: 168 } },
      { type: "tools/teleport", payload: { enabled: true } },
      { type: "tools/open-items" },
    ]);
  });

  it("test server's Play together starts the hosted shared set and is no Session option", () => {
    const onAction = vi.fn();
    render(<HomeScreen info={info} friends={noFriends} releaseLabel="" onAction={onAction} />);
    fireEvent.click(screen.getByRole("button", { name: "Play together" }));
    expect(onAction.mock.calls.map(([a]) => a)).toEqual([{ type: "home/play", payload: { mode: "test", session: "test-together" } }]);
    expect(screen.queryByRole("option", { name: "Play together" })).toBeNull();
  });
});

describe("Home buttons", () => {
  it("each opens its screen through home/open, and a non-tester release has only Options and Known issues", () => {
    const onAction = vi.fn();
    render(<HomeScreen info={info} friends={noFriends} releaseLabel="" onAction={onAction} />);
    for (const name of ["Options", "Setup 5 of 5", "Send report", "Save report", "Known issues", "Missions & strikes"]) {
      fireEvent.click(screen.getByRole("button", { name }));
    }
    expect(onAction.mock.calls.map(([a]) => a.payload.target)).toEqual(
      ["settings", "setup", "report-send", "report-save", "known-issues", "activities"]);
    cleanup();
    render(<HomeScreen info={info} friends={noFriends} releaseLabel="" testerMode={false} onAction={onAction} />);
    expect(screen.queryByRole("button", { name: "Setup 5 of 5" })).toBeNull();
    expect(screen.getByRole("button", { name: "Options" })).toBeTruthy();
    expect(screen.getByRole("button", { name: "Known issues" })).toBeTruthy();
  });
});

describe("Setup state and Missions & strikes", () => {
  it("shows the Setup state, a pending step as what Play does, and why Missions & strikes is off", () => {
    const onAction = vi.fn();
    const needed = { ...info, setup: "Setup 3 of 5", setupState: "Setup needed", setupNext: "Find the game", setupHint: "Point Destiny at your dump.", activitiesWhy: "Our servers only." };
    render(<HomeScreen info={needed} friends={noFriends} releaseLabel="" onAction={onAction} />);
    expect(screen.getByRole("button", { name: "Setup 3 of 5" })).toBeTruthy();
    expect(screen.getByText("Setup needed")).toBeTruthy();
    expect(screen.getByText(/Next: Find the game\./)).toBeTruthy();
    expect(screen.getByRole("button", { name: "Play: Our servers" }).textContent).toBe("Find the game");
    const missions = screen.getByRole("button", { name: "Missions & strikes" }) as HTMLButtonElement;
    expect(missions.disabled).toBe(true);
    expect(screen.getByText("Our servers only.")).toBeTruthy();
    fireEvent.click(missions);
    expect(onAction).not.toHaveBeenCalled();
  });
});

describe("Language", () => {
  it("shows the current language in its own name, offers the shipped ones, and sends the chosen id", () => {
    const onAction = vi.fn();
    render(<HomeScreen info={{ ...info, language: 5 }} friends={noFriends} releaseLabel="" onAction={onAction} />);
    const select = screen.getByLabelText("Language") as HTMLSelectElement;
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
    render(<HomeScreen info={info} friends={friends} releaseLabel="" onAction={onAction} />);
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

  it("shows the server's error text without crashing", () => {
    render(<HomeScreen info={info} friends={{ ...noFriends, loaded: true, error: "No such Guardian." }} releaseLabel="" onAction={vi.fn()} />);
    expect(screen.getByRole("alert").textContent).toBe("No such Guardian.");
  });
});

describe("Language list from the game files", () => {
  const names = (info2: typeof info) => {
    render(<HomeScreen info={info2} friends={noFriends} releaseLabel="" onAction={vi.fn()} />);
    return Array.from((screen.getByLabelText("Language") as HTMLSelectElement).options).map((o) => o.text);
  };
  it("lists only the languages the copy has, in the usual order", () => {
    expect(names({ ...info, language: 1, languages: [17, 1, 2] })).toEqual(["English", "Français", "Português (Brasil)"]);
    expect(screen.getByText(/Only the languages your copy of the game has are listed/)).toBeTruthy();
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
