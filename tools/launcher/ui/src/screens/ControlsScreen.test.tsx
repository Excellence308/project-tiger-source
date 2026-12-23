// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import type { ControlsState } from "@/bridge/messages";
import { ControlsScreen } from "./ControlsScreen";

afterEach(cleanup);

const saved: ControlsState = { pcLayout: true, kbmPrompts: true, invertY: false, lookSens: "", adsSens: "0.6", saved: false, error: "" };
const none = () => undefined;
const nav = { servers: true, onTab: none, onBack: none, onOther: none };
const box = (name: string) => screen.getByLabelText<HTMLInputElement>(name);
const save = () => screen.getByRole<HTMLButtonElement>("button", { name: "Save" });

describe("ControlsScreen", () => {
  it("sends the whole group once something changed", () => {
    const onAction = vi.fn();
    render(<ControlsScreen state={saved} onAction={onAction} nav={nav} />);
    expect(save().disabled).toBe(true);
    fireEvent.click(box("Invert vertical look"));
    fireEvent.change(box("Look sensitivity"), { target: { value: " 1.5 " } });
    fireEvent.click(save());
    expect(onAction.mock.calls).toEqual([[{ type: "settings/save-controls", payload: { pcLayout: true, kbmPrompts: true, invertY: true, lookSens: "1.5", adsSens: "0.6" } }]]);
  });

  it("turns the key prompts off with the PC layout, and back with it", () => {
    const onAction = vi.fn();
    render(<ControlsScreen state={saved} onAction={onAction} nav={nav} />);
    fireEvent.click(box("The PC layout"));
    expect([box("Keyboard keys in the game's prompts").checked, box("Keyboard keys in the game's prompts").disabled]).toEqual([false, true]);
    fireEvent.click(save());
    expect(onAction.mock.calls[0][0].payload).toMatchObject({ pcLayout: false, kbmPrompts: false });
    fireEvent.click(box("The PC layout"));
    expect(box("Keyboard keys in the game's prompts").checked).toBe(true);
  });

  it("does not save a sensitivity that is not a number above 0 and up to 100", () => {
    render(<ControlsScreen state={saved} onAction={none} nav={nav} />);
    for (const bad of ["0", "101", "0,6", "1e1", "0x1", "fast", "-1", "."]) {
      fireEvent.change(box("Aim sensitivity"), { target: { value: bad } });
      expect(save().disabled, bad).toBe(true);
    }
    for (const good of ["", "1", ".5", "2.", "100"]) {
      fireEvent.change(box("Aim sensitivity"), { target: { value: good } });
      expect(save().disabled, good).toBe(false);
    }
  });

  it("shows why something did not work even when the settings themselves were saved", () => {
    render(<ControlsScreen state={{ ...saved, saved: true, error: "Saved, but not all." }} onAction={none} nav={nav} />);
    expect(screen.getByRole("status").textContent).toBe("Saved, but not all.");
  });
});
