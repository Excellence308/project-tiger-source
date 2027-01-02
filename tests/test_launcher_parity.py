# SPDX-License-Identifier: GPL-2.0-or-later
"""Inventory source-declared launcher contracts without importing or starting a launcher."""
import ast
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def unix_contract(source):
    names = {n.targets[0].id: n.value for n in ast.parse(source).body
             if isinstance(n, ast.Assign) and isinstance(n.targets[0], ast.Name)}
    return {k: set(ast.literal_eval(names[name])) for k, name in (
        ("action", "HANDLERS"), ("mode", "MODES"), ("session", "SESSIONS"),
        ("target", "HOME_TARGETS"), ("external", "EXTERNAL"), ("friend", "FRIEND_OPS"))}


def cpp_contract(source):
    source = re.sub(r'//[^\n]*', '', source)
    def values(pattern):
        return set(re.findall(pattern, source))
    def clause(prefix, var):
        line = next(s for s in re.findall(r"\bif\s*\(([^{}]*?)\)\s*\{", source, re.S) if prefix in s)
        return set(re.findall(var + r'\s*!=\s*"([^"]+)"', line))
    return {"action": values(r'kind\s*==\s*"([^"]+)"'),
            "mode": values(r'mode->asString\(\)\s*!=\s*"([^"]+)"'),
            "session": values(r'session->asString\(\)\s*!=\s*"([^"]+)"'),
            "target": clause('t != "settings"', 't'), "external": clause('t != "discord"', 't'),
            "friend": clause('o != "refresh"', 'o')}


def unix_commands(source):
    tail = source.rsplit('case "${1:-}" in', 1)[1].split("esac", 1)[0]
    return set(re.findall(r'(?:^|;;)\s*([\w-]+)\)\s*cmd_', tail, re.M))


def setting_surfaces():
    cpp = read("tools/launcher/src/session.cpp").split("settingsToKnobs(const", 1)[1].split("return k;", 1)[0]
    header = "\n".join(p.read_text(encoding="utf-8") for p in (ROOT / "tools/launcher/include/d1l").glob("*.h"))
    constants = dict(re.findall(r'(kKnob\w+)\s*=\s*"(D1_\w+)"', header))
    win = {s or constants[v] for s, v in re.findall(r'\bk\[(?:"(D1_\w+)"|(kKnob\w+))\]\s*=', cpp)}
    # Compare literal save keys (widget keys, dict keys and post-processed settings).
    # Infrastructure/environment plumbing outside the settings dialog is not a UI option.
    u = read("linux/d1-launcher.py")
    pane = u.split('def save_settings(self):', 1)[1].split('\n    def ', 1)[0]
    unix = set(re.findall(r'self\.f\["(D1_\w+)"\]\s*=', u))
    unix.update(re.findall(r'upd\["(D1_\w+)"\]\s*=', pane))
    unix.update(re.findall(r'path_row\([^,]+, "(D1_\w+)"', u))
    unix.update(re.findall(r'write_env\(\{"(D1_\w+)"', u))
    # Multiple assignment (e.g. width AND height) is one AST target tuple.
    tree = ast.parse(u)
    for node in ast.walk(tree):
        if isinstance(node, ast.Subscript) and isinstance(node.ctx, ast.Store) and isinstance(node.value, ast.Name) and node.value.id == "upd":
            if isinstance(node.slice, ast.Constant) and str(node.slice.value).startswith("D1_"):
                unix.add(node.slice.value)
    return win, unix


# Differences between these specific persistence surfaces, not blanket absence from the app.
EXPECTED_WINDOWS_KEYS = set("D1_LAUNCHER_ASCEND_TO_LIGHT D1_LAUNCHER_AUTO_REPORTS D1_LAUNCHER_NO_IDLE_KICK D1_MOUSE_BUTTONS D1_MOUSE_CURSOR D1_MOUSE_LOOK D1_PAD_KEEP_KEYBOARD D1_VIDEO".split())
EXPECTED_UNIX_KEYS = set("D1_CREATE_GUARDIAN D1_EMU D1_EMU_BIN D1_GAME D1_NO_UPDATE_CHECK D1_SRC D1_UPDATE D1_USE_OWN".split())


