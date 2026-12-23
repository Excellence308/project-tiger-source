// SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import type { GameState } from "@/bridge/messages";
import { GameScreen } from "./GameScreen";

afterEach(cleanup);

const saved: GameState = { discord: true, native: false, towerNpcs: true, startItems: false, saved: false, error: "" };
const none = () => undefined;
const nav = { servers: true, onTab: none, onBack: none, onOther: none };
const NATIVE = "Run without the emulator (experimental)";
const TOWER = "Tower characters (This PC)";

describe("GameScreen", () => {
  it("sends the whole group once something changed", () => {
    const onAction = vi.fn();
    render(<GameScreen state={saved} onAction={onAction} nav={nav} />);
    const save = screen.getByRole<HTMLButtonElement>("button", { name: "Save" });
    expect(save.disabled).toBe(true);
    fireEvent.click(screen.getByLabelText("Show what I'm playing in Discord"));
    fireEvent.click(screen.getByLabelText(NATIVE));
    fireEvent.click(save);
    expect(onAction.mock.calls).toEqual([[{ type: "settings/save-game", payload: { discord: false, native: true, towerNpcs: true, startItems: false } }]]);
  });

  it("leaves out what the install does not have, and sends its saved value back unchanged", () => {
    const onAction = vi.fn();
    render(<GameScreen state={{ ...saved, native: true, unsupported: ["native", "towerNpcs"] }} onAction={onAction} nav={nav} />);
    expect([screen.queryByLabelText(NATIVE), screen.queryByLabelText(TOWER)]).toEqual([null, null]);
    fireEvent.click(screen.getByLabelText("Start the item manager by itself (Test server only)"));
    fireEvent.click(screen.getByRole("button", { name: "Save" }));
    expect(onAction.mock.calls[0][0].payload).toEqual({ discord: true, native: true, towerNpcs: true, startItems: true });
  });
});
