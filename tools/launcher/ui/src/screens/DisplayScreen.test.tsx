// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// @vitest-environment jsdom
import { act, cleanup, fireEvent, render, screen } from "@testing-library/react";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import App from "@/App";
import type { DisplayState } from "@/bridge/messages";
import { DisplayScreen } from "./DisplayScreen";

afterEach(cleanup);

const saved: DisplayState = { width: 1920, height: 1080, fullscreen: "", fps: -1, guard: 0, floorFps: 0, showFps: false, fps60: false, saved: false, error: "" };
const settings = { width: 1920, height: 1080, fullscreen: "", fps: -1, guard: 0, floorFps: 0, showFps: false, fps60: false };
const none = () => undefined;
const nav = { servers: true, onTab: none, onBack: none, onOther: none };
const button = (name: string) => screen.getByRole<HTMLButtonElement>("button", { name });

describe("DisplayScreen", () => {
  it("sends the whole group once something changed", () => {
    const onAction = vi.fn();
    render(<DisplayScreen state={saved} onAction={onAction} nav={nav} />);
    expect(button("Save").disabled).toBe(true);
    fireEvent.click(screen.getByLabelText("2560 × 1440"));
    fireEvent.click(screen.getByLabelText("Borderless"));
    fireEvent.click(screen.getByLabelText("120"));
    fireEvent.click(screen.getByLabelText("Quick guard"));
    fireEvent.change(screen.getByLabelText("Lowest frame rate"), { target: { value: "45" } });
    fireEvent.click(screen.getByLabelText("Show the frame rate"));
    fireEvent.click(button("Save"));
    expect(onAction.mock.calls).toEqual([[{ type: "settings/save-display", payload: { ...settings, width: 2560, height: 1440, fullscreen: "borderless", fps: 120, guard: 1, floorFps: 45, showFps: true } }]]);
  });

  it("does not save a lowest frame rate out of range, and drops it when the guard is off", () => {
    const onAction = vi.fn();
    render(<DisplayScreen state={{ ...saved, guard: 1 }} onAction={onAction} nav={nav} />);
    const floor = screen.getByLabelText<HTMLInputElement>("Lowest frame rate");
    fireEvent.change(floor, { target: { value: "5" } });
    expect(button("Save").disabled).toBe(true);
    fireEvent.click(screen.getByLabelText("Off"));
    expect(floor.disabled).toBe(true);
    fireEvent.click(button("Save"));
    expect(onAction.mock.calls[0][0].payload).toEqual(settings);
  });

  it("keeps a saved size and rate that are not among the choices", () => {
    render(<DisplayScreen state={{ ...saved, width: 1280, height: 720, fps: 75 }} onAction={none} nav={nav} />);
    expect(screen.getByLabelText<HTMLInputElement>("1280 × 720").checked).toBe(true);
    expect(screen.getByLabelText<HTMLInputElement>("75").checked).toBe(true);
  });

  it("leaves out what the host does not apply", () => {
    render(<DisplayScreen state={{ ...saved, unsupported: ["size", "fps60"] }} onAction={none} nav={nav} />);
    for (const label of ["2560 × 1440", "Frame rate above 30 (experimental)"]) expect(screen.queryByLabelText(label)).toBeNull();
    expect(screen.getByLabelText("Borderless")).toBeTruthy();
    expect(screen.getByLabelText("Match my monitor")).toBeTruthy();
  });

  it("keeps the choices after a save that failed and says Saved after one that worked", () => {
    const { rerender } = render(<DisplayScreen state={saved} onAction={none} nav={nav} />);
    fireEvent.click(screen.getByLabelText("Windowed"));
    expect(button("Other settings").disabled).toBe(true);  // it would drop the change
    rerender(<DisplayScreen state={{ ...saved, error: "The settings file could not be written." }} onAction={none} nav={nav} />);
    expect(screen.getByLabelText<HTMLInputElement>("Windowed").checked).toBe(true);
    expect(screen.getByRole("status").textContent).toBe("The settings file could not be written.");
    expect(button("Save").disabled).toBe(false);
    rerender(<DisplayScreen state={{ ...saved, fullscreen: "off", saved: true }} onAction={none} nav={nav} />);
    expect(screen.getByRole("status").textContent).toBe("Saved.");
  });
});

describe("Options on the home", () => {
  let toPage: (data: unknown) => void;
  const post = vi.fn();
  beforeEach(() => {
    post.mockClear();
    window.chrome = { webview: { addEventListener: (_t, listener) => { toPage = (data) => act(() => listener({ data } as MessageEvent)); }, removeEventListener: none, postMessage: post } };
  });

  it("the tabs ask for their values, wait while something is unsaved, and Cancel puts the saved values back", () => {
    render(<App />);
    toPage({ type: "state/info", payload: { rotation: "", players: "", status: "", news: "", teleport: false, teleportKey: "F1", language: 1, setup: "", setupState: "", setupNext: "", setupHint: "", playMode: "" } });
    fireEvent.click(button("Options"));
    toPage({ type: "state/display", payload: saved });
    fireEvent.click(screen.getByLabelText("Windowed"));
    expect(button("Controls").disabled).toBe(true);
    fireEvent.click(button("Cancel"));
    expect(screen.getByLabelText<HTMLInputElement>("Emulator default").checked).toBe(true);
    fireEvent.click(button("Controls"));
    expect(post).toHaveBeenLastCalledWith({ type: "settings/get-controls" });
    toPage({ type: "state/controls", payload: { pcLayout: true, kbmPrompts: false, invertY: false, lookSens: "0.6", adsSens: "", saved: false, error: "" } });
    expect(screen.getByLabelText<HTMLInputElement>("Look sensitivity").value).toBe("0.6");
    fireEvent.click(button("Back"));
    expect(button("Options")).toBeTruthy();
  });

  it("opens the Display page, and Other settings opens the launcher's own screen", () => {
    render(<App />);
    toPage({ type: "state/info", payload: { rotation: "", players: "", status: "", news: "", teleport: false, teleportKey: "F1", language: 1, setup: "", setupState: "", setupNext: "", setupHint: "", playMode: "" } });
    fireEvent.click(button("Options"));
    expect(post).toHaveBeenLastCalledWith({ type: "settings/get-display" });
    expect(screen.getByRole("status").textContent).toBe("Reading your settings...");
    toPage({ type: "state/display", payload: saved });
    expect(screen.getByRole("heading", { name: "Settings" })).toBeTruthy();
    fireEvent.click(button("Other settings"));
    expect(post).toHaveBeenLastCalledWith({ type: "home/open", payload: { target: "settings" } });
    expect(button("Options")).toBeTruthy();  // the page is at the home again when that screen closes
  });
});