# Only compare the enumerations that have a specified Windows/backend counterpart.
ENUM_TARGETS = {"self.size_choice", "self.f['D1_FULLSCREEN']", "self.f['D1_FPS']",
                "self.f['D1_FPS_FAST_GUARD']", "self.f[NET_KEY]"}


def enum_surfaces(source):
    found = {}
    for n in ast.walk(ast.parse(source)):
        if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute) and n.func.attr == "addItems":
            target = ast.unparse(n.func.value)
            if target in ENUM_TARGETS:
                found[target] = set(ast.literal_eval(n.args[0]))
        if not (isinstance(n, ast.Assign) and isinstance(n.value, ast.Call)
                and isinstance(n.value.func, ast.Name) and n.value.func.id == "PillChoice"
                and ast.unparse(n.targets[0]) in ENUM_TARGETS):
            continue
        vals = set()
        for sub in ast.walk(n.value.args[0]):
            if isinstance(sub, ast.Tuple) and len(sub.elts) == 2 and isinstance(sub.elts[1], ast.Constant):
                vals.add(str(sub.elts[1].value))
            if isinstance(sub, ast.comprehension):
                vals.update(map(str, ast.literal_eval(sub.iter)))
        found[ast.unparse(n.targets[0])] = vals
    return found


def network_contract(shell):
    key = re.search(r'local want="\$\{(D1_\w+):-auto\}"', shell)[1]
    allowed = set(re.search(r'case "\$want" in\s+([\w|_-]+)\)', shell)[1].split("|"))
    return key, allowed


def enum_errors(unix, windows, linux, mac):
    fields = enum_surfaces(unix)
    def declaration(name):
        return re.search(r'\b' + name + r'\[\]\s*=\s*\{(.*?)\};', windows, re.S)[1]
    rates = {v.strip() for v in declaration("kRates").split(",")}
    expected = {
        "self.size_choice": {a + "x" + b for a, b in re.findall(r'\{\s*(\d+),\s*(\d+),', declaration("kResolutions"))},
        "self.f['D1_FULLSCREEN']": set(re.findall(r'\{\s*"([^"]*)",', declaration("kModes"))),
        "self.f['D1_FPS']": ({"", "monitor"} | rates) - {"-1", "d1l::kFpsMatchMonitor"},
        "self.f['D1_FPS_FAST_GUARD']": {"" if i == 0 else str(i) for i, _ in enumerate(re.findall(r'"[^"]+"', declaration("kGuards")))},
    }
    errors = []
    if "d1l::kFpsMatchMonitor" not in rates or "-1" not in rates:
        errors.append("Review how Windows names the monitor-match and default FPS choices")
    name = "self.f[NET_KEY]"
    if name not in fields:
        return ["Expected one network settings widget; review GUI/backend mapping"]
    values = expected[name] = fields[name]
    on_mac, elsewhere = re.search(r'^NET_KEY = "(\w+)" if MAC else "(\w+)"', unix, re.M).groups()
    for label, source, writer in (("Linux", linux, elsewhere), ("macOS", mac, on_mac)):
        reader, choices = network_contract(source)
        if writer != reader:
            errors.append(label + " network setting writer/reader: " + writer + "/" + reader)
        exposed = {"auto" if v == "" else v for v in values}
        if exposed != choices:
            errors.append(label + " network choices differ: " + str(sorted(exposed ^ choices)))
    if fields != expected:
        errors.append("Review GUI/Windows literal choice differences: " + str({k: fields.get(k, set()) ^ expected.get(k, set()) for k in fields.keys() | expected.keys() if fields.get(k) != expected.get(k)}))
    return errors

def platform_widgets(source, mac):
    """Compare literal widget construction, tracing the two platform gates used here."""
    tree = ast.parse(source)
    functions = {n.name: n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef)}
    # Native assets present: run just the real pure helper against a synthetic source folder.
    class Files(type(Path())):
        def is_file(self):
            return self.name in {"Makefile", "d1native-emu.sh"}
    from types import SimpleNamespace
    ns = {"MAC": mac, "Path": Files, "os": SimpleNamespace(access=lambda *_: True, X_OK=1)}
    exec(compile(ast.Module(body=[functions["native_folder"]], type_ignores=[]), "<helper>", "exec"), ns)
    has_native = ns["native_folder"]({"D1_SRC": "fixture"}) is not None

    def when(node):
        expr = ast.unparse(node)
        if expr == "MAC":
            return mac
        if expr == "not MAC":
            return not mac
        if expr == "native_folder(read_env()) is not None":
            return has_native
        return None

    keys = set()
    def visit(node):
        if isinstance(node, ast.If):
            value = when(node.test)
            for child in (node.body if value is True else node.orelse if value is False else node.body + node.orelse):
                visit(child)
            return
        if isinstance(node, ast.Subscript) and isinstance(node.ctx, ast.Store) and ast.unparse(node.value) == "self.f":
            if isinstance(node.slice, ast.Constant):
                keys.add(node.slice.value)
        for child in ast.iter_child_nodes(node):
            visit(child)
    visit(functions["build_settings_tab"])
    return keys


