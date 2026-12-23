# SPDX-FileCopyrightText: Copyright 2026 D1 Reimagined contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows launcher's web UI on Linux and macOS: the bridge without any Qt.

tools/launcher/ui is the same React build the Windows launcher shows in WebView2. This module is the host side of its typed bridge
(tools/launcher/ui/src/bridge/messages.ts; the C++ twin is tools/launcher/src/ui_bridge.cpp): it checks the actions the page sends,
builds the messages the host sends back, and serves the built files over loopback. d1-launcher.py wires it to a QWebEngineView.
Nothing here holds the tester key or the relay address: text that looks like either is replaced before it leaves the host.
"""
import json
import re
import threading
import unicodedata
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

# ClientAction type -> the Launcher method that handles it (the test reads messages.ts and fails on a type that is not here)
HANDLERS = {
    "ui/ready": "ui_ready",
    "update/retry": "ui_update_retry",
    "home/play": "ui_home_play",
    "home/open": "ui_home_open",
    "settings/set-language": "ui_set_language",
    "settings/get-display": "ui_get_display",
    "settings/save-display": "ui_save_display",
    "settings/get-controls": "ui_get_controls",
    "settings/save-controls": "ui_save_controls",
    "settings/get-game": "ui_get_game",
    "settings/save-game": "ui_save_game",
    "settings/get-servers": "ui_get_servers",
    "settings/set-servers": "ui_set_servers",
    "settings/rename-guardian": "ui_rename_guardian",
    "settings/save-key": "ui_save_key",
    "settings/start-over": "ui_start_over",
    "tools/teleport": "ui_tools_teleport",
    "tools/open-items": "ui_tools_open_items",
    "friends/action": "ui_friends_action",
    "window/close": "ui_window_close",
    "open/external": "ui_open_external",
}
MODES = ("ours", "this-pc", "test", "test-this-pc")
TEST_MODES = ("test", "test-this-pc")      # every test feature (session picker, activities, teleport, items, lab toggles) is for these only
LOCAL_MODES = ("this-pc", "test-this-pc")
SESSIONS = ("orbit", "mission1", "tower")
FRIEND_OPS = ("refresh", "request", "accept", "decline", "remove")
EXTERNAL = ("discord", "logs-folder", "data-folder")
HOME_TARGETS = ("settings", "setup", "report-send", "report-save", "activities", "known-issues")      # "activities" is test-only
LANGUAGES = (0, 1, 2, 3, 4, 5, 17)      # PS4 system language ids Destiny 1 shipped (emulator General console_language); 1 = English
# The game language ids (above) by the locale code in a package's header (u16 little-endian at +0x22): the game's own seven, from the
# estate (ps4/d1-server/crates/d1-pkg/src/manifest.rs LANGUAGES: en fr it de sp jpn pt). Locale 0 is language-independent.
PACKAGE_LOCALES = {1: 1, 2: 2, 3: 5, 4: 4, 5: 3, 6: 0, 7: 17}
INFO_MAX = 16 * 1024
PLAYERS_PATH, ROTATION_PATH, FRIENDS_URL = "/api/players-online", "/api/rotation", "https://d1reimagined.com/api/friends"


def clean_text(raw):
    s = "".join(" " if c in "\t\n\r\xa0" else c for c in str(raw))
    s = "".join(c for c in s if unicodedata.category(c) not in ("Cc", "Cf", "Cs", "Co", "Cn"))
    return " ".join(s.split())[:300]


def sanitize(raw):
    """Cleaned text; "[redacted]" when it carries a relay address or a tester key (the secret boundary: they never reach the page)."""
    s = clean_text(raw)
    return "[redacted]" if "wss://" in s.lower() or "d1t_" in s.lower() else s


def name_ok(name):
    return isinstance(name, str) and re.fullmatch(r"[A-Za-z0-9_-]{3,16}", name) is not None


def parse_action(text):
    """(action, "") for a valid ClientAction in JSON `text`, else (None, why): the same checks as parseClientAction in ui_bridge.cpp."""
    try:
        a = json.loads(text)
    except (TypeError, ValueError):
        return None, "action must be JSON"
    if not isinstance(a, dict) or not isinstance(a.get("type"), str):
        return None, "missing string field: type"
    kind, p = a["type"], a.get("payload")
    p = p if isinstance(p, dict) else {}
    if kind not in HANDLERS:
        return None, "unknown action type: " + kind
    if kind == "open/external" and p.get("target") not in EXTERNAL:
        return None, "unknown external target"
    if kind == "home/open" and p.get("target") not in HOME_TARGETS:
        return None, "unknown home target"
    if kind == "home/play":
        if p.get("mode") not in MODES:
            return None, "home/play requires payload.mode of ours, this-pc, test or test-this-pc"
        if p.get("mode") in TEST_MODES and "session" in p:
            # "test-together" (the Test servers' shared set) is the hosted Test server's own button: never This PC, no activity
            if p["session"] not in SESSIONS and (p["session"], p["mode"]) != ("test-together", "test"):
                return None, "unknown session"
            act = p.get("activity")
            if act is not None and (isinstance(act, bool) or not isinstance(act, int) or not 0 <= act <= 65535 or p["session"] != "mission1"):
                return None, "activity must be 0-65535 and goes with mission1"
    if kind == "settings/set-language" and (isinstance(p.get("id"), bool) or p.get("id") not in LANGUAGES):
        return None, "settings/set-language requires a payload.id of a shipped language"
    if kind == "settings/save-display" and display_problem(p):
        return None, display_problem(p)
    if kind == "settings/save-controls" and controls_problem(p):
        return None, controls_problem(p)
    if kind == "settings/save-game" and not all(isinstance(p.get(k), bool) for k in GAME_KEYS):
        return None, "settings/save-game requires every Game setting"
    if kind == "settings/set-servers" and p.get("servers") not in ("hosted", "local"):
        return None, "settings/set-servers requires payload.servers of hosted or local"
    if kind == "settings/save-key" and not isinstance(p.get("key"), str):
        return None, "settings/save-key requires payload.key"         # what is wrong with a key is said by the launcher (key_problem)
    if kind == "settings/start-over" and p.get("confirmed") is not True:
        return None, "settings/start-over requires payload.confirmed"
    if kind == "settings/rename-guardian" and not name_ok(p.get("name")):
        return None, "settings/rename-guardian requires a valid payload.name"
    if kind == "tools/teleport" and not isinstance(p.get("enabled"), bool):
        return None, "tools/teleport requires payload.enabled"
    if kind == "friends/action":
        if p.get("op") not in FRIEND_OPS:
            return None, "unknown friends op"
        if p["op"] != "refresh" and not name_ok(p.get("name")):
            return None, "friends/action requires a valid payload.name"
    return {**p, "type": kind}, ""


FULLSCREEN = ("", "off", "borderless", "exclusive")
# What the start script does not apply yet (the page leaves the choice out): d1-mac.sh reads neither the render size nor the 60 Hz clock.
DISPLAY_UNSUPPORTED = {"linux": (), "macos": ("size", "fps60")}
FPS_MONITOR = -2        # "Match my monitor": D1_FPS=monitor in the settings file (kFpsMatchMonitor on Windows)


def display_problem(p):
    """Why a settings/save-display payload cannot be used, "" when it can: displayFromJson in ui_bridge.cpp."""
    whole = all(isinstance(p.get(k), int) and not isinstance(p.get(k), bool) for k in ("width", "height", "fps", "guard", "floorFps"))
    if not whole or not isinstance(p.get("fullscreen"), str) or not all(isinstance(p.get(k), bool) for k in ("showFps", "fps60")):
        return "settings/save-display requires every Display setting"
    if not 640 <= p["width"] <= 7680 or not 360 <= p["height"] <= 4320:
        return "the render size is out of range"
    if p["fullscreen"] not in FULLSCREEN:
        return "unknown window mode"
    if p["fps"] not in (FPS_MONITOR, -1, 0) and not 10 <= p["fps"] <= 1000:
        return "the frame rate is out of range"
    if p["guard"] not in (0, 1, 2):
        return "unknown keep game speed choice"
    if p["floorFps"] != 0 and not 10 <= p["floorFps"] <= 60:
        return "the lowest frame rate is out of range"
    return ""


def display_from_env(env):
    """The Display settings of a settings file ({KEY: value}) as the page takes them; a value that cannot be used reads as the default."""
    def whole(key, lo, hi, default):
        v = env.get(key, "")
        return int(v) if re.fullmatch(r"[0-9]{1,5}", v) and lo <= int(v) <= hi else default
    fps = FPS_MONITOR if env.get("D1_FPS") == "monitor" else whole("D1_FPS", 0, 1000, -1)
    mode = env.get("D1_FULLSCREEN", "")
    return {"width": whole("D1_LAUNCHER_WIDTH", 640, 7680, 1920), "height": whole("D1_LAUNCHER_HEIGHT", 360, 4320, 1080),
            "fullscreen": mode if mode in FULLSCREEN else "", "fps": fps if fps in (FPS_MONITOR, -1, 0) or fps >= 10 else -1,
            "guard": whole("D1_FPS_FAST_GUARD", 1, 2, 0), "floorFps": whole("D1_FPS_FLOOR", 10, 60, 0),
            "showFps": env.get("D1_OVERLAY", "") not in ("", "0"), "fps60": env.get("D1_LAUNCHER_FPS60", "") not in ("", "0")}


def display_to_env(p):
    """The settings file lines for a checked settings/save-display payload; "" removes the line. The Display keys only."""
    size = (p["width"], p["height"]) != (1920, 1080)        # 1920x1080 is the default: no line
    return {"D1_LAUNCHER_WIDTH": str(p["width"]) if size else "", "D1_LAUNCHER_HEIGHT": str(p["height"]) if size else "",
            "D1_FULLSCREEN": p["fullscreen"], "D1_FPS": "" if p["fps"] == -1 else "monitor" if p["fps"] == FPS_MONITOR else str(p["fps"]),
            "D1_FPS_FAST_GUARD": str(p["guard"]) if p["guard"] else "", "D1_FPS_FLOOR": str(p["floorFps"]) if p["guard"] and p["floorFps"] else "",
            "D1_OVERLAY": "1" if p["showFps"] else "", "D1_LAUNCHER_FPS60": "1" if p["fps60"] else ""}


GAME_KEYS = ("discord", "native", "towerNpcs", "startItems")


def sensitivity_ok(v):
    """A sensitivity as the page sends and shows it: "" or a plain decimal number above 0 and up to 100 (plainSensitivity in ui_bridge.cpp)."""
    return isinstance(v, str) and (v == "" or (len(v) <= 12 and re.fullmatch(r"[0-9]+\.?[0-9]*|\.[0-9]+", v) is not None and 0 < float(v) <= 100))


def controls_problem(p):
    """Why a settings/save-controls payload cannot be used, "" when it can."""
    if not all(isinstance(p.get(k), bool) for k in ("pcLayout", "kbmPrompts", "invertY")) or not all(isinstance(p.get(k), str) for k in ("lookSens", "adsSens")):
        return "settings/save-controls requires every Controls setting"
    if not sensitivity_ok(p["lookSens"]) or not sensitivity_ok(p["adsSens"]):
        return "a sensitivity must be a number above 0 and up to 100, or empty"
    return ""


def controls_from_env(env):
    """The Controls settings of a settings file. The PC layout is on unless the file says 0 (the start script then drops the prompts too)."""
    on = lambda k: env.get(k, "") not in ("", "0")
    layout = env.get("D1_PC_LAYOUT", "") != "0"
    sens = lambda k: env.get(k, "") if sensitivity_ok(env.get(k, "")) else ""
    return {"pcLayout": layout, "kbmPrompts": layout and on("D1_KBM_PROMPTS"), "invertY": on("D1_MOUSE_INVERT_Y"),
            "lookSens": sens("D1_MOUSE_LOOK_SENS"), "adsSens": sens("D1_MOUSE_ADS_SENS")}


def controls_to_env(p):
    """The settings file lines for a checked settings/save-controls payload; "" removes the line. The Controls keys only."""
    return {"D1_PC_LAYOUT": "" if p["pcLayout"] else "0", "D1_KBM_PROMPTS": "1" if p["kbmPrompts"] and p["pcLayout"] else "",
            "D1_MOUSE_INVERT_Y": "1" if p["invertY"] else "", "D1_MOUSE_LOOK_SENS": p["lookSens"], "D1_MOUSE_ADS_SENS": p["adsSens"]}


def test_refused(mode):
    """True when `mode` (the last Play's) is one of the two Play modes: the test-only actions are refused there. None (no Play yet): the page decides."""
    return mode in ("ours", "this-pc")


def package_languages(dirs):
    """The game language ids (LANGUAGES order) that the .pkg files in `dirs` carry data for. `dirs[0]` is the base game's packages
    folder, the rest the update's. None (the page then offers every shipped language) unless the base was fully read: its folder
    missing or unlistable, no package in it, or one of its packages unreadable could each leave a language out. An unreadable update
    folder or file only means no language from it. Reads the 2-byte locale of each file's header, nothing else."""
    found = set()
    for n, d in enumerate(dirs):
        readable = 0
        try:
            names = sorted(Path(d).iterdir())
        except OSError:
            if n == 0:
                return None
            continue
        for f in names:
            if f.suffix.lower() != ".pkg":
                continue
            try:
                if not f.is_file():         # (before Python 3.14 is_file raises on a folder that lists but cannot be searched, or a disk error)
                    continue
                with open(f, "rb") as fh:
                    head = fh.read(0x24)
            except OSError:
                if n == 0:
                    return None
                continue
            if len(head) < 0x24:
                continue
            readable += 1
            lang = PACKAGE_LOCALES.get(int.from_bytes(head[0x22:0x24], "little"))
            if lang is not None:
                found.add(lang)
        if n == 0 and readable == 0:
            return None
    return [i for i in LANGUAGES if i in found]


def message(kind, payload):
    return json.dumps({"type": kind, "payload": payload})


def init_message(version, release_label, tester_mode, servers_mode):
    return message("init", {"version": sanitize(version), "releaseLabel": sanitize(release_label), "testerMode": bool(tester_mode),
                            "serversMode": servers_mode if servers_mode in ("hosted", "local") else "hosted", "serversPage": True})


def info_message(rotation="", players="", status="", news="", teleport=False, language=1, setup="", setup_state="", setup_next="", setup_hint="",
                 activities_why="", languages=None):
    payload = {"rotation": sanitize(rotation), "players": sanitize(players), "status": sanitize(status),
               "news": sanitize(news), "teleport": bool(teleport), "language": language if language in LANGUAGES else 1,
               "setup": sanitize(setup), "setupState": sanitize(setup_state), "setupNext": sanitize(setup_next),
               "setupHint": sanitize(setup_hint), "activitiesWhy": sanitize(activities_why)}
    if languages is not None:       # the languages this copy of the game has data for; left out when that is not known
        payload["languages"] = [i for i in LANGUAGES if i in languages]
    return message("state/info", payload)


def display_message(env, mac=False, saved=False, error=""):
    """The state/display message: the Display settings in `env`, whether this answers a save that worked, and why one did not."""
    return message("state/display", {**display_from_env(env), "unsupported": list(DISPLAY_UNSUPPORTED["macos" if mac else "linux"]),
                                     "saved": bool(saved), "error": sanitize(error)})


def controls_message(env, saved=False, error=""):
    """The state/controls message, as display_message."""
    return message("state/controls", {**controls_from_env(env), "saved": bool(saved), "error": sanitize(error)})


def game_message(env, discord, has_native, mac=False, saved=False, error=""):
    """The state/game message, as display_message. `discord`: the switch as the start scripts read it (discord_on in d1-launcher.py). The page
    leaves out what is not there: d1native without its files, and on macOS the Tower characters (d1-mac.sh does not place them)."""
    gone = [k for k, there in (("native", has_native), ("towerNpcs", not mac)) if not there]
    return message("state/game", {"discord": bool(discord), "native": env.get("D1_LAUNCHER_NATIVE") == "1", "towerNpcs": env.get("D1_LAUNCHER_TOWER_NPCS") != "0",
                                  "startItems": env.get("D1_LAUNCHER_START_ITEMS") == "1", "unsupported": gone, "saved": bool(saved), "error": sanitize(error)})


def game_to_env(p):
    """The settings file lines for a checked settings/save-game payload, less Discord's (discord_lines in d1-launcher.py); "" removes the line."""
    return {"D1_LAUNCHER_NATIVE": "1" if p["native"] else "", "D1_LAUNCHER_TOWER_NPCS": "" if p["towerNpcs"] else "0",
            "D1_LAUNCHER_START_ITEMS": "1" if p["startItems"] else ""}


def servers_message(servers, guardian, key_saved, rename_why="", notice="", error=""):
    """The state/servers message (ServersState in messages.ts). There is no field for the tester key, on purpose: only whether one is saved."""
    return message("state/servers", {"servers": "local" if servers == "local" else "hosted", "thisPcWhy": "", "keySaved": bool(key_saved), "guardian": guardian if name_ok(guardian) else "",
                                     "renameWhy": sanitize(rename_why), "notice": sanitize(notice), "error": sanitize(error)})


def byte_text(n):
    if n < 1024:
        return f"{n} B"
    if n < 1024 ** 2:
        return f"{n / 1024:.0f} KB"
    if n < 1024 ** 3:
        return f"{n / 1024 ** 2:.1f} MB"
    return f"{n / 1024 ** 3:.2f} GB"


def update_message(phase, step="download", done=0, total=0, target="", failure="", pct=None):
    """A state/update message; the title, detail and percentage are worded as ui_bridge.cpp words them. pct: a known percentage, for a
    download whose size is not in bytes."""
    target, failure = sanitize(target), sanitize(failure)
    pct = pct if pct is not None else min(done * 100 // total, 100) if phase == "updating" and step == "download" and total > 0 else (100 if phase in ("restarting", "done") else -1)
    to = f"Updating to {target}..." if target else "Updating..."
    title = {"failed": f"Could not update to {target}" if target else "Update could not finish", "restarting": f"Updating to {target}..." if target else "Restarting...",
             "updating": to, "done": "Up to date", "checking": "Checking for updates..."}[phase]
    steps = {"download": f"Downloading the update ({byte_text(done)} of {byte_text(total)})..." if total > 0 else "Downloading the update...",
             "verify": "Checking the downloaded update (SHA-256)...", "unpack": "Unpacking the update...",
             "install": "Installing the new files...", "restart": "Starting the new Destiny launcher..."}
    detail = {"failed": failure or "The update could not finish. Try again or close Destiny.", "restarting": "Starting the new Destiny launcher...",
              "updating": steps[step], "done": "Launching Destiny...", "checking": "Seeing if a newer release is available."}[phase]
    return message("state/update", {"phase": phase, "step": step, "done": done, "total": total, "progressPct": pct, "target": target,
                                    "failure": failure, "title": title, "detail": detail})


def site_api_url(release_url, path, allowed):
    """<origin of the releases address><path>, "" when that may not be fetched (`allowed` is the launcher's url_allowed)."""
    m = re.match(r"([a-z]+://[^/?#]*)", release_url or "")
    url = m.group(1) + path if m else ""
    return url if url and allowed(url) else ""


def _json_object(body):
    try:
        doc = json.loads(body) if len(body) <= INFO_MAX else None
    except (TypeError, ValueError):
        return None
    return doc if isinstance(doc, dict) else None


def players_text(body):
    doc = _json_object(body)
    n = doc.get("online") if doc else None
    if isinstance(n, bool) or not isinstance(n, int) or not 0 <= n <= 1000000:
        return ""
    return f"{n} player online" if n == 1 else f"{n} players online"


def rotation_text(body):
    doc = _json_object(body)
    if doc is None or not isinstance(doc.get("items"), list):
        return ""
    out = []
    for item in doc["items"]:
        name = clean_text(item.get("name")) if isinstance(item, dict) and isinstance(item.get("name"), str) else ""
        kind = clean_text(item.get("kind")) if isinstance(item, dict) and isinstance(item.get("kind"), str) else ""
        if name:
            out.append(f"{kind}: {name}" if kind else name)
    if out:
        return "; ".join(out)
    week = doc.get("week_start")
    m = re.match(r"\d{4}-\d{2}-\d{2}", week) if isinstance(week, str) else None
    return "Rotation not published yet" + (f" (week of {m.group(0)})" if m else "")


def friends_message(status, body):
    """The state/friends message for the HTTP status and body of GET/POST <site>/api/friends (status 0: no connection)."""
    doc = _json_object(body) if status else None
    err = ""
    if status == 200 and doc is not None:
        fr, inc, out = doc.get("friends"), doc.get("incoming"), doc.get("outgoing")
        if isinstance(fr, list) and isinstance(inc, list) and isinstance(out, list):
            names = lambda lst: [n for n in lst if name_ok(n)]
            friends = [{"name": f["name"], "online": f.get("online") is True} for f in fr if isinstance(f, dict) and name_ok(f.get("name"))]
            return message("state/friends", {"friends": friends, "incoming": names(inc), "outgoing": names(out), "error": ""})
        err = "Friends gave an answer Destiny does not understand."
    elif status == 0:
        err = "Friends are not available right now (no connection)."
    elif doc is not None and isinstance(doc.get("error"), str) and 400 <= status < 500:
        err = sanitize(doc["error"])
    return message("state/friends", {"error": err or f"Friends are not available right now (status {status})."})


# ---------------------------------------------------------------- the page: the built files over loopback, and the window.chrome.webview shim
class _Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def serve_dist(folder):
    """Serve `folder` (the Vite build) on 127.0.0.1 on a free port, read-only; returns (server, port). The page's absolute /assets/ URLs need an origin."""
    srv = ThreadingHTTPServer(("127.0.0.1", 0), partial(_Quiet, directory=str(folder)))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def find_dist(here):
    """The built UI: <here>/ui in a release, else the build in a source checkout (npm run build in tools/launcher/ui)."""
    for d in (Path(here) / "ui", Path(here).parent / "tools" / "launcher" / "ui" / "dist"):
        if (d / "index.html").is_file():
            return d
    return None


# host.ts talks to window.chrome.webview; this gives it one over QWebChannel (qwebchannel.js is prepended by the launcher). Posts made before the
# channel is up are queued. The page gets parsed objects as event.data, as WebView2 gives them.
SHIM = """
(function () {
  if (location.origin !== "__ORIGIN__") return;     // only our own loopback server's page gets the bridge (the launcher fills the origin in)
  var queue = [], listeners = [], host = null;
  window.chrome = window.chrome || {};
  window.chrome.webview = {
    postMessage: function (m) { var s = JSON.stringify(m); if (host) host.post(s); else queue.push(s); },
    addEventListener: function (t, f) { if (t === "message") listeners.push(f); },
    removeEventListener: function (t, f) { listeners = listeners.filter(function (x) { return x !== f; }); }
  };
  function start() {
    if (typeof qt === "undefined" || !qt.webChannelTransport) { setTimeout(start, 20); return; }
    new QWebChannel(qt.webChannelTransport, function (ch) {
      host = ch.objects.host;
      host.message.connect(function (s) { var d = JSON.parse(s); listeners.slice().forEach(function (f) { f({ data: d }); }); });
      queue.splice(0).forEach(function (s) { host.post(s); });
    });
  }
  start();
})();
"""
