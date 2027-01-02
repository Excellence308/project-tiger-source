// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen, within } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import type { ServersState } from "@/bridge/messages";
import { ServersScreen } from "./ServersScreen";

afterEach(cleanup);

const saved: ServersState = { servers: "hosted", thisPcWhy: "", guardian: "Ada_1", renameWhy: "", resetWhy: "", notice: "", error: "" };
const none = () => undefined;
const nav = { servers: true, onTab: none, onBack: none, onOther: none };
const box = () => screen.getByLabelText<HTMLInputElement>("Guardian name");
const button = (name: string) => screen.getByRole<HTMLButtonElement>("button", { name });
const choice = (row: string, name: string) => within(screen.getByRole("group", { name: row })).getByLabelText<HTMLInputElement>(name);
const guardian = (name: string) => choice("New Guardian", name);
const status = () => screen.getByRole("status").textContent;

describe("ServersScreen", () => {
  it("sends a choice of servers at once and shows what the host says", () => {
    const onAction = vi.fn();
    const { rerender } = render(<ServersScreen state={saved} onAction={onAction} nav={nav} />);
    fireEvent.click(choice("Servers", "This PC"));
    expect(onAction.mock.calls).toEqual([[{ type: "settings/set-servers", payload: { servers: "local" } }]]);
    expect(screen.getByLabelText<HTMLInputElement>("Our servers (recommended)").checked).toBe(true);  // until the host has saved it
    rerender(<ServersScreen state={{ ...saved, servers: "local", notice: "Saved." }} onAction={onAction} nav={nav} />);
    expect([choice("Servers", "This PC").checked, status()]).toEqual([true, "Saved."]);
  });

  it("greys This PC where it cannot run, and says why", () => {
    render(<ServersScreen state={{ ...saved, thisPcWhy: "This PC needs Windows." }} onAction={none} nav={nav} />);
    expect(choice("Servers", "This PC").disabled).toBe(true);
    expect(screen.getAllByText("This PC needs Windows.").length).toBe(2);  // the servers and the Guardians
  });

  it("changes the name once, and keeps a refused one in the box", () => {
    const onAction = vi.fn();
    const { rerender } = render(<ServersScreen state={saved} onAction={onAction} nav={nav} />);
    expect(button("Change name").disabled).toBe(true);
    for (const bad of ["", "ab", "Ada Two", "Ada!"]) {
      fireEvent.change(box(), { target: { value: bad } });
      expect(button("Change name").disabled, bad).toBe(true);
    }
    fireEvent.change(box(), { target: { value: "Bob" } });
    expect(button("Display").disabled).toBe(true);  // the other tabs wait, as on every page
    fireEvent.click(button("Change name"));
    fireEvent.submit(box().form!);
    expect(onAction.mock.calls).toEqual([[{ type: "settings/rename-guardian", payload: { name: "Bob" } }]]);
    expect(status()).toBe("Asking the servers...");
    rerender(<ServersScreen state={{ ...saved, error: "That name is taken." }} onAction={onAction} nav={nav} />);
    expect([box().value, box().disabled, status()]).toEqual(["Bob", false, "That name is taken."]);
    rerender(<ServersScreen state={{ ...saved, guardian: "Bob", notice: "Name changed." }} onAction={onAction} nav={nav} />);
    expect([box().value, button("Change name").disabled, status()]).toEqual(["Bob", true, "Name changed."]);
  });

  it("keeps a half-typed name when the servers are switched", () => {
    const { rerender } = render(<ServersScreen state={saved} onAction={none} nav={nav} />);
    fireEvent.change(box(), { target: { value: "Bo" } });
    rerender(<ServersScreen state={{ ...saved, servers: "local", notice: "Saved." }} onAction={none} nav={nav} />);
    expect([box().value, status()]).toEqual(["Bo", ""]);
    fireEvent.click(button("Cancel"));
    expect([box().value, status()]).toEqual(["Ada_1", "Saved."]);
  });

  it("has no name box without a Guardian, and says why a name cannot be changed", () => {
    const why = "You choose a name the first time you play.";
    const { rerender } = render(<ServersScreen state={{ ...saved, guardian: "" }} onAction={none} nav={nav} />);
    expect(screen.queryByRole("textbox")).toBeNull();
    rerender(<ServersScreen state={{ ...saved, renameWhy: why }} onAction={none} nav={nav} />);
    expect([box().disabled, screen.getByText(why) !== null]).toEqual([true, true]);
  });

  it("opens the Project Tiger account, and no word of a key is on the page", () => {
    const onAction = vi.fn();
    const { container } = render(<ServersScreen state={saved} onAction={onAction} nav={nav} />);
    fireEvent.click(button("Project Tiger account…"));
    expect(onAction.mock.calls).toEqual([[{ type: "settings/sign-in" }]]);
    expect(container.textContent).not.toMatch(/\bkey\b/i);
  });

  it("starts the chosen Guardian over, and only after Are you sure", () => {
    const onAction = vi.fn();
    const { rerender } = render(<ServersScreen state={{ ...saved, servers: "local" }} onAction={onAction} nav={nav} />);
    fireEvent.click(button("Start over on This PC..."));
    expect(screen.getByRole("alertdialog").textContent).toMatch(/Nothing is deleted/);
    expect(document.activeElement).toBe(button("Keep my Guardian"));  // Enter keeps it
    fireEvent.click(button("Keep my Guardian"));
    expect([screen.queryByRole("alertdialog"), onAction.mock.calls.length]).toEqual([null, 0]);
    fireEvent.click(button("Start over on This PC..."));
    fireEvent.click(button("Start over"));
    expect(screen.queryByRole("alertdialog")).toBeNull();
    fireEvent.click(guardian("Our servers"));
    fireEvent.click(button("Start over on Our servers..."));
    expect(screen.getByRole("alertdialog").textContent).toMatch(/on Our servers start again.*An operator can undo/);
    expect(document.activeElement).toBe(button("Keep my Guardian"));
    fireEvent.click(button("Start over"));
    rerender(<ServersScreen state={{ ...saved, error: "A game of yours is still connected." }} onAction={onAction} nav={nav} />);
    expect(status()).toBe("A game of yours is still connected.");
    expect(onAction.mock.calls).toEqual(["this-pc", "ours"].map((server) => [{ type: "settings/start-over", payload: { confirmed: true, server } }]));
  });

  it("says why a Guardian cannot be chosen, and offers nothing while a game runs", () => {
    const { rerender } = render(<ServersScreen state={{ ...saved, thisPcWhy: "This PC needs Windows." }} onAction={none} nav={nav} />);
    expect(["Our servers", "This PC"].map((name) => guardian(name).disabled)).toEqual([false, true]);
    const row = within(screen.getByRole("group", { name: "New Guardian" }));
    expect(row.getAllByText("This PC needs Windows.").length).toBe(1);
    rerender(<ServersScreen state={{ ...saved, resetWhy: "Close the game first." }} onAction={none} nav={nav} />);
    expect([button("Start over on Our servers...").disabled, screen.getByText("Close the game first.") !== null]).toEqual([true, true]);
  });

  it("is a tab only where the install can choose its servers", () => {
    render(<ServersScreen state={saved} onAction={none} nav={{ ...nav, servers: false }} />);
    expect(screen.queryByRole("button", { name: "Servers" })).toBeNull();
  });
});