def server_knobs(path):
    """A launch profile's or a session template's values, its includes first. The servers' and This PC's files are written alike."""
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if m := re.match(r"@include (\S+)", line):
            out.update(server_knobs((path.parent / m[1]).resolve()))
        elif m := re.match(r"\??(D1_\w+)=(.*)", line):
            out[m[1]] = m[2].strip()
    return out


# Where the servers and This PC differ on purpose. A new difference fails: make it the same, or say why here.
SERVER_DIFFERENCES = {
    "where things are on that computer": "D1_BUILDS D1_STAGING D1_PYTHON D1_ORACLE_WORKDIR D1_AH_SENSOR_CACHE D1_UPLOAD_DIR D1_CHARACTER_TRANSCRIPT_DIR D1_AH_WORLD_TABLE",
    "the talent tool's folders there, and it never downloads on a server": "D1_FIXTURES D1_DIM_MANIFEST_DIR D1_ITEM_MANAGER_DATA D1_ITEM_MANAGER_NO_FETCH",
    "Start-D1ContainedBoot.ps1 gives This PC the same value": "D1_BUILD D1_503_SOID D1_ACCOUNT_SOID D1_CHARACTER_SOID D1_CHARACTER_LIFECYCLE D1_PUSH_AFTER_206 D1_PUSH_AT D1_PUSH_CHARACTER D1_PUSH_FAMILY",
    "only many players need it": "D1_MM_START_WAIT_S",
    "a running server takes up a new week from it, This PC gets the weeks with its release": "D1_LIVE_WEEKS",
    "what the host loads before anybody picks: This PC gives it as an argument": "D1_AH_ACTIVITY",
    "Discord: the relay asks the servers, This PC writes a file": "D1_DISCORD_STATUS_FILE D1_DISCORD_STATUS_QUERY",
    "This PC only: items the player made, off until they switch them on": "D1_CUSTOM_ITEMS",
}


class Parity(unittest.TestCase):
    def test_this_pc_plays_as_the_servers_do(self):
        hosting = ROOT / "ps4/hosting"
        ours = {k: v for name in ("base", "orbit", "together") for k, v in server_knobs(hosting / f"sessions/{name}.env").items()}
        here = server_knobs(ROOT / "tools/launcher/session-base.env")
        # d1-this-pc-scripts.py and d1-orbit-env both lay full-game.env's script block over a session; d1-set-run writes the rest itself.
        full = server_knobs(ROOT / "ps4/profiles/full-game.env")
        script = re.search(r"^ALSO = (\(.*?\))", read("tools/ps4_setup/d1-this-pc-scripts.py"), re.M | re.S)[1]
        here.update({k: full[k] for k in ast.literal_eval(script)})
        servers = "".join(f.read_text(encoding="utf-8") for f in (ROOT / "ps4/d1-server/crates").rglob("*.rs"))
        run = (hosting / "d1-set-run").read_text(encoding="utf-8") + (hosting / "d1-render-env").read_text(encoding="utf-8")
        set_by_run = {k for k in ours | here if re.search(rf"\b{k}=", run)}
        differ = {k for k in ours | here if ours.get(k, "") != here.get(k, "") and f'"{k}"' in servers and not k.startswith("D1_AH_SCRIPTS")}
        named = set(" ".join(SERVER_DIFFERENCES.values()).split())
        self.assertEqual(sorted(differ - set_by_run - named), [])
        self.assertEqual(sorted(named - differ), [], "no longer different: take it off the list")
        self.assertEqual(here["D1_CHARACTER_SELECT"], re.search(r"D1_CHARACTER_SELECT=(\S+)", run)[1])

    def test_every_launcher_tells_the_relay_client_where_to_ask_for_a_new_address(self):
        self.assertIn('std::env::var("D1_LAUNCHER_RELAY_API")', read("ps4/d1-server/crates/d1-relay/src/main.rs"))
        self.assertIn('L"D1_LAUNCHER_RELAY_API", app.localPlay ? std::wstring() : widen(d1l::kRelayEndpoint)', read("tools/launcher/src/destiny_main.cpp"))
        for script in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
            self.assertIn('fetch_relay_url "$keyfile")"; ask="$RELAY_API"; fi', read(script))
            self.assertEqual(read(script).count('D1_LAUNCHER_RELAY_API="$ask"'), 1, script)

    def test_gui_choices_and_backend_readers(self):
        args = [read(path) for path in ("linux/d1-launcher.py", "tools/launcher/src/destiny_settings.cpp", "linux/d1-linux.sh", "macos/d1-mac.sh")]
        self.assertEqual(enum_errors(*args), [])

    def test_choice_and_reader_drift_is_detected(self):
        args = [read(path) for path in ("linux/d1-launcher.py", "tools/launcher/src/destiny_settings.cpp", "linux/d1-linux.sh", "macos/d1-mac.sh")]
        self.assertTrue(enum_errors(args[0].replace('["", "contained", "lab"]', '["", "contained", "lab", "fixture-only"]'), *args[1:]))
        self.assertTrue(enum_errors(*args[:2], args[2].replace("D1_LINUX_NET:-auto", "D1_FIXTURE_NET:-auto"), args[3]))

    def test_start_over_offers_the_same_guardians_everywhere(self):
        import re as _re
        unix = {"ours", "this-pc"}
        bridge = read("linux/d1_ui_bridge.py")
        self.assertEqual(set(_re.findall(r'"([^"]+)"', _re.search(r'^MODES = \((.*?)\)', bridge, _re.M)[1])), unix)
        ts = _re.search(r'export type PlayMode = (.*?);', read("tools/launcher/ui/src/bridge/messages.ts"))[1]
        self.assertEqual(set(_re.findall(r'"([^"]+)"', ts)), unix, "the Servers page")
        page = read("tools/launcher/ui/src/screens/ServersScreen.tsx")
        self.assertEqual(set(_re.findall(r'\{ value: "([^"]+)", label: "[^"]+" \}', page.split("const GUARDIANS", 1)[1].split("];", 1)[0])), unix)
        qt = read("linux/d1-launcher.py")
        self.assertEqual(set(_re.findall(r'\("([\w-]+)", "', qt.split("\nHOME_MODES = (", 1)[1].split("\n\n", 1)[0])), unix, "the Linux and macOS HOME_MODES")
        imgui = read("tools/launcher/src/destiny_settings.cpp")
        self.assertEqual(len(_re.findall(r'offer\("##startover', imgui)), len(unix), "the Windows settings screen")

    def test_the_wait_for_servers_that_do_not_answer_is_one_line_everywhere(self):
        line = "Our servers don't answer. You get in by yourself as soon as they, or another player's PC, can take you."
        for path in ("linux/d1-linux.sh", "macos/d1-mac.sh", "linux/d1-launcher.py", "tools/launcher/src/hosted.cpp", "tools/ps4_setup/Start-D1ContainedBoot.ps1"):
            self.assertIn(line, read(path), path)
        self.assertIn('"d1-relay: waiting"', read("ps4/d1-server/crates/d1-relay/src/client.rs"))

    def test_shared_actions_and_options(self):
        src = read("linux/d1_ui_bridge.py")
        unix = unix_contract(src)
        win = cpp_contract(read("tools/launcher/src/ui_bridge.cpp"))
        # Payloads contain semicolons; follow all discriminated-union arms instead.
        ui = re.search(r'export type ClientAction\s*=\s*(.*?);\s*\n\s*\n', read("tools/launcher/ui/src/bridge/messages.ts"), re.S)[1]
        self.assertEqual(set(re.findall(r'\|\s*\{\s*type:\s*"([^"]+)"', ui)), win["action"], "React/Windows actions differ")
        for field in win:
            with self.subTest(field=field):
                self.assertTrue(win[field], field)
                self.assertEqual(win[field], unix[field], "Windows vs shared Linux/macOS " + field)
        package = read("macos/make-macos-release.sh")
        for name in ("d1-launcher.py", "d1_ui_bridge.py"):
            self.assertRegex(package, r'install [^\n]*\$lsrc/' + re.escape(name))
        handlers = re.findall(r'"[\w/-]+": "(ui_\w+)"', src)
        defs = {n.name for n in ast.walk(ast.parse(read("linux/d1-launcher.py"))) if isinstance(n, ast.FunctionDef)}
        self.assertFalse(set(handlers) - defs, "declared Unix button with no method")

    def test_persisted_settings_delta(self):
        win, unix = setting_surfaces()
        self.assertTrue(win & unix)
        self.assertEqual(win - unix, EXPECTED_WINDOWS_KEYS, "Windows serializer vs Unix settings form: review/document drift")
        self.assertEqual(unix - win, EXPECTED_UNIX_KEYS, "Unix settings form vs Windows serializer: review/document drift")

    def test_platform_visible_widgets_and_backend_limits(self):
        ui = read("linux/d1-launcher.py")
        linux = platform_widgets(ui, False)
        mac = platform_widgets(ui, True)
        self.assertEqual(linux - mac, {"D1_LAUNCHER_NATIVE"})
        self.assertEqual(mac - linux, set())
        self.assertIn("D1_LAUNCHER_TOWER_NPCS", mac)
        self.assertIn('self.script_cmd("items-env")', ui)
        for path in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
            for knob in ("D1_LAUNCHER_DIRECT", "D1_LAUNCHER_TOWER_NPCS", "D1_LAUNCHER_FPS60", "D1_LAUNCHER_WIDTH", "D1_LAUNCHER_HEIGHT"):
                self.assertRegex(read(path), rf"\$\{{{knob}[:}}]", path)

    def test_unix_servers_get_the_games_packages(self):
        for path in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
            with self.subTest(path=path):
                shell = read(path)
                self.assertEqual(shell.count('"$(package_dirs)"'), 2)  # the servers and the item manager
                self.assertIn("export D1_ORACLE=", shell)
        self.assertRegex(read("tools/ps4_setup/Start-D1ContainedBoot.ps1"),
                         r"dumpInfo\.Base.*\$dumpInfo\.Update[^\n]*\n[^\n]*'packages'[^\n]*\n[^\n]*D1_PKGDIR")

    @unittest.skipIf(os.name == "nt", "the scripts' own systems")
    def test_a_split_dump_gives_the_base_and_the_update(self):
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp) / "CUSA 1"
            (game / "packages").mkdir(parents=True)
            for path in ("linux/d1-linux.sh", "macos/d1-mac.sh"):
                body = re.search(r"^package_dirs\(\) \{.*?^\}", read(path), re.M | re.S).group(0)
                def ask(more=""):
                    return subprocess.run(["bash", "-euc", body + "\npackage_dirs"], capture_output=True, text=True, check=True,
                                          env={**os.environ, "D1_GAME": str(game), "D1_UPDATE": f"{game}-UPDATE{more}"}).stdout
                self.assertEqual(ask(), f"{game}/packages", path)
                (Path(f"{game}-UPDATE") / "packages").mkdir(parents=True)
                self.assertEqual(ask(), f"{game}/packages:{game}-UPDATE/packages", path)
                Path(f"{game}-UPDATE").rename(f"{game}-UPDATE:2")
                self.assertEqual(ask(":2"), f"{game}-UPDATE:2/packages", path)
                Path(f"{game}-UPDATE:2").rename(f"{game}-UPDATE")
                shutil.rmtree(f"{game}-UPDATE")

    def test_platform_entrypoints(self):
        linux = unix_commands(read("linux/d1-linux.sh"))
        mac = unix_commands(read("macos/d1-mac.sh"))
        self.assertTrue(linux & mac)
        self.assertEqual(linux - mac, {"serve"}, "Linux-only shell commands")   # a Mac does not run the servers for others
        self.assertEqual(mac - linux, {"tune"}, "macOS-only shell commands")
        win = set(re.findall(r'_wcsicmp\(argv\[i\], L"(--[\w-]+)"', read("tools/launcher/src/destiny_main.cpp")))
        self.assertEqual(win, set("--report --dry-run --snapshot --terms --size --scale --orbit --mission1 --tower --activity".split()), "Review new or removed Windows-only command-line options")


if __name__ == "__main__":
    unittest.main()
